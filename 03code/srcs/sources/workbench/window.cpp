#include "common/i18n.h"
#include "window.h"
#include "login/login.h"
#include "common/ui.h"
#include "common/dialog.h"
#include "common/Logger.h"
#include "widgets/terminal.h"
using namespace UiKit;

Window::Window()
{
    setWindowFlag(Qt::FramelessWindowHint);
    setWindowTitle("zeroXterm");
    setWindowIcon(icon("logo"));
    resize(1380, 865);
    setMinimumSize(930, 580);
    QSettings config;
    auto root = new QWidget;
    setCentralWidget(root);
    auto layout = new QVBoxLayout(root);
    layout->setSpacing(0);
    layout->setContentsMargins(0, 0, 0, 0);
    auto top = bar(layout, 65);
    top->addWidget(symbol("logo", 34));
    auto brand = new QLabel("zeroXterm");
    brand->setObjectName("brand");
    top->addWidget(brand);
    top->addSpacing(22);
    top->addWidget(symbol("server"));
    address = new QLabel;
    address->setTextFormat(Qt::PlainText);
    address->setObjectName("address");
    address->setMinimumWidth(1);
    address->setMaximumWidth(325);
    top->addWidget(address);
    status = new QLabel;
    top->addWidget(status, 0, Qt::AlignVCenter);
    top->addStretch();
    auto create = button("new-connection", QT_TRANSLATE_NOOP("I18n", "新建连接"), {}, "primary");
    reconnect = button("reconnect", QT_TRANSLATE_NOOP("I18n", "重新连接"), {}, "outline");
    stopButton = button("disconnect", QT_TRANSLATE_NOOP("I18n", "断开"), {}, "outline");
    top->addWidget(create);
    top->addWidget(reconnect);
    top->addWidget(stopButton);
    auto configButton = button("settings", {}, QT_TRANSLATE_NOOP("I18n", "界面设置"));
    configButton->setObjectName("settingsButton");
    top->addWidget(configButton);
    addWindowControls(top);
    split = new QSplitter;
    split->setHandleWidth(3);
    split->setChildrenCollapsible(false);

    browsers = new QStackedWidget;
    auto right = new QWidget;
    auto column = new QVBoxLayout(right);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    auto head = bar(column);
    buildTabStrip(head);
    auto add = button({}, "+", QT_TRANSLATE_NOOP("I18n", "新建连接  Ctrl+Shift+T"));
    add->setObjectName("addTab");
    add->setFixedSize(30, 30);
    head->addWidget(add);
    search = button("search", {}, QT_TRANSLATE_NOOP("I18n", "查找终端内容  Ctrl+Shift+F"));
    expand = button("maximize", {}, QT_TRANSLATE_NOOP("I18n", "最大化终端"));
    head->addWidget(search);
    head->addWidget(expand);
    consoles = new QStackedWidget;
    column->addWidget(consoles, 1);
    split->addWidget(browsers);
    split->addWidget(right);
    split->setSizes({425, 900});
    layout->addWidget(split, 1);
    downloads = new QVBoxLayout;
    downloads->setSpacing(0);
    layout->addLayout(downloads);
    auto foot = bar(layout, 32);
    foot->addWidget(symbol("ssh-security", 15));
    cipher = new QLabel;
    foot->addWidget(cipher);
    foot->addSpacing(12);
    foot->addWidget(symbol("clock", 14));
    duration = new QLabel;
    foot->addWidget(duration);
    foot->addStretch();
    dimensions = new QLabel;
    foot->addWidget(dimensions);
    foot->addWidget(new QLabel("   |   UTF-8   |   LF"));
    auto timer = new QTimer(this);
    timer->start(1000);

    connect(timer, &QTimer::timeout, this, &Window::updateStatus);
    connect(create, &QPushButton::clicked, this,
            [this]()
            {
                connectDialog(false);
            });
    connect(add, &QPushButton::clicked, create, &QPushButton::click);
    connect(reconnect, &QPushButton::clicked, this,
            [this]()
            {
                connectDialog(true);
            });
    connect(stopButton, &QPushButton::clicked, this,
            [this]()
            {
                auto page = current();
                if (page && page->confirmStop() && page->session)
                {
                    page->session->stop();
                    stopButton->setEnabled(false);
                }
            });
    connect(configButton, &QPushButton::clicked, this, &Window::settings);
    connect(search, &QPushButton::clicked, this,
            [this]()
            {
                if (auto page = current())
                {
                    page->find();
                }
            });
    connect(expand, &QPushButton::clicked, this, &Window::toggleFullscreen);
    connect(new QShortcut(QKeySequence("Ctrl+Shift+T"), this), &QShortcut::activated, this,
            [this]()
            {
                connectDialog(false);
            });
    connect(new QShortcut(QKeySequence("Ctrl+Shift+W"), this), &QShortcut::activated, this,
            [this]()
            {
                if (selected)
                {
                    closeTab(tabs->currentIndex());
                }
            });
    for (int direction : {1, -1})
    {
        connect(new QShortcut(QKeySequence(direction > 0 ? "Ctrl+Tab" : "Ctrl+Shift+Tab"), this),
                &QShortcut::activated, this,
                [this, direction]()
                {
                    const int count = tabs->count() + 1;
                    const int position = selected ? tabs->currentIndex() + 1 : 0;
                    selectTab((position + direction + count) % count - 1);
                });
    }
    buildHome();
    restoreGeometry(config.value("geometry").toByteArray());
    split->restoreState(config.value("split").toByteArray());
}
Window::~Window()
{
    selected = nullptr;
    for (auto page : pages)
    {
        if (page->session)
        {
            page->session->stop();
        }
    }
    while (!pages.isEmpty())
    {
        delete pages.takeLast();
    }
}
SessionPage *Window::current() const
{
    return selected;
}
SessionPage *Window::addPage()
{
    auto page = new SessionPage(*this, nextId++);
    pages.append(page);
    browsers->addWidget(page->left);
    consoles->addWidget(page);
    int index = tabs->addTab(I18n::tr("新建连接"));
    connectionList->setEnabled(true);
    selectTab(index);
    return page;
}
void Window::selectTab(int index)
{
    if (index >= 0 && tabs->currentIndex() != index)
    {
        tabs->setCurrentIndex(index);
        return;
    }
    auto page = pages.value(index);
    selected = page;
    homeTab->setChecked(!page);
    if (tabs->property("homeActive").toBool() != !page)
    {
        tabs->setProperty("homeActive", !page);
        tabs->style()->unpolish(tabs);
        tabs->style()->polish(tabs);
        tabs->update();
    }
    for (auto item : pages)
    {
        item->transfers->setVisible(item == page && !maximized && item->jobs->rowCount() > 0);
    }
    if (!page)
    {
        showHome();
        return;
    }
    browsers->setCurrentWidget(page->left);
    consoles->setCurrentWidget(page);
    updatePage(page);
    if (page->online)
    {
        page->terminal->setFocus();
    }
}
void Window::closeTab(int index)
{
    auto page = pages.value(index);
    if (page)
    {
        closePages({page});
    }
}
void Window::updatePage(SessionPage *page)
{
    const int i = pages.indexOf(page);
    if (i < 0)
    {
        return;
    }
    const auto &e = page->server;
    const QString endpoint = e.host.isEmpty() ? "SSH" : e.user + "@" + e.host + ":" + QString::number(e.port);
    const QString state = page->online    ? I18n::tr("已连接")
                          : page->session ? I18n::tr("连接中")
                                          : I18n::tr("未连接");
    QString label = QString::number(page->id) + "  " + (e.name.isEmpty() ? e.user + "@" + e.host : e.name);
    if (!page->active.isEmpty())
    {
        label += QString("  ↓%1").arg(page->active.size());
    }
    tabs->setTabText(i, label.replace("&", "&&"));
    const QString caption = e.name.isEmpty() ? endpoint : e.name + "\n" + endpoint;
    tabs->setTabToolTip(i, (caption + " · " + state).toHtmlEscaped());
    tabs->setTabIcon(i, icon(page->online ? "status-online" : page->session ? "refresh" : "status-offline"));
    if (current() != page)
    {
        return;
    }
    page->transfers->setVisible(!maximized && page->jobs->rowCount() > 0);
    search->setEnabled(page->online);
    address->setText(endpoint);
    address->setToolTip(endpoint.toHtmlEscaped());
    status->setText(" ●  " + state + " ");
    status->setStyleSheet(page->online ? "color:#52dfbf;background:#163b36;border-radius:10px;padding:4px;"
                                       : "color:#a2b2c7;");
    reconnect->setEnabled(!e.host.isEmpty() && (!page->session || page->online));
    stopButton->setEnabled(page->session != nullptr);
    I18n::bind(stopButton, "text",
               page->session && !page->online ? QT_TRANSLATE_NOOP("I18n", "取消")
                                              : QT_TRANSLATE_NOOP("I18n", "断开"));
    cipher->setText(page->online ? "SSH2   |   " + page->method : "SSH2");
    updateStatus();
}
void Window::updateStatus()
{
    auto page = current();
    if (!page || !page->online)
    {
        duration->setText("--:--:--");
        dimensions->clear();
        return;
    }
    auto grid = page->terminal->grid();
    dimensions->setText(QString("%1 × %2").arg(grid.width()).arg(grid.height()));
    qint64 elapsed = page->time.elapsed() / 1000;
    duration->setText(QString("%1:%2:%3")
                          .arg(elapsed / 3600, 2, 10, QChar('0'))
                          .arg(elapsed / 60 % 60, 2, 10, QChar('0'))
                          .arg(elapsed % 60, 2, 10, QChar('0')));
}
void Window::toggleFullscreen()
{
    maximized = !maximized;
    browsers->setVisible(!maximized);
    expand->setIcon(icon(maximized ? "minimize" : "maximize"));
    I18n::bind(expand, "toolTip",
               maximized ? QT_TRANSLATE_NOOP("I18n", "还原终端") : QT_TRANSLATE_NOOP("I18n", "最大化终端"));
    selectTab(selected ? tabs->currentIndex() : -1);
}
void Window::connectDialog(bool reuse, Endpoint preset)
{
    auto page = current();
    if (reuse && (!page || (page->session && !page->online)))
    {
        return;
    }
    Login dialog(reuse ? page->server : preset, this);
    if (dialog.exec() != QDialog::Accepted || (reuse && !page->confirmStop()))
    {
        return;
    }
    if (!reuse)
    {
        page = addPage();
    }
    page->reconnectTo(dialog.endpoint(), dialog.takePassword());
}
void Window::closeEvent(QCloseEvent *event)
{
    int count = 0;
    for (auto page : pages)
    {
        count += page->active.size();
    }
    if (count && !Dialog::confirm(this, "dialog-disconnect", I18n::tr("退出 zeroXterm"),
                                  I18n::tr("所有标签中有 %1 个未完成的下载。确认停止并退出？").arg(count),
                                  I18n::tr("停止并退出")))
    {
        event->ignore();
        return;
    }
    QSettings().setValue("geometry", saveGeometry());
    if (!maximized)
    {
        QSettings().setValue("split", split->saveState());
    }
    event->accept();
}
void Window::settings()
{
    Dialog dialog(this, "dialog-settings", I18n::tr("界面设置"));
    dialog.body()->addWidget(new QLabel(I18n::tr("界面语言")));
    auto languages = new QComboBox;
    languages->setObjectName("languageSelector");
    languages->addItem(QStringLiteral("简体中文"), "zh_CN");
    languages->addItem("English", "en_US");
    languages->setCurrentIndex(languages->findData(I18n::language()));
    dialog.body()->addWidget(languages);
    dialog.body()->addWidget(new QLabel(I18n::tr("终端字号（像素）")));
    auto input = new QSpinBox;
    input->setRange(11, 30);
    input->setValue(QSettings().value("fontSize", 16).toInt());
    dialog.body()->addWidget(input);
    dialog.addActions(I18n::tr("确定"));
    input->setFocus();
    input->selectAll();
    if (dialog.exec() == QDialog::Accepted)
    {
        const auto locale = languages->currentData().toString();
        if (locale != I18n::language())
        {
            if (!I18n::load(locale))
            {
                Dialog::inform(this, I18n::tr("界面设置"),
                               I18n::tr("无法加载所选语言包，请检查 translations 目录。"));
                return;
            }
            QSettings config;
            config.setValue("language", locale);
            config.sync();
            if (config.status() != QSettings::NoError)
            {
                Logger::error("Save language preference", QString::number(config.status()));
                Dialog::inform(this, I18n::tr("界面设置"),
                               I18n::tr("无法保存语言偏好，当前设置仅在本次运行中生效。"));
            }
            retranslate();
        }
        const int size = input->value();
        QSettings().setValue("fontSize", size);
        for (auto page : pages)
        {
            page->terminal->setPixelSize(size);
        }
    }
}
void Window::retranslate()
{
    I18n::refresh(this);
    updateWindowButton();
    refreshRecent();
    for (auto page : pages)
    {
        page->translateFiles();
        page->translateTransfers();
        if (page->session && !page->online && page->connectionError.isEmpty())
        {
            const auto &e = page->server;
            page->connectionHint->setText(
                I18n::tr("正在连接 %1").arg(e.user + "@" + e.host + ":" + QString::number(e.port)));
        }
        if (!page->session && page->connectionError.isEmpty())
        {
            page->connectionHint->setText(I18n::tr("连接已断开"));
        }
        updatePage(page);
    }
    if (!selected)
    {
        showHome();
    }
}
SessionPage::SessionPage(Window &host, int number) : id(number), owner(host)
{
    QSettings config;
    showDots = config.value("showDots", true).toBool();

    buildFiles();
    buildTransfers(owner.downloads);
    setObjectName("console");
    terminal = new Terminal;
    terminal->setPixelSize(QSettings().value("fontSize", 16).toInt());
    addWidget(terminal);
    auto welcome = new QWidget;
    auto center = new QVBoxLayout(welcome);
    center->setAlignment(Qt::AlignCenter);
    center->setSpacing(16);
    center->addWidget(symbol("logo", 58), 0, Qt::AlignCenter);
    connectionHint = new QLabel;
    connectionHint->setTextFormat(Qt::PlainText);
    connectionHint->setAlignment(Qt::AlignCenter);
    connectionHint->setWordWrap(true);
    connectionHint->setMaximumWidth(525);
    connectionHint->setObjectName("hint");
    connectionHint->setMinimumWidth(375);
    center->addWidget(connectionHint, 0, Qt::AlignCenter);
    again = button("new-connection", QT_TRANSLATE_NOOP("I18n", "连接服务器"), {}, "primary");
    center->addWidget(again, 0, Qt::AlignCenter);
    addWidget(welcome);

    connect(again, &QPushButton::clicked, this,
            [this]()
            {
                owner.connectDialog(true);
            });
    connect(terminal, &Terminal::menuSearch, this, &SessionPage::find);
    connect(terminal, &Terminal::resized, this,
            [this](QSize size)
            {
                if (owner.current() == this)
                {
                    owner.updateStatus();
                }
                if (session)
                {
                    session->resizeTerminal(size);
                }
            });
    cwdTimer.setSingleShot(true);
    cwdTimer.setInterval(130);
    connect(&cwdTimer, &QTimer::timeout, this,
            [this]()
            {
                commandPending = false;
                if (online && shellPid && !useOsc)
                {
                    session->requestWorkingDirectory(shellPid);
                }
            });
    connect(terminal, &Terminal::shellStarted, this,
            [this](int pid)
            {
                if (online && !shellPid && !useOsc)
                {
                    shellPid = pid;
                    cwdTimer.start();
                }
            });
    connect(terminal, &Terminal::directoryReported, this,
            [this](const QString &folder)
            {
                if (online)
                {
                    useOsc = true;
                    cwdTimer.stop();
                    followDirectory(folder);
                }
            });
    connect(terminal, &Terminal::transmit, this,
            [this](QByteArray data)
            {
                if (online)
                {
                    session->send(data);
                    if (shellPid && !useOsc && (data.contains('\r') || data.contains('\n')))
                    {
                        commandPending = true;
                        cwdTimer.start();
                    }
                }
            });
    idleState();
}
SessionPage::~SessionPage()
{
    if (session)
    {
        session->stop();
        session->wait();
    }
    delete left;
    delete transfers;
}
void SessionPage::find()
{
    if (!online)
    {
        return;
    }
    Dialog dialog(this, "search", I18n::tr("查找终端内容"));
    auto input = new QLineEdit(query);
    input->setPlaceholderText(I18n::tr("输入查找内容"));
    dialog.body()->addWidget(input);
    dialog.addActions(I18n::tr("查找下一处"));
    input->setFocus();
    input->selectAll();
    if (dialog.exec() != QDialog::Accepted)
    {
        terminal->setFocus();
        return;
    }
    query = input->text();
    if (!query.isEmpty() && !terminal->find(query))
    {
        QToolTip::showText(terminal->mapToGlobal(QPoint(20, 20)), I18n::tr("未找到匹配内容"), terminal);
    }
    terminal->setFocus();
}

void SessionPage::reconnectTo(Endpoint target, QByteArray secret)
{
    if (!session)
    {
        start(target, std::move(secret));
        return;
    }
    connect(session, &QThread::finished, this,
            [this, target, secret]() mutable
            {
                start(target, std::move(secret));
            });
    online = false;
    session->stop();
    owner.updatePage(this);
}
void SessionPage::start(Endpoint target, QByteArray password)
{
    server = target;
    peerIp.clear();
    auto worker = new Session(server, std::move(password), terminal->grid(), this);
    session = worker;
    auto endpoint = server.user + "@" + server.host + ":" + QString::number(server.port);
    owner.updatePage(this);
    again->hide();
    connectionError.clear();
    connectionHint->setText(I18n::tr("正在连接 %1").arg(endpoint));
    connect(worker, &Session::verifyHost, this,
            [this, worker, endpoint](QString fingerprint)
            {
                const QString message = I18n::tr("请确认服务器主机密钥指纹\n") + endpoint + "\n\n" + fingerprint +
                                        I18n::tr("\n\n核实无误后是否信任并继续？");
                worker->approve(
                    Dialog::confirm(this, "dialog-verify", I18n::tr("首次连接"), message, I18n::tr("信任并继续")));
            });
    connect(worker, &Session::ready, this,
            [this, worker](QString method, const QString &peerIp)
            {
                online = true;
                this->peerIp = peerIp;
                owner.rememberConnection(server, peerIp);
                terminal->reset();
                setCurrentWidget(terminal);
                if (owner.current() == this)
                {
                    terminal->setFocus();
                }
                worker->resizeTerminal(terminal->grid());
                this->method = method;
                time.start();
                owner.updatePage(this);
                left->setEnabled(true);
                I18n::bind(message, "text", QT_TRANSLATE_NOOP("I18n", "正在读取主目录…"));
                message->show();
            });
    connect(worker, &Session::received, this,
            [this](const QByteArray &bytes)
            {
                terminal->feed(bytes);
                if (shellPid && !useOsc && !commandPending)
                {
                    cwdTimer.start();
                }
            });
    connect(worker, &Session::workingDirectory, this,
            [this](const QString &folder)
            {
                if (useOsc || !online)
                {
                    return;
                }
                if (folder.isEmpty())
                {
                    shellPid = 0;
                    return;
                }
                followDirectory(folder);
            });
    connect(worker, &Session::listing, this,
            [this](QString folder, Entries data, QString reason)
            {
                if (!reason.isEmpty())
                {
                    path->setText(directory);
                    message->setProperty("i18n_text", QVariant());
                    message->setText(reason + I18n::tr("  ·  点击刷新重试"));
                    message->show();
                    return;
                }
                directory = folder;
                path->setText(directory);
                up->setEnabled(folder != "/");
                entries = std::move(data);
                showEntries();
            });
    connect(worker, &Session::progress, this, &SessionPage::progress);
    connect(worker, &Session::completed, this, &SessionPage::finish);
    connect(worker, &Session::failed, this,
            [this](QString reason)
            {
                connectionError = reason;
            });
    connect(worker, &QThread::finished, this,
            [this, worker]()
            {
                connectionHint->setText(connectionError);
                const auto pending = active;
                for (const Job &job : pending)
                {
                    finish(job, QT_TRANSLATE_NOOP("I18n", "连接中断"),
                           I18n::tr("传输未完成，已保留完整文件。重新连接后可重试。"));
                }
                session = nullptr;
                worker->deleteLater();
                idleState();
            });
    worker->start();
}
void SessionPage::followDirectory(const QString &folder)
{
    if (folder == shellPath)
    {
        return;
    }
    const bool initial = shellPath.isEmpty();
    shellPath = folder;
    if (!initial || folder != directory)
    {
        navigate(folder);
    }
}
void SessionPage::idleState()
{
    online = false;
    cwdTimer.stop();
    commandPending = false;
    shellPid = 0;
    useOsc = false;
    shellPath.clear();
    owner.updatePage(this);
    setCurrentIndex(1);
    terminal->reset();

    query.clear();
    if (connectionError.isEmpty())
    {
        connectionHint->setText(server.host.isEmpty() ? I18n::tr("连接服务器，开始远程终端会话")
                                                      : I18n::tr("连接已断开"));
    }
    I18n::bind(again, "text",
               server.host.isEmpty() ? QT_TRANSLATE_NOOP("I18n", "新建连接")
                                     : QT_TRANSLATE_NOOP("I18n", "重新连接"));
    again->show();
    left->setEnabled(false);
    directory.clear();
    entries.clear();
    path->clear();
    showEntries();
    I18n::bind(message, "text", QT_TRANSLATE_NOOP("I18n", "连接后显示远程目录"));
}
bool SessionPage::confirmStop()
{
    return active.isEmpty() || Dialog::confirm(this, "dialog-disconnect", I18n::tr("断开连接"),
                                               I18n::tr("标签 %1 仍有未完成的下载，确认停止下载并断开？").arg(id),
                                               I18n::tr("停止并断开"));
}
