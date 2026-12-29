#include "common/i18n.h"
#include "window.h"
#include "common/ui.h"
#include "common/dialog.h"
#include "common/Logger.h"
using namespace UiKit;
void SessionPage::buildTransfers(QVBoxLayout *layout)
{
    transfers = new QWidget;
    auto box = new QVBoxLayout(transfers);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);
    auto top = bar(box, 43);
    top->addWidget(symbol("downloads"));
    auto label = new QLabel;
    I18n::bind(label, "text", QT_TRANSLATE_NOOP("I18n", "下载任务"));
    label->setObjectName("heading");
    top->addWidget(label);
    jobCount = new QLabel;
    jobCount->setObjectName("badge");
    top->addWidget(jobCount, 0, Qt::AlignVCenter);
    top->addStretch();
    auto clean = button("clear-completed", QT_TRANSLATE_NOOP("I18n", "清除已完成"));
    auto fold = button("next", {}, QT_TRANSLATE_NOOP("I18n", "展开或收起"));
    top->addWidget(clean);
    top->addWidget(fold);
    jobs = new QTableWidget(0, 5);
    jobs->setShowGrid(false);
    jobs->horizontalHeader()->hide();
    jobs->verticalHeader()->hide();
    jobs->verticalHeader()->setDefaultSectionSize(47);
    jobs->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    jobs->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    jobs->setColumnWidth(2, 185);
    jobs->setColumnWidth(3, 158);
    jobs->setColumnWidth(4, 116);
    jobs->setEditTriggers(QAbstractItemView::NoEditTriggers);
    jobs->setSelectionMode(QAbstractItemView::NoSelection);
    box->addWidget(jobs);
    layout->addWidget(transfers);
    transfers->hide();
    connect(fold, &QPushButton::clicked, this,
            [this, fold]()
            {
                jobs->setVisible(jobs->isHidden());
                fold->setIcon(icon(jobs->isHidden() ? "previous" : "next"));
            });
    connect(clean, &QPushButton::clicked, this,
            [this]()
            {
                for (auto job : taskRows.keys())
                {
                    if (jobs->item(jobs->row(taskRows[job]), 3)->data(Qt::UserRole).toString() == "已完成")
                    {
                        forget(job);
                    }
                }
            });
}
void SessionPage::setJobState(int row, const QString &key)
{
    auto item = jobs->item(row, 3);
    item->setData(Qt::UserRole, key);
    item->setText(I18n::text(key));
}

void SessionPage::translateTransfers()
{
    for (int row = 0; row < jobs->rowCount(); ++row)
    {
        auto item = jobs->item(row, 3);
        item->setText(I18n::text(item->data(Qt::UserRole).toString()));
        auto progress = jobs->item(row, 2);
        if (progress->data(Qt::UserRole).isValid())
        {
            progress->setText(I18n::tr("%1 / %2 项")
                                  .arg(progress->data(Qt::UserRole).toULongLong())
                                  .arg(progress->data(Qt::UserRole + 1).toULongLong()));
        }
    }
}

void SessionPage::progress(Job job, quint64 current, quint64 total, QString state)
{
    if (!active.contains(job))
    {
        return;
    }
    int row = jobs->row(taskRows[job]);
    auto gauge = qobject_cast<QProgressBar *>(jobs->cellWidget(row, 1));
    if (total)
    {
        gauge->setRange(0, 100);
        gauge->setValue(int(double(current) * 100 / total));
    }
    if (job->directory)
    {
        jobs->item(row, 2)->setData(Qt::UserRole, current);
        jobs->item(row, 2)->setData(Qt::UserRole + 1, total);
    }
    jobs->item(row, 2)->setText(job->directory ? I18n::tr("%1 / %2 项").arg(current).arg(total)
                                               : bytes(current) + " / " + bytes(total));
    if (!job->paused && !job->cancelled)
    {
        setJobState(row, state);
    }
}
void SessionPage::finish(Job job, QString state, QString details)
{
    if (!active.removeOne(job))
    {
        return;
    }
    owner.reserved.remove(job->target.toCaseFolded());
    owner.updatePage(this);
    int row = jobs->row(taskRows[job]);
    bool success = state == "已完成";
    auto gauge = qobject_cast<QProgressBar *>(jobs->cellWidget(row, 1));
    if (!gauge->maximum() || success)
    {
        gauge->setRange(0, 100);
        gauge->setValue(success ? 100 : 0);
    }
    auto info = jobs->item(row, 3);
    setJobState(row, state);
    info->setToolTip(details.toHtmlEscaped());
    info->setForeground(QColor(success ? "#52dfbf" : "#ffbb85"));
    if (success)
    {
        info->setIcon(icon("completed"));
    }
    auto panel = new QWidget;
    auto actions = new QHBoxLayout(panel);
    actions->setContentsMargins(0, 0, 0, 0);
    auto action =
        button(success ? "open-folder" : "retry", {},
               success ? QT_TRANSLATE_NOOP("I18n", "打开所在目录") : QT_TRANSLATE_NOOP("I18n", "重新下载"));
    auto report = button("help", {}, QT_TRANSLATE_NOOP("I18n", "查看详情"));
    auto remove = button("cancel", {}, QT_TRANSLATE_NOOP("I18n", "移除记录"));
    actions->addWidget(action);
    actions->addWidget(report);
    actions->addWidget(remove);
    jobs->setCellWidget(row, 4, panel);
    auto original = server;
    connect(action, &QPushButton::clicked, this,
            [this, original, job, success]()
            {
                if (success)
                {
                    launchFolder(QFileInfo(job->target).absolutePath());
                }
                else if (online && original.host == server.host && original.port == server.port &&
                         original.user == server.user)
                {
                    download(job->source, job->directory);
                }
                else
                {
                    Dialog::inform(this, I18n::tr("重新下载"), I18n::tr("请先用原账号连接到原服务器。"));
                }
            });
    connect(remove, &QPushButton::clicked, this,
            [this, job]()
            {
                forget(job);
            });
    connect(report, &QPushButton::clicked, this,
            [this, job, details, state]()
            {
                Dialog dialog(this, "dialog-download", I18n::tr("下载详情 · ") + I18n::text(state));
                dialog.setSizeGripEnabled(true);
                auto layout = dialog.body();
                auto text = new QPlainTextEdit(job->source + "\n" + job->target + "\n\n" + details);
                text->setReadOnly(true);
                layout->addWidget(text);
                dialog.resize(580, 320);
                dialog.exec();
            });
}
void SessionPage::forget(Job job)
{
    int row = jobs->row(taskRows.take(job));
    jobs->removeRow(row);
    jobs->setFixedHeight(qMin(3, jobs->rowCount()) * 47 + 2);
    jobCount->setText(QString::number(jobs->rowCount()));
    owner.updatePage(this);
}
void SessionPage::launchFolder(const QString &path)
{
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
    {
        Logger::error("打开下载目录", path);
        Dialog::inform(this, I18n::tr("打开失败"), I18n::tr("无法打开本地目录"));
    }
}
