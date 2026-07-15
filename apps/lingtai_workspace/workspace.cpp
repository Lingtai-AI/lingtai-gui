#include "workspace.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QVariant>

namespace {

Message makeMessage(const QString &id, const QString &sender, const QString &initials,
                    const QString &text, const QString &time, const QString &direction) {
    Message message;
    message.id = id;
    message.sender = sender;
    message.initials = initials;
    message.text = text;
    message.time = time;
    message.direction = direction;
    return message;
}

Chat makeChat(qint64 id, const QString &title, const QString &handle, const QString &avatar,
              const QString &accent, bool online, int unread, const QString &preview,
              const QString &time, const TaskInfo &task) {
    Chat chat;
    chat.chatId = id;
    chat.title = title;
    chat.handle = handle;
    chat.avatar = avatar;
    chat.accent = accent;
    chat.online = online;
    chat.unread = unread;
    chat.preview = preview;
    chat.time = time;
    chat.task = task;
    return chat;
}

bool failIntegrity(QString *failure, const QString &message) {
    if (failure != nullptr) {
        *failure = message;
    }
    return false;
}

bool isLoopbackUrl(const QUrl &url) {
    const QString host = url.host().toLower();
    return url.isValid() && url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0
        && url.userInfo().isEmpty() && (url.port() == -1 || (url.port() > 0 && url.port() <= 65535))
        && (host == QStringLiteral("127.0.0.1") || host == QStringLiteral("localhost")
            || host == QStringLiteral("::1"));
}

QJsonValue payloadValue(const QJsonDocument &document, const QStringList &keys) {
    if (document.isArray()) {
        return document.array();
    }
    if (!document.isObject()) {
        return QJsonValue();
    }
    const QJsonObject object = document.object();
    for (const QString &key : keys) {
        if (object.contains(key)) {
            return object.value(key);
        }
    }
    return QJsonValue();
}

bool parseDocument(const QByteArray &body, QJsonDocument *document, QString *error) {
    QJsonParseError parseError;
    *document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *error = QStringLiteral("bridge returned invalid JSON: %1").arg(parseError.errorString());
        return false;
    }
    return true;
}

bool parseTask(const QJsonObject &object, TaskInfo *task) {
    const QJsonValue value = object.value(QStringLiteral("task"));
    if (!value.isObject()) {
        task->state = QStringLiteral("ready");
        task->label = QStringLiteral("No active task");
        task->progress = 0;
        return true;
    }
    const QJsonObject taskObject = value.toObject();
    task->state = taskObject.value(QStringLiteral("state")).toString(QStringLiteral("ready"));
    task->label = taskObject.value(QStringLiteral("label")).toString(QStringLiteral("No active task"));
    task->progress = qBound(0, taskObject.value(QStringLiteral("progress")).toInt(0), 100);
    return true;
}

bool parseChatObject(const QJsonObject &object, Chat *chat, QString *error) {
    const QJsonValue idValue = object.value(QStringLiteral("chat_id"));
    bool idOk = false;
    qint64 id = 0;
    if (idValue.isString()) {
        id = idValue.toString().toLongLong(&idOk);
    } else if (idValue.isDouble()) {
        id = idValue.toVariant().toLongLong(&idOk);
    }
    if (!idOk || id == 0) {
        *error = QStringLiteral("bridge chat is missing a non-zero signed 64-bit chat_id");
        return false;
    }
    chat->chatId = id;
    chat->title = object.value(QStringLiteral("title")).toString(QStringLiteral("Workspace chat"));
    chat->handle = object.value(QStringLiteral("handle")).toString(QStringLiteral("conversation"));
    chat->avatar = object.value(QStringLiteral("avatar")).toString(QStringLiteral("LW"));
    chat->accent = object.value(QStringLiteral("accent")).toString(QStringLiteral("#2aabee"));
    chat->online = object.value(QStringLiteral("online")).toBool(false);
    chat->unread = object.value(QStringLiteral("unread")).toInt(0);
    chat->preview = object.value(QStringLiteral("preview")).toString();
    chat->time = object.value(QStringLiteral("time")).toString();
    return parseTask(object, &chat->task);
}

bool parseChats(const QByteArray &body, QList<Chat> *chats, QString *error) {
    QJsonDocument document;
    if (!parseDocument(body, &document, error)) {
        return false;
    }
    const QJsonValue value = payloadValue(document, QStringList() << QStringLiteral("chats") << QStringLiteral("conversations"));
    if (!value.isArray()) {
        *error = QStringLiteral("bridge /api/conversations response must contain a chats array");
        return false;
    }
    const QJsonArray array = value.toArray();
    for (const QJsonValue &item : array) {
        if (!item.isObject()) {
            *error = QStringLiteral("bridge chat entries must be objects");
            return false;
        }
        Chat chat;
        if (!parseChatObject(item.toObject(), &chat, error)) {
            return false;
        }
        chats->append(chat);
    }
    return true;
}

bool parseMessageObject(const QJsonObject &object, Message *message) {
    message->id = object.value(QStringLiteral("id")).toString();
    message->sender = object.value(QStringLiteral("sender")).toString(QStringLiteral("Bridge"));
    message->initials = object.value(QStringLiteral("initials")).toString(QStringLiteral("BR"));
    message->text = object.value(QStringLiteral("text")).toString();
    message->time = object.value(QStringLiteral("time")).toString();
    message->direction = object.value(QStringLiteral("direction")).toString(QStringLiteral("incoming"));
    if (object.contains(QStringLiteral("outgoing"))) {
        message->direction = object.value(QStringLiteral("outgoing")).toBool(false)
            ? QStringLiteral("outgoing") : QStringLiteral("incoming");
    }
    return !message->text.isEmpty() || !message->id.isEmpty();
}

bool parseMessages(const QByteArray &body, QList<Message> *messages, QString *error) {
    QJsonDocument document;
    if (!parseDocument(body, &document, error)) {
        return false;
    }
    const QJsonValue value = payloadValue(document, QStringList() << QStringLiteral("messages"));
    if (!value.isArray()) {
        *error = QStringLiteral("bridge /api/messages response must contain a messages array");
        return false;
    }
    for (const QJsonValue &item : value.toArray()) {
        if (!item.isObject()) {
            *error = QStringLiteral("bridge message entries must be objects");
            return false;
        }
        Message message;
        if (parseMessageObject(item.toObject(), &message)) {
            messages->append(message);
        }
    }
    return true;
}

Message parseSentMessage(const QByteArray &body, qint64 chatId, const QString &text) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    QJsonObject object;
    if (parseError.error == QJsonParseError::NoError && document.isObject()) {
        object = document.object();
        if (object.value(QStringLiteral("message")).isObject()) {
            object = object.value(QStringLiteral("message")).toObject();
        }
    }
    Message message;
    if (!object.isEmpty()) {
        parseMessageObject(object, &message);
    }
    if (message.id.isEmpty()) {
        message.id = QStringLiteral("bridge-%1-%2").arg(chatId).arg(QDateTime::currentMSecsSinceEpoch());
    }
    if (message.sender.isEmpty()) {
        message.sender = QStringLiteral("You");
    }
    if (message.initials.isEmpty()) {
        message.initials = QStringLiteral("LY");
    }
    if (message.text.isEmpty()) {
        message.text = text;
    }
    if (message.time.isEmpty()) {
        message.time = QStringLiteral("now");
    }
    message.direction = QStringLiteral("outgoing");
    return message;
}

}

WorkspaceSnapshot makeFixtureSnapshot() {
    WorkspaceSnapshot snapshot;
    TaskInfo reviewTask;
    reviewTask.state = QStringLiteral("running");
    reviewTask.label = QStringLiteral("Reviewing handoff");
    reviewTask.progress = 68;
    TaskInfo readyTask;
    readyTask.state = QStringLiteral("ready");
    readyTask.label = QStringLiteral("No active task");
    readyTask.progress = 0;
    TaskInfo doneTask;
    doneTask.state = QStringLiteral("done");
    doneTask.label = QStringLiteral("Bridge health check");
    doneTask.progress = 100;

    snapshot.chats << makeChat(1001, QStringLiteral("Mira Chen"), QStringLiteral("@mira"), QStringLiteral("MC"),
                               QStringLiteral("#5b8def"), true, 2,
                               QStringLiteral("The handoff looks good — can you check the card?"),
                               QStringLiteral("09:42"), reviewTask)
                   << makeChat(1002, QStringLiteral("Design crew"), QStringLiteral("4 members"), QStringLiteral("DC"),
                               QStringLiteral("#c56cf0"), false, 0,
                               QStringLiteral("Lena: v3 is ready for a quick look"), QStringLiteral("Yesterday"), readyTask)
                   << makeChat(1003, QStringLiteral("LingTai Ops"), QStringLiteral("workspace"), QStringLiteral("LO"),
                               QStringLiteral("#23b26d"), true, 0,
                               QStringLiteral("Task Card renderer connected"), QStringLiteral("Mon"), doneTask);

    snapshot.messages.insert(1001, QList<Message>()
        << makeMessage(QStringLiteral("demo-1001-1"), QStringLiteral("Mira Chen"), QStringLiteral("MC"),
                       QStringLiteral("Morning! I left the latest handoff notes here."), QStringLiteral("09:36"), QStringLiteral("incoming"))
        << makeMessage(QStringLiteral("demo-1001-2"), QStringLiteral("You"), QStringLiteral("LY"),
                       QStringLiteral("I’ll review the Task Card and reply with a clean summary."), QStringLiteral("09:38"), QStringLiteral("outgoing"))
        << makeMessage(QStringLiteral("demo-1001-3"), QStringLiteral("Mira Chen"), QStringLiteral("MC"),
                       QStringLiteral("The handoff looks good — can you check the card?"), QStringLiteral("09:42"), QStringLiteral("incoming")));
    snapshot.messages.insert(1002, QList<Message>()
        << makeMessage(QStringLiteral("demo-1002-1"), QStringLiteral("Lena"), QStringLiteral("LE"),
                       QStringLiteral("v3 is ready for a quick look."), QStringLiteral("Yesterday"), QStringLiteral("incoming"))
        << makeMessage(QStringLiteral("demo-1002-2"), QStringLiteral("You"), QStringLiteral("LY"),
                       QStringLiteral("On it — I’ll leave comments in the thread."), QStringLiteral("Yesterday"), QStringLiteral("outgoing")));
    snapshot.messages.insert(1003, QList<Message>()
        << makeMessage(QStringLiteral("demo-1003-1"), QStringLiteral("LingTai Ops"), QStringLiteral("LO"),
                       QStringLiteral("Task Card renderer connected. Demo mode is ready."), QStringLiteral("Mon"), QStringLiteral("incoming")));

    snapshot.taskCard.title = QStringLiteral("Reviewing handoff");
    snapshot.taskCard.lines << QStringLiteral("Reading Telegram context")
                            << QStringLiteral("Checking renderer output")
                            << QStringLiteral("Preparing a concise reply");
    snapshot.taskCard.footer = QStringLiteral("demo fixture • 68%");
    snapshot.taskCard.progress = 68;
    snapshot.taskCard.updated = QStringLiteral("09:42");
    return snapshot;
}

bool fixtureIntegrity(const WorkspaceSnapshot &snapshot, QString *failure) {
    if (snapshot.chats.size() != 3) {
        return failIntegrity(failure, QStringLiteral("fixture must contain three chats"));
    }
    if (snapshot.taskCard.progress != 68 || snapshot.taskCard.lines.size() != 3) {
        return failIntegrity(failure, QStringLiteral("fixture task card is incomplete"));
    }
    QSet<qint64> ids;
    for (const Chat &chat : snapshot.chats) {
        if (chat.chatId == 0 || chat.title.isEmpty() || ids.contains(chat.chatId)) {
            return failIntegrity(failure, QStringLiteral("fixture chat IDs or titles are invalid"));
        }
        ids.insert(chat.chatId);
        if (!snapshot.messages.contains(chat.chatId) || snapshot.messages.value(chat.chatId).isEmpty()) {
            return failIntegrity(failure, QStringLiteral("fixture chat has no messages"));
        }
        for (const Message &message : snapshot.messages.value(chat.chatId)) {
            if (message.id.isEmpty() || message.text.isEmpty() || message.time.isEmpty()) {
                return failIntegrity(failure, QStringLiteral("fixture message is incomplete"));
            }
        }
    }
    if (snapshot.chats.first().chatId != 1001 || snapshot.chats.first().task.progress != 68) {
        return failIntegrity(failure, QStringLiteral("fixture lead chat does not expose the review task"));
    }
    return true;
}

WorkspaceDataSource::WorkspaceDataSource(QObject *parent) : QObject(parent) {
}

WorkspaceDataSource::~WorkspaceDataSource() = default;

FixtureDataSource::FixtureDataSource(QObject *parent)
    : WorkspaceDataSource(parent), snapshot_(makeFixtureSnapshot()) {
}

bool FixtureDataSource::isFixture() const {
    return true;
}

const WorkspaceSnapshot &FixtureDataSource::snapshot() const {
    return snapshot_;
}

void FixtureDataSource::start() {
    emit loaded(snapshot_);
}

void FixtureDataSource::sendMessage(qint64 chatId, const QString &text) {
    Chat *chat = nullptr;
    for (Chat &candidate : snapshot_.chats) {
        if (candidate.chatId == chatId) {
            chat = &candidate;
            break;
        }
    }
    if (chat == nullptr) {
        emit sendFailed(QStringLiteral("demo conversation not found"));
        return;
    }
    Message message = makeMessage(
        QStringLiteral("demo-%1-%2").arg(chatId).arg(snapshot_.messages.value(chatId).size() + 1),
        QStringLiteral("You"), QStringLiteral("LY"), text, QStringLiteral("now"), QStringLiteral("outgoing"));
    snapshot_.messages[chatId].append(message);
    chat->preview = text;
    chat->time = QStringLiteral("now");
    chat->unread = 0;
    emit messageSent(message);
}

HttpBridgeDataSource::HttpBridgeDataSource(const QUrl &baseUrl, QObject *parent)
    : WorkspaceDataSource(parent), baseUrl_(baseUrl), network_(new QNetworkAccessManager(this)) {
}

bool HttpBridgeDataSource::isFixture() const {
    return false;
}

const QUrl &HttpBridgeDataSource::baseUrl() const {
    return baseUrl_;
}

void HttpBridgeDataSource::start() {
    if (!isLoopbackUrl(baseUrl_)) {
        emit failed(QStringLiteral("bridge URL must be an http loopback URL"));
        return;
    }
    QNetworkRequest request(baseUrl_.resolved(QUrl(QStringLiteral("/api/status"))));
    QNetworkReply *reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
        const QString reason = reply->errorString();
        reply->deleteLater();
        if (!ok) {
            emit failed(reason.isEmpty() ? QStringLiteral("bridge health check failed") : reason);
            return;
        }
        fetchChats();
    });
}

void HttpBridgeDataSource::fetchChats() {
    QNetworkRequest request(baseUrl_.resolved(QUrl(QStringLiteral("/api/conversations"))));
    QNetworkReply *reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString parseError;
        QList<Chat> chats;
        const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300
            && parseChats(body, &chats, &parseError);
        const QString reason = parseError.isEmpty() ? reply->errorString() : parseError;
        reply->deleteLater();
        if (!ok) {
            emit failed(reason.isEmpty() ? QStringLiteral("bridge chats request failed") : reason);
            return;
        }
        snapshot_ = WorkspaceSnapshot();
        snapshot_.chats = chats;
        pendingChatIds_.clear();
        for (const Chat &chat : chats) {
            pendingChatIds_.append(chat.chatId);
        }
        fetchNextMessages();
    });
}

void HttpBridgeDataSource::fetchNextMessages() {
    if (pendingChatIds_.isEmpty()) {
        emitLoaded();
        return;
    }
    const qint64 chatId = pendingChatIds_.takeFirst();
    QNetworkRequest request(baseUrl_.resolved(QUrl(QStringLiteral("/api/messages?chat_id=%1").arg(chatId))));
    QNetworkReply *reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, chatId]() {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString parseError;
        QList<Message> messages;
        const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300
            && parseMessages(body, &messages, &parseError);
        const QString reason = parseError.isEmpty() ? reply->errorString() : parseError;
        reply->deleteLater();
        if (!ok) {
            emit failed(reason.isEmpty() ? QStringLiteral("bridge messages request failed") : reason);
            return;
        }
        snapshot_.messages.insert(chatId, messages);
        fetchNextMessages();
    });
}

void HttpBridgeDataSource::failReply(QNetworkReply *reply, const QString &fallback) {
    const QString reason = reply->errorString().isEmpty() ? fallback : reply->errorString();
    reply->deleteLater();
    emit failed(reason);
}

void HttpBridgeDataSource::emitLoaded() {
    if (snapshot_.chats.isEmpty()) {
        snapshot_.taskCard.title = QStringLiteral("No active bridge task");
        snapshot_.taskCard.footer = QStringLiteral("connected • no chats");
    } else {
        const Chat &chat = snapshot_.chats.first();
        snapshot_.taskCard.title = chat.task.label;
        snapshot_.taskCard.progress = chat.task.progress;
        snapshot_.taskCard.updated = chat.time;
        snapshot_.taskCard.footer = QStringLiteral("bridge data • %1%").arg(chat.task.progress);
    }
    emit loaded(snapshot_);
}

void HttpBridgeDataSource::sendMessage(qint64 chatId, const QString &text) {
    if (!isLoopbackUrl(baseUrl_)) {
        emit sendFailed(QStringLiteral("bridge URL must be an http loopback URL"));
        return;
    }
    QNetworkRequest request(baseUrl_.resolved(QUrl(QStringLiteral("/api/send"))));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    QJsonObject payload;
    payload.insert(QStringLiteral("chat_id"), QString::number(chatId));
    payload.insert(QStringLiteral("text"), text);
    QNetworkReply *reply = network_->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, chatId, text]() {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
        const QString reason = reply->errorString();
        reply->deleteLater();
        if (!ok) {
            emit sendFailed(reason.isEmpty() ? QStringLiteral("bridge send request failed") : reason);
            return;
        }
        emit messageSent(parseSentMessage(body, chatId, text));
    });
}

WorkspaceModel::WorkspaceModel(FixtureDataSource *fixture, WorkspaceDataSource *primary,
                               bool demoMode, QObject *parent)
    : QObject(parent), fixture_(fixture), primary_(primary), demoMode_(demoMode) {
    Q_ASSERT(fixture_ != nullptr);
    connect(fixture_, &WorkspaceDataSource::loaded, this, &WorkspaceModel::onFixtureLoaded);
    connect(fixture_, &WorkspaceDataSource::messageSent, this, &WorkspaceModel::onMessageSent);
    connect(fixture_, &WorkspaceDataSource::sendFailed, this, [this](const QString &reason) {
        emit actionError(reason);
    });
    if (primary_ != nullptr) {
        connect(primary_, &WorkspaceDataSource::loaded, this, &WorkspaceModel::onPrimaryLoaded);
        connect(primary_, &WorkspaceDataSource::failed, this, &WorkspaceModel::onPrimaryFailed);
        connect(primary_, &WorkspaceDataSource::sendFailed, this, &WorkspaceModel::onPrimarySendFailed);
        connect(primary_, &WorkspaceDataSource::messageSent, this, &WorkspaceModel::onMessageSent);
    }
}

void WorkspaceModel::start() {
    if (demoMode_ || primary_ == nullptr) {
        setState(State::Demo, QStringLiteral("Deterministic built-in fixture; no network requests"));
        fixture_->start();
        return;
    }
    setState(State::Connecting, QStringLiteral("Checking the loopback bridge…"));
    primary_->start();
}

void WorkspaceModel::selectChat(qint64 chatId) {
    if (chatId == selectedChatId_) {
        return;
    }
    if (chatById(chatId) == nullptr) {
        emit actionError(QStringLiteral("conversation is not available"));
        return;
    }
    selectedChatId_ = chatId;
    emit selectionChanged(selectedChatId_);
    emit snapshotChanged();
}

void WorkspaceModel::sendCurrentMessage(const QString &text) {
    const QString cleanText = text.trimmed();
    if (cleanText.isEmpty()) {
        emit actionError(QStringLiteral("type a message before sending"));
        return;
    }
    if (selectedChatId_ == 0) {
        emit actionError(QStringLiteral("select a conversation before sending"));
        return;
    }
    if (demoMode_ || state_ == State::Offline || primary_ == nullptr) {
        fixture_->sendMessage(selectedChatId_, cleanText);
    } else {
        primary_->sendMessage(selectedChatId_, cleanText);
    }
}

const WorkspaceSnapshot &WorkspaceModel::snapshot() const {
    return snapshot_;
}

qint64 WorkspaceModel::selectedChatId() const {
    return selectedChatId_;
}

QList<Message> WorkspaceModel::currentMessages() const {
    return snapshot_.messages.value(selectedChatId_);
}

WorkspaceModel::State WorkspaceModel::state() const {
    return state_;
}

QString WorkspaceModel::stateLabel() const {
    switch (state_) {
    case State::Demo:
        return QStringLiteral("Demo");
    case State::Connected:
        return QStringLiteral("Connected");
    case State::Offline:
        return QStringLiteral("Offline");
    case State::Connecting:
        return QStringLiteral("Connecting");
    }
    return QStringLiteral("Offline");
}

QString WorkspaceModel::stateDetail() const {
    return stateDetail_;
}

bool WorkspaceModel::verifyFixtures(QString *failure) const {
    return fixtureIntegrity(snapshot_, failure);
}

void WorkspaceModel::onPrimaryLoaded(const WorkspaceSnapshot &snapshot) {
    adoptSnapshot(snapshot);
    setState(State::Connected, QStringLiteral("Loopback bridge data source is responding"));
}

void WorkspaceModel::onPrimaryFailed(const QString &reason) {
    setState(State::Offline, QStringLiteral("Bridge unavailable (%1); showing built-in fixture").arg(reason));
    fixture_->start();
}

void WorkspaceModel::onPrimarySendFailed(const QString &reason) {
    setState(State::Offline, QStringLiteral("Send failed; bridge is offline"));
    emit actionError(reason);
}

void WorkspaceModel::onFixtureLoaded(const WorkspaceSnapshot &snapshot) {
    adoptSnapshot(snapshot);
    if (demoMode_) {
        setState(State::Demo, QStringLiteral("Deterministic built-in fixture; no network requests"));
    }
}

void WorkspaceModel::onMessageSent(const Message &message) {
    appendMessage(message);
}

void WorkspaceModel::setState(State state, const QString &detail) {
    state_ = state;
    stateDetail_ = detail;
    emit stateChanged(stateLabel(), stateDetail_);
}

void WorkspaceModel::adoptSnapshot(const WorkspaceSnapshot &snapshot) {
    snapshot_ = snapshot;
    const qint64 previousSelection = selectedChatId_;
    if (chatById(selectedChatId_) == nullptr) {
        selectedChatId_ = snapshot_.chats.isEmpty() ? 0 : snapshot_.chats.first().chatId;
    }
    emit snapshotChanged();
    if (selectedChatId_ != previousSelection) {
        emit selectionChanged(selectedChatId_);
    }
}

void WorkspaceModel::appendMessage(const Message &message) {
    if (selectedChatId_ == 0) {
        return;
    }
    QList<Message> &messages = snapshot_.messages[selectedChatId_];
    for (const Message &existing : messages) {
        if (existing.id == message.id) {
            return;
        }
    }
    messages.append(message);
    if (Chat *chat = chatById(selectedChatId_)) {
        chat->preview = message.text;
        chat->time = message.time;
        chat->unread = 0;
    }
    emit snapshotChanged();
}

Chat *WorkspaceModel::chatById(qint64 chatId) {
    for (Chat &chat : snapshot_.chats) {
        if (chat.chatId == chatId) {
            return &chat;
        }
    }
    return nullptr;
}
