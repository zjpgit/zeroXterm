#include "common/i18n.h"
#include "window.h"
#include "common/ui.h"
#include "common/dialog.h"
#include "common/Logger.h"
using namespace UiKit;

namespace
{
QString remoteChild(const QString &dir, const QString &name)
{
    return dir + (dir == "/" ? "" : "/") + name;
}
class EntryItem final : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override;
};
bool EntryItem::operator<(const QTreeWidgetItem &other) const
{
    bool dir = data(1, Qt::UserRole).toString() == "目录";
    if (dir != (other.data(1, Qt::UserRole).toString() == "目录"))
    {
        return dir == (treeWidget()->header()->sortIndicatorOrder() == Qt::AscendingOrder);
    }
    int col = treeWidget()->sortColumn();
    if (col == 2)
    {
        return data(2, Qt::UserRole).toULongLong() < other.data(2, Qt::UserRole).toULongLong();
    }
    if (col == 3)
    {
        return data(3, Qt::UserRole).toDateTime() < other.data(3, Qt::UserRole).toDateTime();
    }
    return QTreeWidgetItem::operator<(other);
}
} // namespace
void SessionPage::buildFiles()
{
    left = new QWidget;
    left->setMinimumWidth(342);
    auto layout = new QVBoxLayout(left);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto heading = bar(layout);
    title(heading, "remote-files", QT_TRANSLATE_NOOP("I18n", "远程文件"), "SFTP");
    downloadButton = button("download", QT_TRANSLATE_NOOP("I18n", "下载"), {}, "accent");
    heading->addWidget(downloadButton);
    auto nav = bar(layout, 56);
    up = button("parent-directory", {}, QT_TRANSLATE_NOOP("I18n", "上一级"));
    refresh = button("refresh", {}, QT_TRANSLATE_NOOP("I18n", "刷新目录"));
    home = button("home", {}, QT_TRANSLATE_NOOP("I18n", "返回主目录"));
    nav->addWidget(up);
    nav->addWidget(refresh);
    nav->addWidget(home);
    path = new QLineEdit;
    path->setObjectName("remotePath");
    I18n::bind(path, "placeholderText", QT_TRANSLATE_NOOP("I18n", "远程绝对路径"));
    nav->addWidget(path, 1);
    copyPath = button("copy", {}, QT_TRANSLATE_NOOP("I18n", "复制当前目录"));
    nav->addWidget(copyPath);
    message = new QLabel;
    message->setObjectName("message");
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    layout->addWidget(message);
    files = new QTreeWidget;
    files->setColumnCount(4);
    files->setRootIsDecorated(false);
    files->setSortingEnabled(true);
    files->sortByColumn(0, Qt::AscendingOrder);
    files->setUniformRowHeights(true);
    files->setTextElideMode(Qt::ElideMiddle);
    files->setIconSize({19, 19});
    files->setContextMenuPolicy(Qt::CustomContextMenu);
    files->header()->setStretchLastSection(false);
    files->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    files->setColumnWidth(1, 66);
    files->setColumnWidth(2, 72);
    files->setColumnWidth(3, 110);
    layout->addWidget(files, 1);
    auto info = bar(layout, 38);
    counts = new QLabel;
    info->addWidget(counts);
    info->addStretch();
    hideButton = button("eye", QT_TRANSLATE_NOOP("I18n", "显示隐藏文件"));
    info->addWidget(hideButton);
    translateFiles();
    connect(up, &QPushButton::clicked, this,
            [this]()
            {
                navigate(directory.left(qMax(1, directory.lastIndexOf('/'))));
            });
    connect(refresh, &QPushButton::clicked, this,
            [this]()
            {
                navigate(directory.isEmpty() ? "." : directory);
            });
    connect(home, &QPushButton::clicked, this,
            [this]()
            {
                navigate(".");
            });
    connect(path, &QLineEdit::returnPressed, this,
            [this]()
            {
                if (!path->text().startsWith('/'))
                {
                    I18n::bind(message, "text", QT_TRANSLATE_NOOP("I18n", "请输入以 / 开头的绝对路径"));
                    message->show();
                    return;
                }
                navigate(path->text());
            });
    connect(copyPath, &QPushButton::clicked, this,
            [this]()
            {
                QApplication::clipboard()->setText(directory);
            });
    connect(hideButton, &QPushButton::clicked, this,
            [this]()
            {
                showDots = !showDots;
                QSettings().setValue("showDots", showDots);
                showEntries();
            });
    connect(files, &QTreeWidget::itemSelectionChanged, this,
            [this]()
            {
                auto selected = files->selectedItems();
                downloadButton->setEnabled(!selected.isEmpty());
                updateCounts();
            });
    connect(files, &QTreeWidget::itemActivated, this,
            [this](QTreeWidgetItem *item)
            {
                if (item->data(1, Qt::UserRole).toString() == "目录")
                {
                    navigate(remoteChild(directory, item->text(0)));
                }
                else
                {
                    selectedDownload();
                }
            });
    connect(downloadButton, &QPushButton::clicked, this, &SessionPage::selectedDownload);
    connect(files, &QTreeWidget::customContextMenuRequested, this,
            [this](QPoint pos)
            {
                auto item = files->itemAt(pos);
                if (!item)
                {
                    return;
                }
                files->setCurrentItem(item);
                QString full = remoteChild(directory, item->text(0));
                QMenu menu;
                if (item->data(1, Qt::UserRole).toString() == "目录")
                {
                    menu.addAction(icon("menu-open"), I18n::tr("打开目录"), this,
                                   [this, full]()
                                   {
                                       navigate(full);
                                   });
                }
                menu.addAction(icon("menu-download"), I18n::tr("下载"), this, &SessionPage::selectedDownload);
                menu.addAction(icon("menu-copy"), I18n::tr("复制完整路径"), this,
                               [full]()
                               {
                                   QApplication::clipboard()->setText(full);
                               });
                menu.exec(files->viewport()->mapToGlobal(pos));
            });
}
void SessionPage::navigate(const QString &folder)
{
    if (online)
    {
        I18n::bind(message, "text", QT_TRANSLATE_NOOP("I18n", "正在读取目录…"));
        message->show();
        session->browse(folder);
    }
}
void SessionPage::updateCounts()
{
    const int total = files->topLevelItemCount();
    const int selected = files->selectedItems().size();
    counts->setText(selected ? I18n::tr("%1 个项目   已选择 %2 项").arg(total).arg(selected)
                             : I18n::tr("%1 个项目").arg(total));
}

void SessionPage::translateFiles()
{
    files->setHeaderLabels({I18n::tr("名称"), I18n::tr("类型"), I18n::tr("大小"), I18n::tr("修改时间")});
    const bool sorting = files->isSortingEnabled();
    files->setSortingEnabled(false);
    for (int i = 0; i < files->topLevelItemCount(); ++i)
    {
        auto item = files->topLevelItem(i);
        item->setText(1, I18n::text(item->data(1, Qt::UserRole).toString()));
    }
    files->setSortingEnabled(sorting);
    updateCounts();
}

void SessionPage::showEntries()
{
    files->setSortingEnabled(false);
    files->clear();
    for (const auto &entry : entries)
    {
        if (!showDots && entry.name.startsWith('.'))
        {
            continue;
        }
        auto item = new EntryItem(files);
        item->setText(0, entry.name);
        item->setIcon(0, icon(entryIcon(entry.name, entry.kind)));
        item->setData(1, Qt::UserRole, entry.kind);
        item->setText(1, I18n::text(entry.kind));
        item->setText(2, entry.kind == "文件" ? bytes(entry.size) : "—");
        item->setData(2, Qt::UserRole, entry.size);
        item->setText(3, entry.modified.toString("MM-dd HH:mm"));
        item->setData(3, Qt::UserRole, entry.modified);
        item->setToolTip(3, entry.modified.toString("yyyy-MM-dd HH:mm:ss"));
        item->setToolTip(0, entry.name.toHtmlEscaped());
    }
    files->setSortingEnabled(true);
    I18n::bind(message, "text", QT_TRANSLATE_NOOP("I18n", "此目录为空"));
    message->setVisible(files->topLevelItemCount() == 0);
    updateCounts();
    hideButton->setIcon(icon(showDots ? "eye" : "eye-off"));
    I18n::bind(hideButton, "text",
               showDots ? QT_TRANSLATE_NOOP("I18n", "已显示隐藏文件") : QT_TRANSLATE_NOOP("I18n", "显示隐藏文件"));
    downloadButton->setEnabled(false);
}
void SessionPage::selectedDownload()
{
    auto item = files->currentItem();
    if (!item || !online)
    {
        return;
    }
    if (!Paths::safeName(item->text(0)) ||
        (item->data(1, Qt::UserRole).toString() != "文件" && item->data(1, Qt::UserRole).toString() != "目录"))
    {
        I18n::bind(message, "text", QT_TRANSLATE_NOOP("I18n", "已跳过符号链接、特殊文件或 Windows 不支持的名称"));
        message->show();
        return;
    }
    download(remoteChild(directory, item->text(0)), item->data(1, Qt::UserRole).toString() == "目录");
}
void SessionPage::download(QString source, bool isDir)
{
    if (!online)
    {
        return;
    }
    QString folder = Dialog::selectDirectory(
        this, QSettings()
                  .value("downloadFolder", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation))
                  .toString());
    if (folder.isEmpty() || !online)
    {
        return;
    }
    QSettings().setValue("downloadFolder", folder);
    auto target = QDir(folder).filePath(source.section('/', -1));
    if (QFileInfo::exists(target) || QFileInfo(target).isSymLink() ||
        owner.reserved.contains(target.toCaseFolded()))
    {
        if (!Dialog::confirm(this, "dialog-conflict", I18n::tr("重名提示"),
                             I18n::tr("目标已存在或正在下载，是否自动改名？"), I18n::tr("自动改名")) ||
            !online)
        {
            return;
        }
        target = Paths::uniqueName(target, isDir, owner.reserved);
    }
    auto job = std::make_shared<Download>();
    job->source = source;
    job->target = target;
    job->directory = isDir;
    active.append(job);
    owner.reserved.insert(target.toCaseFolded());
    int row = 0;
    jobs->insertRow(row);
    auto name = QFileInfo(target).fileName();
    auto item = new QTableWidgetItem(icon(entryIcon(name, isDir ? "目录" : "文件")), name);
    item->setToolTip(target.toHtmlEscaped());
    jobs->setItem(row, 0, item);
    taskRows.insert(job, item);
    auto barWidget = new QProgressBar;
    barWidget->setFixedHeight(16);
    barWidget->setAlignment(Qt::AlignCenter);
    barWidget->setRange(0, 0);
    jobs->setCellWidget(row, 1, barWidget);
    jobs->setItem(row, 2, new QTableWidgetItem);
    jobs->setItem(row, 3, new QTableWidgetItem);
    setJobState(row, QT_TRANSLATE_NOOP("I18n", "排队中"));
    auto panel = new QWidget;
    auto actions = new QHBoxLayout(panel);
    actions->setContentsMargins(0, 0, 0, 0);
    auto pause = button("pause", {}, QT_TRANSLATE_NOOP("I18n", "暂停下载"));
    auto cancel = button("cancel", {}, QT_TRANSLATE_NOOP("I18n", "取消下载"));
    actions->addWidget(pause);
    actions->addWidget(cancel);
    jobs->setCellWidget(row, 4, panel);
    connect(pause, &QPushButton::clicked, this,
            [this, job, pause]()
            {
                job->paused = !job->paused;
                pause->setIcon(icon(job->paused ? "resume" : "pause"));
                I18n::bind(pause, "toolTip",
                           job->paused ? QT_TRANSLATE_NOOP("I18n", "继续下载")
                                       : QT_TRANSLATE_NOOP("I18n", "暂停下载"));
                setJobState(jobs->row(taskRows[job]), job->paused ? QT_TRANSLATE_NOOP("I18n", "已暂停")
                                                                  : QT_TRANSLATE_NOOP("I18n", "等待传输"));
            });
    connect(cancel, &QPushButton::clicked, this,
            [this, job, panel]()
            {
                panel->setEnabled(false);
                setJobState(jobs->row(taskRows[job]), QT_TRANSLATE_NOOP("I18n", "取消中"));
                if (session)
                {
                    session->cancel(job);
                }
            });
    jobCount->setText(QString::number(taskRows.size()));
    owner.updatePage(this);
    jobs->show();
    jobs->setFixedHeight(qMin(3, jobs->rowCount()) * 47 + 2);
    session->enqueue(job);
}
