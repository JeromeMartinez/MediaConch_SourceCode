/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "DatabasePage.h"
#include "NativeCommon.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace MediaConch {

//---------------------------------------------------------------------------
DatabasePage::DatabasePage(MainWindow* m) : QWidget(m), mainwindow(m)
{
    QLabel* help = new QLabel(tr("Results of the analysis of files are stored in a database, for not analyzing them again."));
    help->setWordWrap(true);

    model = new QStandardItemModel(this);
    proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel(model);
    proxy->setFilterKeyColumn(-1);
    proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    table = new QTableView;
    table->setModel(proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideMiddle);
    table->setTabKeyNavigation(false);
    table->setSortingEnabled(true);
    table->sortByColumn(0, Qt::AscendingOrder);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 10);
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setStretchLastSection(true);
    connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &DatabasePage::update_actions);
    connect(table, &QTableView::doubleClicked, this, &DatabasePage::add_to_checker);

    add_button = new QPushButton(tr("&Add to checker"));
    set_primary(add_button, GLYPH_PLUS);
    connect(add_button, &QPushButton::clicked, this, &DatabasePage::add_to_checker);
    remove_button = new QPushButton(tr("&Delete results"));
    remove_button->setIcon(theme_icon(GLYPH_TRASH));
    connect(remove_button, &QPushButton::clicked, this, &DatabasePage::remove_files);
    remove_all_button = new QPushButton(tr("Delete a&ll results..."));
    connect(remove_all_button, &QPushButton::clicked, this, &DatabasePage::remove_all);
    QAction* remove_action = new QAction(this);
    remove_action->setShortcut(QKeySequence::Delete);
    remove_action->setShortcutContext(Qt::WidgetShortcut);
    connect(remove_action, &QAction::triggered, this, &DatabasePage::remove_files);
    table->addAction(remove_action);
    summary = new QLabel;
    filter_field = new QLineEdit;
    filter_field->setPlaceholderText(tr("Filter"));
    filter_field->setAccessibleName(tr("Filter the files"));
    filter_field->setClearButtonEnabled(true);
    filter_field->setMaximumWidth(260);
    connect(filter_field, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);
    QHBoxLayout* bar = new QHBoxLayout;
    bar->addWidget(add_button);
    bar->addWidget(remove_button);
    bar->addWidget(remove_all_button);
    bar->addSpacing(12);
    bar->addWidget(summary, 1);
    bar->addWidget(filter_field, 1);

    QWidget* card = new QWidget;
    QVBoxLayout* layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(help);
    layout->addLayout(bar);
    layout->addWidget(table, 1);
    set_card(card);
    QVBoxLayout* page_layout = new QVBoxLayout(this);
    page_layout->addWidget(card);
    update_actions();
}

//---------------------------------------------------------------------------
void DatabasePage::reload()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<long> files;
    QString err;
    mainwindow->checker_list(files, err);
    if (!err.isEmpty())
        mainwindow->set_msg_to_status_bar(err);

    model->clear();
    model->setHorizontalHeaderLabels(QStringList() << tr("File") << tr("Folder"));
    for (size_t i = 0; i < files.size(); ++i)
    {
        // Files stay in the list when their results are deleted
        MediaConchLib::Checker_FileInfo file;
        std::string error;
        if (mainwindow->checker_file_information(files[i], file, error) < 0 || !file.analyzed)
            continue;
        const QString name = to_qstring(file.filename);
        const QFileInfo info(name);
        QStandardItem* item = new QStandardItem(name.contains("://") ? name : info.fileName());
        item->setData(QVariant::fromValue((qlonglong)files[i]), Qt::UserRole);
        item->setToolTip("<qt>" + name.toHtmlEscaped() + "</qt>");
        model->appendRow(QList<QStandardItem*>() << item << new QStandardItem(name.contains("://") ? QString() : info.path()));
    }
    table->setColumnWidth(0, table->fontMetrics().averageCharWidth() * 70);
    summary->setText(tr("Files: %1").arg(model->rowCount()));
    update_actions();
    QApplication::restoreOverrideCursor();
}

//---------------------------------------------------------------------------
QList<long> DatabasePage::selected_files() const
{
    QList<long> files;
    const QModelIndexList rows = table->selectionModel()->selectedRows();
    for (int i = 0; i < rows.size(); ++i)
        files << (long)rows[i].data(Qt::UserRole).toLongLong();
    return files;
}

//---------------------------------------------------------------------------
void DatabasePage::update_actions()
{
    bool has_selection = table->selectionModel()->hasSelection();
    add_button->setEnabled(has_selection);
    remove_button->setEnabled(has_selection);
    remove_all_button->setEnabled(model->rowCount() > 0);
}

//---------------------------------------------------------------------------
void DatabasePage::add_to_checker()
{
    const QList<long> files = selected_files();
    int added = 0, known = 0;
    for (int i = 0; i < files.size(); ++i)
    {
        std::string err;
        int ret = mainwindow->add_file_to_list(files[i], err);
        if (ret < 0)
            mainwindow->set_str_msg_to_status_bar(err);
        else if (ret > 0)
            ++known;
        else
            ++added;
    }
    if (added)
        Q_EMIT files_added();
    else if (known)
        mainwindow->set_msg_to_status_bar(tr("Already in the checker"));
}

//---------------------------------------------------------------------------
void DatabasePage::remove_files()
{
    const QList<long> files = selected_files();
    if (files.isEmpty()
     || QMessageBox::question(this, tr("Delete results"),
            tr("Delete the results of the selected files (%1)? Files on the disk are not deleted.").arg(files.size()),
            QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
        return;

    for (int i = 0; i < files.size(); ++i)
    {
        QString err;
        if (mainwindow->checker_clear(files[i], err) < 0)
            mainwindow->set_msg_to_status_bar(err);
    }
    reload();
}

//---------------------------------------------------------------------------
void DatabasePage::remove_all()
{
    if (QMessageBox::warning(this, tr("Delete all results"),
            tr("Delete the results of all files? The list of the checker is also cleared. Files on the disk are not deleted."),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;

    QString err;
    if (mainwindow->checker_clear(err) < 0)
        mainwindow->set_msg_to_status_bar(err);
    reload();
}

}
