#pragma once
#include <QCoreApplication>

class QWidget;

class I18n final
{
    Q_DECLARE_TR_FUNCTIONS(I18n)
public:
    static QString language();
    static void loadPreference();
    static bool load(const QString &locale);
    static QString text(const QString &key);
    static void bind(QWidget *widget, const char *property, const QString &key);
    static void refresh(QWidget *root);
};
