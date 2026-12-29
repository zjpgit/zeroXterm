#pragma once
#include <QtWidgets>
namespace UiKit
{
QIcon icon(const QString &name);
QPushButton *button(QString name, QString text, QString tooltip = {}, QString role = {});
QLabel *symbol(QString name, int size = 18);
QHBoxLayout *bar(QVBoxLayout *parent, int height = 50);
void title(QHBoxLayout *row, QString name, QString text, QString badge = {});
QString bytes(quint64 amount);
QString entryIcon(QString name, QString kind);
} // namespace UiKit
