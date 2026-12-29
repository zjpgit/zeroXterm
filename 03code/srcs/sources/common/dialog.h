#pragma once
#include <QDialog>

class QVBoxLayout;

namespace UiKit
{
class Dialog : public QDialog
{
public:
    Dialog(QWidget *parent, const QString &iconName, const QString &caption, const QString &badge = {});
    QVBoxLayout *body() const;
    void addActions(const QString &action, DialogCode defaultAction = Accepted);
    static bool confirm(QWidget *parent, const QString &iconName, const QString &caption, const QString &message,
                        const QString &action);
    static void inform(QWidget *parent, const QString &caption, const QString &message);
    static QString selectDirectory(QWidget *parent, const QString &initial);

private:
    QVBoxLayout *content;
};
} // namespace UiKit
