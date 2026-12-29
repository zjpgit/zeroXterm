#include <libssh2.h>
#include "workbench/window.h"
#include "common/Logger.h"
#include "common/dialog.h"
#include "common/i18n.h"
int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QApplication app(argc, argv);
    app.setOrganizationName("zeroXterm");
    app.setApplicationName("zeroXterm");
    app.setStyle("Fusion");
    I18n::loadPreference();
    QFile style(":/qss/dark.qss");
    if (style.open(QIODevice::ReadOnly))
    {
        app.setStyleSheet(QString::fromUtf8(style.readAll()));
    }
    else
    {
        Logger::error("读取深色主题", style.errorString());
    }
    int rc = libssh2_init(0);
    if (rc != 0)
    {
        Logger::error("初始化 libssh2", QString::number(rc));
        UiKit::Dialog::inform(nullptr, I18n::tr("启动失败"), I18n::tr("无法初始化 SSH 组件"));
        return 1;
    }
    {
        Window window;
        window.show();
        rc = app.exec();
    }
    libssh2_exit();
    return rc;
}
