#include "i18n.h"
#include "Logger.h"
#include <QAbstractButton>
#include <QFileInfo>
#include <QLocale>
#include <QPointer>
#include <QTranslator>
#include <QSettings>

namespace
{
QPointer<QTranslator> applicationPack;
QPointer<QTranslator> qtPack;
QString currentLanguage = "zh_CN";
} // namespace

QString I18n::language()
{
    return currentLanguage;
}

void I18n::loadPreference()
{
    if (!I18n::load(QSettings().value("language", "zh_CN").toString()))
    {
        I18n::load("zh_CN");
    }
}

bool I18n::load(const QString &locale)
{
    if (locale != "zh_CN" && locale != "en_US")
    {
        Logger::error("Unsupported UI language", locale);
        return false;
    }
    if (applicationPack && currentLanguage == locale)
    {
        return true;
    }
    const QString path = QCoreApplication::applicationDirPath() + "/translations/";
    const QString filename = path + "zeroXterm_" + locale + ".qm";
    auto pack = new QTranslator(qApp);
    if (!QFileInfo::exists(filename) || !pack->load(filename) || pack->isEmpty())
    {
        Logger::error("Cannot load language pack", filename);
        delete pack;
        return false;
    }
    QTranslator *qt = nullptr;
    // Qt's built-in source text is English.
    if (locale == "zh_CN")
    {
        qt = new QTranslator(qApp);
        if (!qt->load(path + "qt_zh_CN.qm"))
        {
            Logger::error("Cannot load Qt translations", path + "qt_zh_CN.qm");
            delete qt;
            qt = nullptr;
        }
    }
    if (qt)
    {
        QCoreApplication::installTranslator(qt);
    }
    QCoreApplication::installTranslator(pack);
    delete applicationPack.data();
    delete qtPack.data();
    applicationPack = pack;
    qtPack = qt;
    currentLanguage = locale;
    QLocale::setDefault(QLocale(locale));
    return true;
}

QString I18n::text(const QString &key)
{
    return key.isEmpty() ? QString() : tr(key.toUtf8().constData());
}

void I18n::bind(QWidget *widget, const char *property, const QString &key)
{
    const QByteArray source = QByteArray("i18n_") + property;
    widget->setProperty(source.constData(), key);
    widget->setProperty(property, text(key));
    if (auto button = qobject_cast<QAbstractButton *>(widget))
    {
        button->setAccessibleName(button->text().isEmpty() ? button->toolTip() : button->text());
    }
}

void I18n::refresh(QWidget *root)
{
    // Only update explicitly marked UI properties. User content and remote data are never lookup keys.
    for (auto widget : root->findChildren<QWidget *>())
    {
        for (const auto &property : widget->dynamicPropertyNames())
        {
            if (property.startsWith("i18n_"))
            {
                bind(widget, property.mid(5).constData(), widget->property(property.constData()).toString());
            }
        }
    }
}
