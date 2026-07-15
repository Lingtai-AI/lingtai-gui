#ifndef LINGTAI_WORKSPACE_MAINWINDOW_H
#define LINGTAI_WORKSPACE_MAINWINDOW_H

#include <QMainWindow>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class WorkspaceModel;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(WorkspaceModel *model, QWidget *parent = nullptr);

private slots:
    void rebuildWorkspace();
    void selectConversation(QListWidgetItem *item);
    void sendComposerMessage();
    void showActionError(const QString &message);
    void updateState(const QString &label, const QString &detail);

private:
    QWidget *buildSidebar();
    QWidget *buildConversationPane();
    QWidget *buildTaskPane();
    void rebuildChatList();
    void rebuildTimeline();
    void rebuildTaskCard();
    QLabel *makeAvatar(const QString &initials, const QString &color, QWidget *parent) const;
    void clearLayout(QVBoxLayout *layout);

    WorkspaceModel *model_ = nullptr;
    QListWidget *chatList_ = nullptr;
    QLabel *conversationTitle_ = nullptr;
    QLabel *conversationSubtitle_ = nullptr;
    QLabel *statusBadge_ = nullptr;
    QLabel *statusDetail_ = nullptr;
    QLabel *taskTitle_ = nullptr;
    QLabel *taskProgress_ = nullptr;
    QLabel *taskUpdated_ = nullptr;
    QLabel *taskLines_ = nullptr;
    QVBoxLayout *timelineLayout_ = nullptr;
    QScrollArea *timelineScroll_ = nullptr;
    QLineEdit *composer_ = nullptr;
    QPushButton *sendButton_ = nullptr;
};

#endif
