#pragma once
#include "net/session.h"
#include <QtWidgets>
class Terminal;
class SessionPage;
class Window final : public QMainWindow
{
public:
    Window();
    ~Window() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, long *result) override;

private:
    friend class SessionPage;
    void addWindowControls(QHBoxLayout *top);
    void toggleWindowSize();
    void updateWindowButton();
    void connectDialog(bool reuse, Endpoint preset = {});
    void buildHome();
    void showHome();
    void refreshRecent();
    void rememberConnection(const Endpoint &endpoint, const QString &ip);
    void saveRecent();
    void buildTabStrip(QHBoxLayout *head);
    void showTabMenu(const QPoint &pos);
    void showConnections();
    void closePages(const QVector<SessionPage *> &targets, const QString &action = {});
    SessionPage *addPage();
    SessionPage *current() const;
    void selectTab(int index);
    void closeTab(int index);
    void updatePage(SessionPage *page);
    void updateStatus();
    void settings();
    void retranslate();
    void toggleFullscreen();
    QSet<QString> reserved;
    QTabBar *tabs;
    QPushButton *homeTab, *connectionList;
    SessionPage *selected = nullptr;
    QStackedWidget *browsers, *consoles;
    QScrollArea *recentList;
    QLabel *recentCount;
    struct Recent
    {
        Endpoint endpoint;
        QString ip;
        QDateTime connectedAt;
    };
    QVector<Recent> history;
    QVBoxLayout *downloads;
    QSplitter *split;
    QVector<SessionPage *> pages;
    QPushButton *reconnect, *stopButton, *expand, *search;
    QWidget *titleBar = nullptr;
    QPushButton *windowSizeButton = nullptr;
    QLabel *address, *status, *cipher, *duration, *dimensions;
    bool maximized = false;
    int nextId = 1;
};

class SessionPage final : public QStackedWidget
{
public:
    SessionPage(Window &owner, int number);
    ~SessionPage() override;

private:
    friend class Window;
    const int id;
    bool confirmStop();
    void idleState();
    void start(Endpoint target, QByteArray password);
    void reconnectTo(Endpoint target, QByteArray password);
    void followDirectory(const QString &folder);
    void buildFiles();

    void buildTransfers(QVBoxLayout *layout);
    void showEntries();
    void translateFiles();
    void updateCounts();
    void setJobState(int row, const QString &key);
    void translateTransfers();
    void navigate(const QString &folder);
    void selectedDownload();
    void download(QString source, bool directory);
    void progress(Job job, quint64 current, quint64 total, QString state);
    void finish(Job job, QString state, QString details);
    void forget(Job job);

    void find();

    void launchFolder(const QString &path);
    Session *session = nullptr;
    Endpoint server;
    bool online = false;
    bool showDots = true;
    QString method;
    QString connectionError;
    QString peerIp;
    QString shellPath;
    QTimer cwdTimer;
    int shellPid = 0;
    bool commandPending = false;
    bool useOsc = false;
    Window &owner;
    QElapsedTimer time;
    QWidget *left, *transfers;
    Terminal *terminal;
    QPushButton *again, *up, *downloadButton, *hideButton, *refresh, *home, *copyPath;
    QLabel *message, *counts, *jobCount, *connectionHint;
    QTreeWidget *files;
    QLineEdit *path;
    QString directory;
    Entries entries;
    QTableWidget *jobs;
    QMap<Job, QTableWidgetItem *> taskRows;

    QList<Job> active;
    QString query;
};
