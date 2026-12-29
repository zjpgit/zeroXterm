#include "common/i18n.h"
#include "window.h"
#include "common/Logger.h"
#include "common/ui.h"
using namespace UiKit;

namespace
{
constexpr int historyLimit = 20;

bool sameEndpoint(const Endpoint &a, const Endpoint &b)
{
    return a.port == b.port && a.user == b.user && a.host.compare(b.host, Qt::CaseInsensitive) == 0;
}

QLabel *plainLabel(const QString &text, const QString &role)
{
    auto label = new QLabel;
    label->setObjectName(role);
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    label->setMinimumWidth(1);
    return label;
}
} // namespace

void Window::buildHome()
{
    auto left = new QWidget;
    left->setMinimumWidth(342);
    auto side = new QVBoxLayout(left);
    side->setContentsMargins(0, 0, 0, 0);
    title(bar(side), "remote-files", QT_TRANSLATE_NOOP("I18n", "远程文件"), "SFTP");
    side->addStretch();
    side->addWidget(symbol("empty-directory", 36), 0, Qt::AlignHCenter);
    auto hint = new QLabel;
    I18n::bind(hint, "text", QT_TRANSLATE_NOOP("I18n", "选择连接后查看远程文件"));
    side->addWidget(hint, 0, Qt::AlignHCenter);
    side->addStretch();
    browsers->addWidget(left);

    auto home = new QWidget;
    home->setObjectName("homePanel");
    auto layout = new QVBoxLayout(home);
    layout->setContentsMargins(32, 28, 32, 24);
    layout->setSpacing(20);
    auto heading = new QHBoxLayout;
    heading->setSpacing(10);
    heading->addWidget(symbol("clock", 21));
    auto recent = plainLabel({}, "recentHeading");
    I18n::bind(recent, "text", QT_TRANSLATE_NOOP("I18n", "最近连接"));
    heading->addWidget(recent);
    recentCount = new QLabel;
    recentCount->setObjectName("badge");
    heading->addWidget(recentCount, 0, Qt::AlignVCenter);
    heading->addStretch();
    auto create = button("dialog-connect", QT_TRANSLATE_NOOP("I18n", "新建连接"), "Ctrl+Shift+T", "outline");
    heading->addWidget(create);
    connect(create, &QPushButton::clicked, this,
            [this]()
            {
                connectDialog(false);
            });
    layout->addLayout(heading);
    recentList = new QScrollArea;
    recentList->setFrameShape(QFrame::NoFrame);
    recentList->setWidgetResizable(true);
    recentList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(recentList, 1);
    consoles->addWidget(home);

    QSettings config;
    const bool legacy = !config.contains("recentConnections/size") && config.contains("host");
    const int count = legacy ? 1 : qMin(historyLimit, config.beginReadArray("recentConnections"));
    for (int i = 0; i < count; ++i)
    {
        if (!legacy)
        {
            config.setArrayIndex(i);
        }
        Endpoint endpoint{config.value("host").toString(), config.value("port", 22).toInt(),
                          config.value("user").toString(), config.value("name").toString().trimmed()};
        if (!endpoint.host.isEmpty() && !endpoint.user.isEmpty() && endpoint.port > 0 && endpoint.port <= 65535)
        {
            history.append({endpoint, config.value("ip").toString(), config.value("connectedAt").toDateTime()});
        }
    }
    if (!legacy)
    {
        config.endArray();
    }
    refreshRecent();
    selectTab(-1);
}

void Window::showHome()
{
    consoles->setCurrentIndex(0);
    browsers->setCurrentIndex(0);
    address->setText("SSH");
    address->setToolTip({});
    status->clear();
    status->setStyleSheet({});
    reconnect->setEnabled(false);
    I18n::bind(stopButton, "text", QT_TRANSLATE_NOOP("I18n", "断开"));
    stopButton->setEnabled(false);
    search->setEnabled(false);
    cipher->setText("SSH2");
    updateStatus();
}

void Window::rememberConnection(const Endpoint &endpoint, const QString &ip)
{
    for (int i = history.size() - 1; i >= 0; --i)
    {
        if (sameEndpoint(history[i].endpoint, endpoint))
        {
            history.removeAt(i);
        }
    }
    history.prepend({endpoint, ip, QDateTime::currentDateTime()});
    if (history.size() > historyLimit)
    {
        history.removeLast();
    }
    saveRecent();
}

void Window::saveRecent()
{
    QSettings config;
    config.remove("recentConnections");
    config.beginWriteArray("recentConnections", history.size());
    for (int i = 0; i < history.size(); ++i)
    {
        config.setArrayIndex(i);
        const auto &item = history[i];
        config.setValue("host", item.endpoint.host);
        config.setValue("port", item.endpoint.port);
        config.setValue("user", item.endpoint.user);
        config.setValue("name", item.endpoint.name);
        config.setValue("ip", item.ip);
        config.setValue("connectedAt", item.connectedAt);
    }
    config.endArray();
    config.sync();
    if (config.status() != QSettings::NoError)
    {
        Logger::error("保存最近连接", QString("写入配置失败，错误码 %1").arg(config.status()));
    }
    refreshRecent();
}

void Window::refreshRecent()
{
    recentCount->setText(QString::number(history.size()));
    auto body = new QWidget;
    auto list = new QVBoxLayout(body);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(10);
    if (history.isEmpty())
    {
        list->addStretch();
        list->addWidget(symbol("server", 40), 0, Qt::AlignCenter);
        list->addWidget(plainLabel(I18n::tr("暂无最近连接"), "recentTitle"), 0, Qt::AlignCenter);
        list->addWidget(plainLabel(I18n::tr("首次连接成功后，可从这里再次连接。"), "recentDetail"), 0,
                        Qt::AlignCenter);
    }
    for (const auto &item : history)
    {
        const auto &e = item.endpoint;
        const QString ip = item.ip.isEmpty() ? e.host : item.ip;
        const QString name = e.name.isEmpty() ? ip : e.name;
        const QString host = e.host.contains(':') ? "[" + e.host + "]" : e.host;
        const QString detail = e.user + "@" + host + ":" + QString::number(e.port);
        auto row = new QPushButton;
        row->setObjectName("recentRow");
        row->setAccessibleName(I18n::tr("连接 ") + name + " " + detail);
        row->setToolTip((name + "\n" + detail).toHtmlEscaped());
        row->setCursor(Qt::PointingHandCursor);
        row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto line = new QHBoxLayout(row);
        line->setContentsMargins(18, 0, 18, 0);
        line->setSpacing(14);
        auto server = symbol("server", 20);
        server->setObjectName("recentIcon");
        server->setAlignment(Qt::AlignCenter);
        server->setFixedSize(38, 38);
        line->addWidget(server);
        auto text = new QVBoxLayout;
        text->setSpacing(3);
        text->setAlignment(Qt::AlignVCenter);
        text->addWidget(plainLabel(name, "recentTitle"));
        text->addWidget(plainLabel(detail, "recentDetail"));
        line->addLayout(text, 1);
        auto date = item.connectedAt.toLocalTime();
        auto stamp =
            new QLabel(date.date() == QDate::currentDate() ? I18n::tr("今天 %1").arg(date.toString("HH:mm"))
                                                           : date.toString("yyyy-MM-dd HH:mm"));
        stamp->setObjectName("recentDetail");
        line->addWidget(stamp);
        auto action = new QLabel(I18n::tr("连接"));
        action->setObjectName("recentAction");
        line->addWidget(action);
        for (auto label : row->findChildren<QLabel *>())
        {
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        list->addWidget(row);
        connect(row, &QPushButton::clicked, this,
                [this, e]()
                {
                    connectDialog(false, e);
                });
        row->setContextMenuPolicy(Qt::ActionsContextMenu);
        auto remove = new QAction(I18n::tr("从最近连接中移除"), row);
        row->addAction(remove);
        connect(remove, &QAction::triggered, this,
                [this, e]()
                {
                    for (int i = 0; i < history.size(); ++i)
                    {
                        if (sameEndpoint(history[i].endpoint, e))
                        {
                            history.removeAt(i);
                            saveRecent();
                            break;
                        }
                    }
                });
    }
    list->addStretch();
    if (auto old = recentList->takeWidget())
    {
        old->deleteLater();
    }
    recentList->setWidget(body);
}
