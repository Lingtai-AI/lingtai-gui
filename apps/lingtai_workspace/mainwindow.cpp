#include "mainwindow.h"

#include "workspace.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QSpacerItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>
#include <QWidget>

namespace {

const char *workspaceStyleSheet() {
    return R"STYLE(
        QMainWindow, QWidget { background: #f4f7fb; color: #172033; font-family: "Helvetica Neue"; }
        QFrame#sidebar, QFrame#conversation, QFrame#taskPanel { background: #ffffff; border: 1px solid #dce4ee; border-radius: 12px; }
        QLabel#eyebrow { color: #72819a; font-size: 11px; font-weight: 700; letter-spacing: 1px; }
        QLabel#appTitle { color: #16233a; font-size: 21px; font-weight: 700; }
        QLabel#muted { color: #78869b; font-size: 12px; }
        QListWidget { border: none; outline: none; background: transparent; }
        QListWidget::item { border-radius: 9px; padding: 9px 7px; margin: 2px 0; }
        QListWidget::item:selected { background: #e9f1ff; color: #172033; }
        QListWidget::item:hover { background: #f1f5fb; }
        QLineEdit#search, QLineEdit#composer { background: #f3f6fa; border: 1px solid #e0e7f0; border-radius: 9px; padding: 9px 11px; color: #172033; }
        QLineEdit#composer { background: #ffffff; }
        QPushButton#send { background: #2aabee; color: #ffffff; border: none; border-radius: 9px; padding: 0 18px; font-weight: 700; }
        QPushButton#send:hover { background: #198fd0; }
        QScrollArea { border: none; background: transparent; }
        QFrame#bubbleIncoming { background: #f0f4f9; border-radius: 11px; }
        QFrame#bubbleOutgoing { background: #dceeff; border-radius: 11px; }
        QLabel#bubbleSender { color: #2aabee; font-size: 11px; font-weight: 700; }
        QLabel#bubbleText { color: #18243a; font-size: 13px; }
        QLabel#bubbleTime { color: #8190a5; font-size: 10px; }
        QFrame#taskCard { background: #f7faff; border: 1px solid #d8e8fa; border-radius: 10px; }
        QProgressBar { background: #e5edf6; border: none; border-radius: 4px; text-align: center; height: 8px; color: transparent; }
        QProgressBar::chunk { background: #2aabee; border-radius: 4px; }
        QLabel#statusDemo, QLabel#statusConnected, QLabel#statusOffline, QLabel#statusConnecting { border-radius: 9px; padding: 5px 9px; font-weight: 700; }
        QLabel#statusDemo { background: #fff2d8; color: #9a6800; }
        QLabel#statusConnected { background: #def8e9; color: #167446; }
        QLabel#statusOffline { background: #ffe3e3; color: #a63d3d; }
        QLabel#statusConnecting { background: #e7edf7; color: #60718b; }
    )STYLE";
}

QString stateObjectName(const QString &label) {
    if (label == QStringLiteral("Demo")) {
        return QStringLiteral("statusDemo");
    }
    if (label == QStringLiteral("Connected")) {
        return QStringLiteral("statusConnected");
    }
    if (label == QStringLiteral("Offline")) {
        return QStringLiteral("statusOffline");
    }
    return QStringLiteral("statusConnecting");
}

}

MainWindow::MainWindow(WorkspaceModel *model, QWidget *parent)
    : QMainWindow(parent), model_(model) {
    Q_ASSERT(model_ != nullptr);
    setWindowTitle(QStringLiteral("LingTai Workspace — isolated MVP"));
    setMinimumSize(UiMetrics::windowWidth, UiMetrics::windowHeight);
    resize(UiMetrics::windowWidth, UiMetrics::windowHeight);
    setStyleSheet(QString::fromUtf8(workspaceStyleSheet()));

    QWidget *root = new QWidget(this);
    QHBoxLayout *rootLayout = new QHBoxLayout(root);
    rootLayout->setContentsMargins(UiMetrics::panelSpacing, UiMetrics::panelSpacing,
                                   UiMetrics::panelSpacing, UiMetrics::panelSpacing);
    rootLayout->setSpacing(UiMetrics::panelSpacing);
    rootLayout->addWidget(buildSidebar());
    rootLayout->addWidget(buildConversationPane(), 1);
    rootLayout->addWidget(buildTaskPane());
    setCentralWidget(root);

    connect(model_, &WorkspaceModel::snapshotChanged, this, &MainWindow::rebuildWorkspace);
    connect(model_, &WorkspaceModel::stateChanged, this, &MainWindow::updateState);
    connect(model_, &WorkspaceModel::actionError, this, &MainWindow::showActionError);
    connect(chatList_, &QListWidget::itemClicked, this, &MainWindow::selectConversation);
    connect(sendButton_, &QPushButton::clicked, this, &MainWindow::sendComposerMessage);
    connect(composer_, &QLineEdit::returnPressed, this, &MainWindow::sendComposerMessage);
}

QWidget *MainWindow::buildSidebar() {
    QFrame *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("sidebar"));
    panel->setFixedWidth(UiMetrics::sidebarWidth);
    QVBoxLayout *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(UiMetrics::panelPadding, UiMetrics::panelPadding,
                               UiMetrics::panelPadding, UiMetrics::panelPadding);
    layout->setSpacing(10);

    QLabel *eyebrow = new QLabel(QStringLiteral("L IN G T A I  /  WORKSPACE"), panel);
    eyebrow->setObjectName(QStringLiteral("eyebrow"));
    layout->addWidget(eyebrow);
    QLabel *title = new QLabel(QStringLiteral("Conversations"), panel);
    title->setObjectName(QStringLiteral("appTitle"));
    layout->addWidget(title);
    QLabel *subtitle = new QLabel(QStringLiteral("Tasks and context in one view"), panel);
    subtitle->setObjectName(QStringLiteral("muted"));
    layout->addWidget(subtitle);

    QLineEdit *search = new QLineEdit(panel);
    search->setObjectName(QStringLiteral("search"));
    search->setPlaceholderText(QStringLiteral("Search conversations"));
    layout->addWidget(search);

    chatList_ = new QListWidget(panel);
    chatList_->setSpacing(2);
    chatList_->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(chatList_, 1);

    QLabel *scope = new QLabel(QStringLiteral("Local workspace • no Telegram login"), panel);
    scope->setObjectName(QStringLiteral("muted"));
    scope->setWordWrap(true);
    layout->addWidget(scope);
    return panel;
}

QWidget *MainWindow::buildConversationPane() {
    QFrame *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("conversation"));
    QVBoxLayout *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(UiMetrics::panelPadding, UiMetrics::panelPadding,
                               UiMetrics::panelPadding, UiMetrics::panelPadding);
    layout->setSpacing(10);

    QHBoxLayout *header = new QHBoxLayout();
    header->setSpacing(10);
    QLabel *avatar = makeAvatar(QStringLiteral("LW"), QStringLiteral("#2aabee"), panel);
    header->addWidget(avatar);
    QVBoxLayout *heading = new QVBoxLayout();
    heading->setSpacing(1);
    conversationTitle_ = new QLabel(QStringLiteral("Select a conversation"), panel);
    conversationTitle_->setObjectName(QStringLiteral("appTitle"));
    conversationTitle_->setStyleSheet(QStringLiteral("font-size: 17px;"));
    heading->addWidget(conversationTitle_);
    conversationSubtitle_ = new QLabel(QStringLiteral("Fixture-backed workspace"), panel);
    conversationSubtitle_->setObjectName(QStringLiteral("muted"));
    heading->addWidget(conversationSubtitle_);
    header->addLayout(heading);
    header->addStretch(1);
    statusBadge_ = new QLabel(QStringLiteral("Offline"), panel);
    statusBadge_->setObjectName(QStringLiteral("statusOffline"));
    header->addWidget(statusBadge_);
    layout->addLayout(header);

    QFrame *rule = new QFrame(panel);
    rule->setFrameShape(QFrame::HLine);
    rule->setStyleSheet(QStringLiteral("color: #e3e9f1;"));
    layout->addWidget(rule);

    timelineScroll_ = new QScrollArea(panel);
    timelineScroll_->setWidgetResizable(true);
    QWidget *timeline = new QWidget(timelineScroll_);
    timelineLayout_ = new QVBoxLayout(timeline);
    timelineLayout_->setContentsMargins(4, 4, 4, 4);
    timelineLayout_->setSpacing(9);
    timelineLayout_->addStretch(1);
    timelineScroll_->setWidget(timeline);
    layout->addWidget(timelineScroll_, 1);

    QHBoxLayout *composerLayout = new QHBoxLayout();
    composerLayout->setSpacing(8);
    composer_ = new QLineEdit(panel);
    composer_->setObjectName(QStringLiteral("composer"));
    composer_->setPlaceholderText(QStringLiteral("Write a local workspace reply…"));
    composerLayout->addWidget(composer_, 1);
    sendButton_ = new QPushButton(QStringLiteral("Send"), panel);
    sendButton_->setObjectName(QStringLiteral("send"));
    sendButton_->setMinimumHeight(38);
    composerLayout->addWidget(sendButton_);
    layout->addLayout(composerLayout);

    QLabel *notice = new QLabel(QStringLiteral("Isolated fork-contained MVP • not native Telegram integration"), panel);
    notice->setObjectName(QStringLiteral("muted"));
    notice->setAlignment(Qt::AlignCenter);
    layout->addWidget(notice);
    return panel;
}

QWidget *MainWindow::buildTaskPane() {
    QFrame *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("taskPanel"));
    panel->setFixedWidth(UiMetrics::taskPanelWidth);
    QVBoxLayout *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(UiMetrics::panelPadding, UiMetrics::panelPadding,
                               UiMetrics::panelPadding, UiMetrics::panelPadding);
    layout->setSpacing(12);

    QLabel *eyebrow = new QLabel(QStringLiteral("BRIDGE STATUS"), panel);
    eyebrow->setObjectName(QStringLiteral("eyebrow"));
    layout->addWidget(eyebrow);
    statusDetail_ = new QLabel(QStringLiteral("Waiting for data source"), panel);
    statusDetail_->setObjectName(QStringLiteral("muted"));
    statusDetail_->setWordWrap(true);
    layout->addWidget(statusDetail_);

    QFrame *separator = new QFrame(panel);
    separator->setFrameShape(QFrame::HLine);
    separator->setStyleSheet(QStringLiteral("color: #e3e9f1;"));
    layout->addWidget(separator);

    QLabel *taskEyebrow = new QLabel(QStringLiteral("TASK CARD"), panel);
    taskEyebrow->setObjectName(QStringLiteral("eyebrow"));
    layout->addWidget(taskEyebrow);
    QFrame *taskCard = new QFrame(panel);
    taskCard->setObjectName(QStringLiteral("taskCard"));
    QVBoxLayout *taskLayout = new QVBoxLayout(taskCard);
    taskLayout->setContentsMargins(12, 12, 12, 12);
    taskLayout->setSpacing(8);
    taskTitle_ = new QLabel(QStringLiteral("No active task"), taskCard);
    taskTitle_->setObjectName(QStringLiteral("appTitle"));
    taskTitle_->setStyleSheet(QStringLiteral("font-size: 16px;"));
    taskTitle_->setWordWrap(true);
    taskLayout->addWidget(taskTitle_);
    taskProgress_ = new QLabel(QStringLiteral("0%"), taskCard);
    taskProgress_->setObjectName(QStringLiteral("muted"));
    taskLayout->addWidget(taskProgress_);
    taskUpdated_ = new QLabel(QStringLiteral("Not updated"), taskCard);
    taskUpdated_->setObjectName(QStringLiteral("muted"));
    taskLayout->addWidget(taskUpdated_);
    taskLines_ = new QLabel(taskCard);
    taskLines_->setObjectName(QStringLiteral("muted"));
    taskLines_->setWordWrap(true);
    taskLayout->addWidget(taskLines_);
    layout->addWidget(taskCard);

    QLabel *limits = new QLabel(QStringLiteral("Data source boundary\n\nFixture → deterministic demo\nHTTP → loopback REST only\n\nNo Telegram IDs, History, MTP, TDLib, storage, or credentials are used by this shell."), panel);
    limits->setObjectName(QStringLiteral("muted"));
    limits->setWordWrap(true);
    layout->addWidget(limits);
    layout->addStretch(1);
    QLabel *footer = new QLabel(QStringLiteral("LingTai Workspace MVP\nQt Widgets + Network"), panel);
    footer->setObjectName(QStringLiteral("muted"));
    footer->setAlignment(Qt::AlignRight);
    layout->addWidget(footer);
    return panel;
}

void MainWindow::rebuildWorkspace() {
    rebuildChatList();
    rebuildTimeline();
    rebuildTaskCard();
    const Chat *selected = nullptr;
    for (const Chat &chat : model_->snapshot().chats) {
        if (chat.chatId == model_->selectedChatId()) {
            selected = &chat;
            break;
        }
    }
    if (selected == nullptr) {
        conversationTitle_->setText(QStringLiteral("Select a conversation"));
        conversationSubtitle_->setText(QStringLiteral("Fixture-backed workspace"));
    } else {
        conversationTitle_->setText(selected->title);
        conversationSubtitle_->setText(selected->handle + QStringLiteral(" • ") + (selected->online ? QStringLiteral("online") : QStringLiteral("workspace")));
    }
}

void MainWindow::selectConversation(QListWidgetItem *item) {
    if (item != nullptr) {
        model_->selectChat(item->data(Qt::UserRole).toLongLong());
    }
}

void MainWindow::sendComposerMessage() {
    model_->sendCurrentMessage(composer_->text());
    composer_->clear();
    composer_->setFocus();
}

void MainWindow::showActionError(const QString &message) {
    statusDetail_->setText(message);
}

void MainWindow::updateState(const QString &label, const QString &detail) {
    statusBadge_->setText(label);
    statusBadge_->setObjectName(stateObjectName(label));
    statusBadge_->style()->unpolish(statusBadge_);
    statusBadge_->style()->polish(statusBadge_);
    statusBadge_->update();
    statusDetail_->setText(detail);
}

void MainWindow::rebuildChatList() {
    chatList_->blockSignals(true);
    chatList_->clear();
    for (const Chat &chat : model_->snapshot().chats) {
        QListWidgetItem *item = new QListWidgetItem(chatList_);
        item->setData(Qt::UserRole, QVariant::fromValue(chat.chatId));
        item->setSizeHint(QSize(0, 62));
        item->setText(QStringLiteral("%1\n%2   %3").arg(chat.title, chat.preview, chat.time));
        item->setToolTip(chat.preview);
        item->setForeground(QColor(QStringLiteral("#172033")));
    }
    for (int index = 0; index < chatList_->count(); ++index) {
        QListWidgetItem *item = chatList_->item(index);
        if (item->data(Qt::UserRole).toLongLong() == model_->selectedChatId()) {
            chatList_->setCurrentItem(item);
            break;
        }
    }
    chatList_->blockSignals(false);
}

void MainWindow::rebuildTimeline() {
    clearLayout(timelineLayout_);
    timelineLayout_->addStretch(1);
    for (const Message &message : model_->currentMessages()) {
        const bool outgoing = message.direction == QStringLiteral("outgoing");
        QFrame *bubble = new QFrame(timelineScroll_->widget());
        bubble->setObjectName(outgoing ? QStringLiteral("bubbleOutgoing") : QStringLiteral("bubbleIncoming"));
        bubble->setMaximumWidth(620);
        QVBoxLayout *bubbleLayout = new QVBoxLayout(bubble);
        bubbleLayout->setContentsMargins(12, 9, 12, 9);
        bubbleLayout->setSpacing(3);
        QLabel *sender = new QLabel(message.sender + QStringLiteral("  ·  ") + message.time, bubble);
        sender->setObjectName(QStringLiteral("bubbleSender"));
        bubbleLayout->addWidget(sender);
        QLabel *body = new QLabel(message.text, bubble);
        body->setObjectName(QStringLiteral("bubbleText"));
        body->setWordWrap(true);
        bubbleLayout->addWidget(body);
        QHBoxLayout *line = new QHBoxLayout();
        line->addStretch(1);
        QLabel *time = new QLabel(outgoing ? QStringLiteral("sent") : QStringLiteral("received"), bubble);
        time->setObjectName(QStringLiteral("bubbleTime"));
        line->addWidget(time);
        bubbleLayout->addLayout(line);

        QHBoxLayout *row = new QHBoxLayout();
        row->setContentsMargins(outgoing ? 80 : 0, 0, outgoing ? 0 : 80, 0);
        if (outgoing) {
            row->addStretch(1);
        }
        row->addWidget(bubble);
        if (!outgoing) {
            row->addStretch(1);
        }
        timelineLayout_->addLayout(row);
    }
    QTimer::singleShot(0, this, [this]() {
        timelineScroll_->verticalScrollBar()->setValue(timelineScroll_->verticalScrollBar()->maximum());
    });
}

void MainWindow::rebuildTaskCard() {
    const TaskCard &card = model_->snapshot().taskCard;
    taskTitle_->setText(card.title.isEmpty() ? QStringLiteral("No active task") : card.title);
    taskProgress_->setText(QStringLiteral("%1% complete").arg(card.progress));
    taskUpdated_->setText(card.updated.isEmpty() ? card.footer : QStringLiteral("Updated %1 • %2").arg(card.updated, card.footer));
    taskLines_->setText(card.lines.isEmpty() ? QStringLiteral("No task details available") : QStringLiteral("• ") + card.lines.join(QStringLiteral("\n• ")));
}

QLabel *MainWindow::makeAvatar(const QString &initials, const QString &color, QWidget *parent) const {
    QLabel *avatar = new QLabel(initials, parent);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setFixedSize(UiMetrics::avatarSize, UiMetrics::avatarSize);
    avatar->setStyleSheet(QStringLiteral("background: %1; color: white; border-radius: %2px; font-weight: 700;").arg(color).arg(UiMetrics::avatarSize / 2));
    return avatar;
}

void MainWindow::clearLayout(QVBoxLayout *layout) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }
}
