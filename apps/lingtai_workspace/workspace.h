#ifndef LINGTAI_WORKSPACE_WORKSPACE_H
#define LINGTAI_WORKSPACE_WORKSPACE_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QtGlobal>

class QNetworkAccessManager;
class QNetworkReply;

namespace UiMetrics {
constexpr int windowWidth = 1260;
constexpr int windowHeight = 760;
constexpr int sidebarWidth = 286;
constexpr int taskPanelWidth = 286;
constexpr int avatarSize = 38;
constexpr int panelSpacing = 12;
constexpr int panelPadding = 16;
}

struct TaskInfo {
    QString state;
    QString label;
    int progress = 0;
};

struct Chat {
    qint64 chatId = 0;
    QString title;
    QString handle;
    QString avatar;
    QString accent;
    bool online = false;
    int unread = 0;
    QString preview;
    QString time;
    TaskInfo task;
};

struct Message {
    QString id;
    QString sender;
    QString initials;
    QString text;
    QString time;
    QString direction;
};

struct TaskCard {
    QString title;
    QStringList lines;
    QString footer;
    int progress = 0;
    QString updated;
};

struct WorkspaceSnapshot {
    QList<Chat> chats;
    QHash<qint64, QList<Message> > messages;
    TaskCard taskCard;
};

Q_DECLARE_METATYPE(WorkspaceSnapshot)

WorkspaceSnapshot makeFixtureSnapshot();
bool fixtureIntegrity(const WorkspaceSnapshot &snapshot, QString *failure = nullptr);

class WorkspaceDataSource : public QObject {
    Q_OBJECT

public:
    explicit WorkspaceDataSource(QObject *parent = nullptr);
    ~WorkspaceDataSource() override;

    virtual bool isFixture() const = 0;

public slots:
    virtual void start() = 0;
    virtual void sendMessage(qint64 chatId, const QString &text) = 0;

signals:
    void loaded(const WorkspaceSnapshot &snapshot);
    void failed(const QString &reason);
    void sendFailed(const QString &reason);
    void messageSent(const Message &message);
};

class FixtureDataSource final : public WorkspaceDataSource {
    Q_OBJECT

public:
    explicit FixtureDataSource(QObject *parent = nullptr);

    bool isFixture() const override;
    const WorkspaceSnapshot &snapshot() const;

public slots:
    void start() override;
    void sendMessage(qint64 chatId, const QString &text) override;

private:
    WorkspaceSnapshot snapshot_;
};

class HttpBridgeDataSource final : public WorkspaceDataSource {
    Q_OBJECT

public:
    explicit HttpBridgeDataSource(const QUrl &baseUrl, QObject *parent = nullptr);

    bool isFixture() const override;
    const QUrl &baseUrl() const;

public slots:
    void start() override;
    void sendMessage(qint64 chatId, const QString &text) override;

private:
    void fetchChats();
    void fetchNextMessages();
    void failReply(QNetworkReply *reply, const QString &fallback);
    void emitLoaded();

    QUrl baseUrl_;
    QNetworkAccessManager *network_ = nullptr;
    WorkspaceSnapshot snapshot_;
    QList<qint64> pendingChatIds_;
};

class WorkspaceModel final : public QObject {
    Q_OBJECT

public:
    enum class State {
        Demo,
        Connected,
        Offline,
        Connecting
    };

    WorkspaceModel(FixtureDataSource *fixture, WorkspaceDataSource *primary,
                   bool demoMode, QObject *parent = nullptr);

    void start();
    void selectChat(qint64 chatId);
    void sendCurrentMessage(const QString &text);

    const WorkspaceSnapshot &snapshot() const;
    qint64 selectedChatId() const;
    QList<Message> currentMessages() const;
    State state() const;
    QString stateLabel() const;
    QString stateDetail() const;
    bool verifyFixtures(QString *failure = nullptr) const;

signals:
    void snapshotChanged();
    void selectionChanged(qint64 chatId);
    void stateChanged(const QString &label, const QString &detail);
    void actionError(const QString &message);

private slots:
    void onPrimaryLoaded(const WorkspaceSnapshot &snapshot);
    void onPrimaryFailed(const QString &reason);
    void onPrimarySendFailed(const QString &reason);
    void onFixtureLoaded(const WorkspaceSnapshot &snapshot);
    void onMessageSent(const Message &message);

private:
    void setState(State state, const QString &detail);
    void adoptSnapshot(const WorkspaceSnapshot &snapshot);
    void appendMessage(const Message &message);
    Chat *chatById(qint64 chatId);

    FixtureDataSource *fixture_ = nullptr;
    WorkspaceDataSource *primary_ = nullptr;
    bool demoMode_ = false;
    WorkspaceSnapshot snapshot_;
    qint64 selectedChatId_ = 0;
    State state_ = State::Offline;
    QString stateDetail_;
};

#endif
