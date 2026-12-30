/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "CheckerPage.h"
#include "FilesModel.h"
#include "NativeCommon.h"
#include "ReportView.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"
#include "Common/FileRegistered.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableView>
#include <QTemporaryFile>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace MediaConch {

//***************************************************************************
// Constants
//***************************************************************************

static const int refresh_active = 500;  // ms, while there is something to wait for
static const int refresh_idle = 2000;   // ms
static const int time_budget = 80;      // ms, max duration of a slice of work in the GUI thread

namespace {

class WaitCursor
{
public:
    WaitCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~WaitCursor() { QApplication::restoreOverrideCursor(); }
};

}

//***************************************************************************
// Constructor/Destructor
//***************************************************************************

//---------------------------------------------------------------------------
CheckerPage::CheckerPage(MainWindow* m) : QWidget(m), mainwindow(m), details_id(-1), pending_total(0)
{
    xml_display = find_display(mainwindow, ":/displays/MediaConchXml.xsl");
    html_display = find_display(mainwindow, ":/displays/MediaConchHtml.xsl");

    splitter = new QSplitter(Qt::Vertical);
    splitter->addWidget(create_list());
    splitter->addWidget(create_details());
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    splitter->setChildrenCollapsible(false);
    splitter->restoreState(QSettings("MediaArea", "MediaConch").value("checker/splitter").toByteArray());

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(create_options());
    layout->addWidget(splitter, 1);

    refresh_timer = new QTimer(this);
    connect(refresh_timer, &QTimer::timeout, this, &CheckerPage::refresh);
    pending_timer = new QTimer(this);
    pending_timer->setInterval(0);
    connect(pending_timer, &QTimer::timeout, this, &CheckerPage::process_pending);

    fill_policy_combo(policy_combo, mainwindow, mainwindow->select_correct_policy());
    fill_display_combo(display_combo, mainwindow, mainwindow->select_correct_display());
    refresh_lists();
    refresh();
    selection_changed();
}

//---------------------------------------------------------------------------
CheckerPage::~CheckerPage()
{
    QSettings("MediaArea", "MediaConch").setValue("checker/splitter", splitter->saveState());
}

//***************************************************************************
// Creation of the elements
//***************************************************************************

//---------------------------------------------------------------------------
static QLabel* add_field(QHBoxLayout* layout, const QString& text, QComboBox* combo, int stretch = 0)
{
    QLabel* label = new QLabel(text);
    label->setBuddy(combo);
    layout->addWidget(label);
    layout->addWidget(combo, stretch);
    return label;
}

//---------------------------------------------------------------------------
QWidget* CheckerPage::create_options()
{
    QWidget* widget = new QWidget;

    policy_combo = new QComboBox;
    policy_combo->setMinimumContentsLength(18);
    policy_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    display_combo = new QComboBox;
    verbosity_combo = new QComboBox;
    fill_verbosity_combo(verbosity_combo, mainwindow->select_correct_verbosity());
    parsespeed_combo = new QComboBox;
    fill_parsespeed_combo(parsespeed_combo, to_qstring(mainwindow->select_correct_parsespeed()));
    parsespeed_combo->setToolTip(tr("By default, only a few frames are parsed: this is fast, and enough for most of the policies"));

    QHBoxLayout* options = new QHBoxLayout;
    add_field(options, tr("&Policy:"), policy_combo, 1);
    add_field(options, tr("&Display:"), display_combo);
    add_field(options, tr("&Verbosity:"), verbosity_combo);
    add_field(options, tr("Parse &speed:"), parsespeed_combo);

    QPushButton* files = new QPushButton(tr("Add &files..."));
    files->setIcon(theme_icon(GLYPH_FILE, QStyle::SP_FileIcon));
    files->setDefault(true);
    set_primary(files, GLYPH_FILE);
    connect(files, &QPushButton::clicked, this, &CheckerPage::choose_files);
    QPushButton* folder = new QPushButton(tr("Add f&older..."));
    folder->setIcon(theme_icon(GLYPH_FOLDER, QStyle::SP_DirIcon));
    connect(folder, &QPushButton::clicked, this, &CheckerPage::choose_folder);
    QPushButton* url = new QPushButton(tr("Add &URL..."));
    url->setIcon(theme_icon(GLYPH_GLOBE, QStyle::SP_DriveNetIcon));
    connect(url, &QPushButton::clicked, this, &CheckerPage::choose_url);
    if (!mainwindow->mil_has_curl_enabled())
    {
        url->setEnabled(false);
        url->setToolTip(tr("The MediaInfo library in use does not support online files"));
    }
    hidden_check = new QCheckBox(tr("Include &hidden files of folders"));
    fixer_check = new QCheckBox(tr("Try to fi&x files"));
    fixer_check->setToolTip(tr("Files are modified if the checker knows how to fix them. The full file is parsed."));
    connect(fixer_check, &QCheckBox::toggled, this, [this](bool checked) { parsespeed_combo->setEnabled(!checked); });

    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(files);
    buttons->addWidget(folder);
    buttons->addWidget(url);
    buttons->addSpacing(12);
    buttons->addWidget(hidden_check);
    buttons->addWidget(fixer_check);
    buttons->addStretch(1);

    QVBoxLayout* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(options);
    layout->addLayout(buttons);
    set_card(widget);
    return widget;
}

//---------------------------------------------------------------------------
QWidget* CheckerPage::create_list()
{
    QWidget* widget = new QWidget;

    model = new FilesModel(this);
    proxy = new QSortFilterProxyModel(this);
    proxy->setSourceModel(model);
    proxy->setSortRole(FilesModel::SORT_ROLE);
    proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxy->setFilterKeyColumn(-1);

    table = new QTableView;
    table->setModel(proxy);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setWordWrap(false);
    table->setTextElideMode(Qt::ElideMiddle);
    table->setTabKeyNavigation(false);
    table->setAccessibleName(tr("Files in the checker"));
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 10);
    table->horizontalHeader()->setHighlightSections(false);
    table->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    table->setSortingEnabled(true);
    table->horizontalHeader()->setStretchLastSection(true);
    int character = table->fontMetrics().averageCharWidth();
    table->setColumnWidth(FilesModel::COLUMN_NAME, character * 55);
    table->setColumnWidth(FilesModel::COLUMN_IMPLEMENTATION, character * 22);
    table->setColumnWidth(FilesModel::COLUMN_POLICY_RESULT, character * 22);
    table->setColumnWidth(FilesModel::COLUMN_POLICY, character * 30);
    connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &CheckerPage::selection_changed);
    connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &CheckerPage::selection_changed, Qt::QueuedConnection);

    // Actions, with the same text for the buttons and the context menu
    apply_policy_action = new QAction(tr("Apply policy"), this);
    apply_policy_action->setToolTip(tr("Check the selected files with the policy chosen above (all files if there is no selection)"));
    connect(apply_policy_action, &QAction::triggered, this, &CheckerPage::apply_policy);
    analyze_action = new QAction(tr("Analyze again"), this);
    analyze_action->setShortcut(QKeySequence(Qt::Key_F5));
    connect(analyze_action, &QAction::triggered, this, &CheckerPage::analyze_again);
    create_policy_action = new QAction(tr("Create policy from file"), this);
    create_policy_action->setToolTip(tr("Create a policy with the characteristics of the selected file"));
    connect(create_policy_action, &QAction::triggered, this, &CheckerPage::create_policy);
    close_action = new QAction(tr("Close"), this);
    close_action->setShortcut(QKeySequence(Qt::Key_Delete));
    close_action->setToolTip(tr("Remove the selected files from this list. Files on the disk are not deleted."));
    connect(close_action, &QAction::triggered, this, &CheckerPage::close_selection);
    close_all_action = new QAction(tr("Close all"), this);
    connect(close_all_action, &QAction::triggered, this, &CheckerPage::close_all);

    QAction* const actions[] = {apply_policy_action, analyze_action, create_policy_action, close_action, close_all_action};
    QHBoxLayout* bar = new QHBoxLayout;
    const Glyph glyphs[] = {GLYPH_OK, GLYPH_REPEAT, GLYPH_PLUS, GLYPH_REMOVE, GLYPH_REMOVE};
    table->setContextMenuPolicy(Qt::ActionsContextMenu);
    for (int i = 0; i < 5; ++i)
    {
        actions[i]->setShortcutContext(Qt::WidgetShortcut);
        table->addAction(actions[i]);
        actions[i]->setIcon(theme_icon(glyphs[i]));
        QToolButton* button = new QToolButton;
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setDefaultAction(actions[i]);
        button->setFocusPolicy(Qt::TabFocus);
        bar->addWidget(button);
    }
    bar->addSpacing(12);
    summary = new QLabel;
    bar->addWidget(summary, 1);
    filter_field = new QLineEdit;
    filter_field->setPlaceholderText(tr("Filter by name or result"));
    filter_field->setAccessibleName(filter_field->placeholderText());
    filter_field->setClearButtonEnabled(true);
    filter_field->setMaximumWidth(260);
    connect(filter_field, &QLineEdit::textChanged, proxy, &QSortFilterProxyModel::setFilterFixedString);
    bar->addWidget(filter_field, 1);

    QLabel* empty = new QLabel("<h3>" + tr("Drop files or folders here") + "</h3><p>"
                               + tr("or use the buttons above. Files are checked as soon as they are added.") + "</p>");
    empty->setObjectName("drop");
    empty->setAlignment(Qt::AlignCenter);
    empty->setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
    list_stack = new QStackedWidget;
    list_stack->addWidget(empty);
    list_stack->addWidget(table);

    QVBoxLayout* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->addLayout(bar);
    layout->addWidget(list_stack, 1);
    set_card(widget);
    return widget;
}

//---------------------------------------------------------------------------
QWidget* CheckerPage::create_details()
{
    QWidget* widget = new QWidget;

    details_title = new QLabel;
    details_title->setTextFormat(Qt::PlainText);
    QFont bold = details_title->font();
    bold.setBold(true);
    details_title->setFont(bold);
    details_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    report_policy_combo = new QComboBox;
    report_policy_combo->setMinimumContentsLength(18);
    report_policy_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    report_display_combo = new QComboBox;
    report_verbosity_combo = new QComboBox;
    fill_verbosity_combo(report_verbosity_combo, 5);
    output_combo = new QComboBox;
    output_combo->setMaxVisibleItems(20);
    output_combo->setMinimumContentsLength(18);
    output_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    problems_check = new QCheckBox(tr("Problems only"));
    browser_button = new QPushButton(tr("Open in browser"));
    browser_button->setIcon(theme_icon(GLYPH_NEW_WINDOW));
    browser_button->setToolTip(tr("Show the HTML report in your web browser"));
    save_button = new QPushButton(tr("Save report..."));
    save_button->setIcon(theme_icon(GLYPH_SAVE, QStyle::SP_DialogSaveButton));

    std::string outputs, err;
    output_combo->addItem(tr("Tree"), QString());
    if (mainwindow->get_mediainfo_output_list(outputs, err) >= 0)
    {
        const QJsonArray list = QJsonDocument::fromJson(QByteArray(outputs.c_str(), (int)outputs.size())).object().value("output").toArray();
        for (int i = 0; i < list.size(); ++i)
        {
            const QJsonObject output = list[i].toObject();
            output_combo->addItem(output.value("desc").toString(), output.value("name").toString());
        }
    }

    QHBoxLayout* bar = new QHBoxLayout;
    bar->addWidget(details_title, 1);
    report_labels[0] = add_field(bar, tr("Policy:"), report_policy_combo);
    report_labels[1] = add_field(bar, tr("Display:"), report_display_combo);
    report_labels[2] = add_field(bar, tr("Verbosity:"), report_verbosity_combo);
    report_labels[3] = add_field(bar, tr("Output:"), output_combo);
    bar->addWidget(problems_check);
    bar->addWidget(browser_button);
    bar->addWidget(save_button);

    tabs = new QTabWidget;
    tabs->setDocumentMode(true);
    const QString names[TAB_MAX] = {tr("Implementation report"), tr("Policy report"), tr("MediaInfo"), tr("MediaTrace")};
    for (int i = 0; i < TAB_MAX; ++i)
    {
        views[i] = new ReportView;
        tabs->addTab(views[i], names[i]);
    }

    connect(tabs, &QTabWidget::currentChanged, this, &CheckerPage::update_report);
    QComboBox* const combos[] = {report_policy_combo, report_display_combo, report_verbosity_combo, output_combo};
    for (int i = 0; i < 4; ++i)
    {
        combos[i]->hide(); // They are never all visible, else the minimum width of the window is too big at start
        report_labels[i]->hide();
        connect(combos[i], static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &CheckerPage::update_report);
    }
    connect(problems_check, &QCheckBox::toggled, this, &CheckerPage::update_report);
    connect(browser_button, &QPushButton::clicked, this, &CheckerPage::open_in_browser);
    connect(save_button, &QPushButton::clicked, this, &CheckerPage::save_current_report);

    QAction* find = new QAction(this);
    find->setShortcut(QKeySequence::Find);
    find->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(find, &QAction::triggered, this, [this]() { views[tabs->currentIndex()]->focus_search(); });
    addAction(find);

    QVBoxLayout* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->addLayout(bar);
    layout->addWidget(tabs, 1);
    set_card(widget);
    return widget;
}

//***************************************************************************
// Adding of files
//***************************************************************************

//---------------------------------------------------------------------------
CheckerPage::PendingFile CheckerPage::new_pending_file() const
{
    PendingFile file;
    file.policy = QString::number(policy_combo->currentData().toInt());
    file.display = QString::number(display_combo->currentData().toInt());
    file.verbosity = QString::number(verbosity_combo->currentData().toInt());
    file.fixer = fixer_check->isChecked();
    const QString parsespeed = parsespeed_combo->currentData().toString();
    if (parsespeed != "0.5") // Default value
        file.options << "file_parsespeed" << parsespeed;
    return file;
}

//---------------------------------------------------------------------------
void CheckerPage::choose_files()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Add files"),
        to_qstring(mainwindow->select_correct_load_files_path()),
        tr("All files (*)") + ";;" + tr("Video files (*.avi *.mkv *.mov *.mxf *.mp4)"));
    add_paths(files);
}

//---------------------------------------------------------------------------
void CheckerPage::choose_folder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Add a folder and its sub-folders"),
        to_qstring(mainwindow->select_correct_load_files_path()));
    if (!folder.isEmpty())
        add_paths(QStringList(folder));
}

//---------------------------------------------------------------------------
void CheckerPage::choose_url()
{
    bool ok;
    const QString url = QInputDialog::getText(this, tr("Add URL"), tr("URL of the file to check:"),
                                              QLineEdit::Normal, "https://", &ok).trimmed();
    if (!ok || url.isEmpty())
        return;

    const QUrl parsed(url);
    if (!parsed.isValid() || parsed.scheme().isEmpty() || parsed.host().isEmpty())
    {
        QMessageBox::warning(this, tr("Add URL"), tr("This URL is not valid: %1").arg(url));
        return;
    }

    PendingFile file = new_pending_file();
    file.name = url;
    file.fixer = false; // Not possible with an online file
    pending << file;
    start_adding();
}

//---------------------------------------------------------------------------
void CheckerPage::add_paths(const QStringList& paths)
{
    if (paths.isEmpty())
        return;

    if (fixer_check->isChecked()
     && QMessageBox::question(this, tr("Try to fix files"),
            tr("Files which can be fixed will be modified. Do you want to continue?")) != QMessageBox::Yes)
        return;

    WaitCursor wait;
    const PendingFile options = new_pending_file();
    QStringList files;
    for (int i = 0; i < paths.size(); ++i)
    {
        if (!QFileInfo(paths[i]).isDir())
        {
            files << QFileInfo(paths[i]).absoluteFilePath();
            continue;
        }

        QDir::Filters filters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot;
        if (hidden_check->isChecked())
            filters |= QDir::Hidden;
        QStringList content;
        QStringList folders(paths[i]);
        while (!folders.isEmpty()) // Links to folders are not followed, for avoiding infinite loops
        {
            QDirIterator it(folders.takeLast(), filters);
            while (it.hasNext())
            {
                it.next();
                if (!it.fileInfo().isDir())
                    content << it.fileInfo().absoluteFilePath();
                else if (!it.fileInfo().isSymLink())
                    folders << it.filePath();
            }
        }
        content.sort();
        files << content;
    }

    for (int i = 0; i < files.size(); ++i)
    {
        PendingFile file = options;
        file.name = QFileInfo(files[i]).fileName();
        file.path = QFileInfo(files[i]).absolutePath();
        pending << file;
    }
    mainwindow->set_last_load_files_path(to_string(QFileInfo(paths.last()).absolutePath()));

    if (files.isEmpty())
        mainwindow->set_msg_to_status_bar(tr("There is no file in this folder"));
    else
        start_adding();
}

//---------------------------------------------------------------------------
void CheckerPage::start_adding()
{
    pending_total = pending.size() + pending_policies.size();
    pending_timer->start();
}

//---------------------------------------------------------------------------
void CheckerPage::process_pending()
{
    // By slices, the GUI is still usable even with a lot of files
    QElapsedTimer timer;
    timer.start();
    while (!(pending.isEmpty() && pending_policies.isEmpty()) && timer.elapsed() < time_budget)
    {
        std::string err;
        if (!pending.isEmpty())
        {
            const PendingFile file = pending.takeFirst();
            if (mainwindow->add_file_to_list(file.name, file.path, file.policy, file.display, file.verbosity,
                                             file.fixer, false, file.options, err) < 0)
                pending_errors << file.name + ": " + to_qstring(err);
        }
        else
        {
            const QPair<long, int> check = pending_policies.takeFirst();
            if (mainwindow->update_policy_of_file_in_list(check.first, check.second, err) < 0)
                pending_errors << to_qstring(mainwindow->get_filename_from_registered_file_id(check.first)) + ": " + to_qstring(err);
        }
    }

    int remaining = pending.size() + pending_policies.size();
    if (!remaining)
    {
        pending_timer->stop();
        mainwindow->clear_msg_in_status_bar();
        refresh();
        if (!pending_errors.isEmpty())
        {
            const QStringList errors = pending_errors;
            pending_errors.clear();
            QMessageBox box(QMessageBox::Warning, tr("Checker"), tr("Files which can not be processed: %1").arg(errors.size()),
                            QMessageBox::Ok, this);
            box.setDetailedText(errors.join("\n"));
            box.exec();
        }
    }
    else
    {
        mainwindow->set_msg_to_status_bar(tr("Processing file %1 of %2").arg(pending_total - remaining).arg(pending_total));
        if (refresh_timer->interval() != refresh_active)
            refresh_timer->start(refresh_active);
    }
}

//***************************************************************************
// List of files
//***************************************************************************

//---------------------------------------------------------------------------
void CheckerPage::refresh_lists()
{
    fill_policy_combo(policy_combo, mainwindow, policy_combo->currentData());
    fill_display_combo(display_combo, mainwindow, display_combo->currentData());
    fill_policy_combo(report_policy_combo, mainwindow, report_policy_combo->currentData());
    fill_display_combo(report_display_combo, mainwindow, report_display_combo->currentData());

    policy_names.clear();
    for (int i = 0; i < policy_combo->count(); ++i)
        if (policy_combo->itemData(i).isValid())
            policy_names.insert(policy_combo->itemData(i).toInt(), policy_combo->itemText(i));
    refresh();
}

//---------------------------------------------------------------------------
void CheckerPage::policy_changed(int id)
{
    std::vector<long> files;
    const std::vector<FileRow>& rows = model->files();
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].policy == id)
            files.push_back(rows[i].id);
    check_policy(files, id);
}

//---------------------------------------------------------------------------
void CheckerPage::check_policy(const std::vector<long>& files, int policy)
{
    loaded[TAB_POLICY].clear();
    if (files.empty())
        return;
    for (size_t i = 0; i < files.size(); ++i)
        pending_policies << qMakePair(files[i], policy);
    start_adding();
}

//---------------------------------------------------------------------------
static bool is_attachment(const std::string& name)
{
    size_t pos = name.find_first_not_of("0123456789", 10);
    return name.compare(0, 10, "attachment") == 0 && pos != std::string::npos && name[pos] == ':';
}

//---------------------------------------------------------------------------
void CheckerPage::fill_row(const FileRegistered* file, FileRow& row)
{
    row.id = file->file_id;
    row.index = file->index;
    row.name = to_qstring(file->filename);
    row.location = to_qstring(file->filepath);
    row.policy = file->policy;
    row.display = file->display < 0 ? 0 : file->display;
    row.verbosity = file->verbosity;
    row.percent = file->analyze_percent;
    row.is_attachment = is_attachment(file->filename);
    if (row.is_attachment)
    {
        // Provided by the library as "attachment1:/folder/file.mkv:name", the policy is for the container only
        const QFileInfo info(row.name.section(':', 1));
        row.name = info.fileName();
        row.location = info.path();
        row.policy = -1;
    }
    if (row.policy >= 0)
        row.policy_name = policy_names.value(row.policy, tr("(deleted policy)"));

    if (!file->analyzed)
    {
        row.implementation = STATE_PENDING;
        row.policy_result = row.policy >= 0 ? STATE_PENDING : STATE_NONE;
        return;
    }

    // The library says "valid" if there is nothing for checking this format, this is misleading
    row.implementation = !file->implementation_valid ? STATE_FAIL : !file->implementation_has_checks ? STATE_NOT_CHECKED
                       : file->implementation_has_warning ? STATE_WARNING
                       : file->implementation_has_info ? STATE_INFO : STATE_PASS;
    if (row.policy >= 0)
        row.policy_result = !file->policy_valid ? STATE_FAIL : file->policy_has_warning ? STATE_WARNING
                          : file->policy_has_info ? STATE_INFO : STATE_PASS;
}

//---------------------------------------------------------------------------
void CheckerPage::refresh()
{
    std::map<std::string, FileRegistered*> files;
    std::vector<std::string> unfinished;
    mainwindow->get_unfinished_files(unfinished);
    mainwindow->get_registered_files(files);
    const std::set<std::string> waiting(unfinished.begin(), unfinished.end());

    bool is_active = !pending.isEmpty() || !pending_policies.isEmpty();

    std::vector<FileRow> rows;
    for (std::map<std::string, FileRegistered*>::iterator it = files.begin(); it != files.end(); ++it)
    {
        FileRegistered* file = it->second;
        FileRow row;
        row.key = to_qstring(it->first);

        // Results in the structure are outdated until the worker has handled the file
        if (waiting.find(it->first) != waiting.end())
            file->analyzed = false;
        fill_row(file, row);

        if (row.implementation == STATE_PENDING)
            is_active = true;

        // Attachments are checked with the same options as their container
        if (file->analyzed && !file->generated_id.empty() && attached.insert(row.id).second)
        {
            QStringList options;
            for (size_t i = 0; i < file->options.size(); ++i)
                options << to_qstring(file->options[i]);
            for (size_t i = 0; i < file->generated_id.size(); ++i)
            {
                std::string name, err;
                if (mainwindow->checker_file_from_id(file->generated_id[i], name, err) < 0
                 || mainwindow->add_attachment_to_list(to_qstring(name), file->policy, file->display, file->verbosity, options, err) < 0)
                    mainwindow->set_str_msg_to_status_bar(err);
                is_active = true;
            }
        }

        rows.push_back(row);
        delete file;
    }
    std::sort(rows.begin(), rows.end(), [](const FileRow& a, const FileRow& b) { return a.index < b.index; });

    bool was_empty = model->files().empty();
    model->update(rows);
    list_stack->setCurrentIndex(rows.empty() ? 0 : 1);
    if (was_empty && !rows.empty())
        table->selectRow(0);

    update_summary();
    update_actions();
    update_report();
    refresh_timer->start(is_active ? refresh_active : refresh_idle);
}

//---------------------------------------------------------------------------
void CheckerPage::update_summary()
{
    int counts[STATE_NOT_CHECKED + 1] = {0};
    int pending_count = 0, fail = 0, warning = 0;
    const std::vector<FileRow>& rows = model->files();
    for (size_t i = 0; i < rows.size(); ++i)
    {
        // The worst result
        if (rows[i].implementation == STATE_PENDING || rows[i].policy_result == STATE_PENDING)
            ++pending_count;
        else if (rows[i].implementation == STATE_FAIL || rows[i].policy_result == STATE_FAIL)
            ++fail;
        else if (rows[i].implementation == STATE_WARNING || rows[i].policy_result == STATE_WARNING)
            ++warning;
        else if (rows[i].implementation == STATE_NOT_CHECKED && rows[i].policy_result == STATE_NONE)
            ++counts[STATE_NOT_CHECKED];
        else
            ++counts[STATE_PASS];
    }

    QStringList parts;
    if (!rows.empty())
        parts << tr("Files: %1").arg(rows.size());
    if (fail)
        parts << tr("%1 not valid").arg(fail);
    if (warning)
        parts << tr("%1 with warnings").arg(warning);
    if (counts[STATE_PASS])
        parts << tr("%1 valid").arg(counts[STATE_PASS]);
    if (counts[STATE_NOT_CHECKED])
        parts << tr("%1 not checked").arg(counts[STATE_NOT_CHECKED]);
    if (pending_count)
        parts << tr("%1 in progress").arg(pending_count);
    summary->setText(parts.join(QString::fromUtf8(" \xC2\xB7 ")));
}

//---------------------------------------------------------------------------
std::vector<FileRow> CheckerPage::selected_files() const
{
    std::vector<FileRow> files;
    const QModelIndexList selection = table->selectionModel()->selectedRows();
    for (int i = 0; i < selection.size(); ++i)
        if (const FileRow* file = model->file(proxy->mapToSource(selection[i]).row()))
            files.push_back(*file);
    return files;
}

//---------------------------------------------------------------------------
const FileRow* CheckerPage::current_file() const
{
    QModelIndex index = table->currentIndex();
    if (!index.isValid() || !table->selectionModel()->isRowSelected(index.row(), QModelIndex()))
    {
        const QModelIndexList selection = table->selectionModel()->selectedRows();
        if (selection.isEmpty())
            return NULL;
        index = selection.first();
    }
    return model->file(proxy->mapToSource(index).row());
}

//---------------------------------------------------------------------------
void CheckerPage::update_actions()
{
    bool has_files = !model->files().empty();
    int selected = table->selectionModel()->selectedRows().size();
    const FileRow* file = current_file();
    apply_policy_action->setEnabled(has_files);
    analyze_action->setEnabled(selected > 0);
    create_policy_action->setEnabled(selected == 1 && file && file->implementation != STATE_PENDING);
    close_action->setEnabled(selected > 0);
    close_all_action->setEnabled(has_files);
}

//---------------------------------------------------------------------------
void CheckerPage::selection_changed()
{
    update_actions();
    update_report();
}

//---------------------------------------------------------------------------
void CheckerPage::apply_policy()
{
    const std::vector<FileRow> selection = selected_files();
    const std::vector<FileRow>& files = selection.empty() ? model->files() : selection;
    std::vector<long> ids;
    int skipped = 0;
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (files[i].implementation == STATE_PENDING)
            ++skipped;
        else if (!files[i].is_attachment)
            ids.push_back(files[i].id);
    }
    check_policy(ids, policy_combo->currentData().toInt());
    details_id = -1; // The policy of the report is the one of the file
    if (ids.empty() && !skipped)
        mainwindow->set_msg_to_status_bar(tr("Policies are not applied to attachments"));
    else if (skipped)
        mainwindow->set_msg_to_status_bar(tr("Files skipped because their analysis is not finished: %1").arg(skipped));
}

//---------------------------------------------------------------------------
void CheckerPage::analyze_again()
{
    const std::vector<FileRow> files = selected_files();
    for (size_t i = 0; i < files.size(); ++i)
    {
        std::string err;
        attached.erase(files[i].id);
        if (mainwindow->analyze_force_file_to_list(files[i].id, err) < 0)
            mainwindow->set_str_msg_to_status_bar(err);
    }
    for (int i = 0; i < TAB_MAX; ++i)
        loaded[i].clear();
    refresh();
}

//---------------------------------------------------------------------------
void CheckerPage::close_selection()
{
    const std::vector<FileRow> files = selected_files();
    for (size_t i = 0; i < files.size(); ++i)
    {
        mainwindow->remove_file_to_list(files[i].id);
        attached.erase(files[i].id);
    }
    refresh();
}

//---------------------------------------------------------------------------
void CheckerPage::close_all()
{
    pending.clear();
    pending_policies.clear();
    mainwindow->remove_all_files_to_list();
    attached.clear();
    refresh();
}

//---------------------------------------------------------------------------
void CheckerPage::create_policy()
{
    const FileRow* file = current_file();
    if (!file)
        return;

    QString err;
    int id = (int)mainwindow->xslt_policy_create_from_file(file->id, err); // Shows its result
    if (id < 0)
        return;
    if (mainwindow->policy_save(id, err) < 0)
        mainwindow->set_msg_to_status_bar(err);
    Q_EMIT policy_created(id);
}

//***************************************************************************
// Reports
//***************************************************************************

//---------------------------------------------------------------------------
void CheckerPage::set_report_options(const FileRow* file)
{
    // Options used when the file was added, changing them in the report has no impact on the file
    select_data(report_policy_combo, file->policy);
    select_data(report_display_combo, file->display);
    select_data(report_verbosity_combo, file->verbosity < 0 ? 5 : file->verbosity);
}

//---------------------------------------------------------------------------
QString CheckerPage::report_content(int tab, long id, bool for_saving)
{
    std::string err;
    QString report;
    int policy = report_policy_combo->currentData().toInt();
    int display = report_display_combo->currentData().toInt();
    int verbosity = report_verbosity_combo->currentData().toInt();

    // The default HTML display is replaced by an interactive tree
    if (!for_saving && xml_display >= 0 && report_display_combo->currentData().toInt() == html_display)
        display = xml_display;

    switch (tab)
    {
        case TAB_IMPLEMENTATION:
            mainwindow->get_implementation_report(id, report, err, &display, &verbosity);
            break;
        case TAB_POLICY:
            mainwindow->validate_policy(id, report, err, policy, &display);
            break;
        case TAB_MEDIAINFO:
            report = mainwindow->get_mediainfo_report(id, "", "", to_string(output_combo->currentData().toString()), err);
            break;
        case TAB_MEDIATRACE:
            report = mainwindow->get_mediatrace_xml(id, "", "", err);
            break;
        default:
            break;
    }
    if (!err.empty())
        mainwindow->set_str_msg_to_status_bar(err);
    return report;
}

//---------------------------------------------------------------------------
void CheckerPage::update_report()
{
    int tab = tabs->currentIndex();
    ReportView* view = views[tab];
    const FileRow* file = current_file();
    bool is_ready = file && file->implementation != STATE_PENDING;
    if (file && file->id != details_id)
    {
        details_id = file->id;
        set_report_options(file);
        details_title->setText(file->name);
        details_title->setToolTip("<qt>" + QDir::toNativeSeparators(file->key).toHtmlEscaped() + "</qt>");
    }
    if (!file)
    {
        details_id = -1;
        details_title->clear();
    }

    // Options useful for this report
    bool has_policy = report_policy_combo->currentData().toInt() >= 0;
    bool is_html = report_display_combo->currentData().toInt() == html_display;
    bool has_display = tab == TAB_IMPLEMENTATION || tab == TAB_POLICY;
    QWidget* const fields[] = {report_policy_combo, report_display_combo, report_verbosity_combo, output_combo};
    const bool visible[] = {tab == TAB_POLICY, has_display, tab == TAB_IMPLEMENTATION, tab == TAB_MEDIAINFO};
    for (int i = 0; i < 4; ++i)
    {
        fields[i]->setVisible(visible[i]);
        fields[i]->setEnabled(is_ready);
        report_labels[i]->setVisible(visible[i]);
    }
    problems_check->setVisible(has_display && is_html);
    browser_button->setVisible(has_display);
    problems_check->setEnabled(is_ready);
    save_button->setEnabled(is_ready && (tab != TAB_POLICY || has_policy));
    browser_button->setEnabled(save_button->isEnabled());

    if (!is_ready)
    {
        loaded[tab].clear();
        view->show_message(!file ? tr("Select a file for seeing its reports") : tr("Analysis in progress..."));
        return;
    }

    // Is it already shown?
    QStringList state;
    state << QString::number(file->id) << QString::number(file->implementation);
    if (has_display)
        state << report_display_combo->currentText() << QString::number(problems_check->isChecked());
    if (tab == TAB_IMPLEMENTATION)
        state << QString::number(report_verbosity_combo->currentData().toInt());
    if (tab == TAB_POLICY)
        state << QString::number(report_policy_combo->currentData().toInt()) << QString::number(file->policy_result);
    if (tab == TAB_MEDIAINFO)
        state << output_combo->currentData().toString();
    const QString key = state.join("|");
    if (loaded[tab] == key)
        return;
    loaded[tab] = key;

    if (tab == TAB_POLICY && !has_policy)
    {
        view->show_message(tr("There is no policy for this file. Choose one above for seeing its report."));
        return;
    }

    WaitCursor wait;
    const QString report = report_content(tab, file->id, false);
    if (report.isEmpty())
    {
        view->show_message(tr("There is no report"));
        return;
    }

    bool shown = false;
    if (has_display && is_html)
    {
        const QString reason = tab == TAB_IMPLEMENTATION ? reason_not_checked(report) : QString();
        if (!reason.isEmpty())
        {
            view->show_message(reason);
            return;
        }
        shown = view->show_checks(report, problems_check->isChecked());
    }
    else if (tab == TAB_MEDIAINFO && output_combo->currentIndex() <= 0)
        shown = view->show_mediainfo(report);
    else if (tab == TAB_MEDIATRACE)
        shown = view->show_mediatrace(report);
    if (!shown)
        view->show_text(has_display && is_html ? report_content(tab, file->id, true) : report);
}

//---------------------------------------------------------------------------
void CheckerPage::save_current_report()
{
    int tab = tabs->currentIndex();
    if (details_id < 0)
        return;

    QString name;
    switch (tab)
    {
        case TAB_IMPLEMENTATION: name = "ImplementationReport"; break;
        case TAB_POLICY:         name = "MediaConchReport"; break;
        case TAB_MEDIATRACE:     name = "MediaTrace"; break;
        default:
        {
            name = "MediaInfo";
            const QString output = output_combo->currentData().toString();
            if (!output.isEmpty() && output != "XML" && output != "MIXML" && output != "Text" && output != "HTML")
                name += "." + output;
        }
    }

    long id = details_id;
    QString report;
    {
        WaitCursor wait;
        report = report_content(tab, id, true);
    }
    save_report(mainwindow, report, id, name);
}

//---------------------------------------------------------------------------
void CheckerPage::open_in_browser()
{
    if (details_id < 0)
        return;

    QString report;
    {
        WaitCursor wait;
        report = report_content(tabs->currentIndex(), details_id, true);
    }

    // Deleted when the application is closed
    const QString extension = report_is_html(report) ? "html" : report_is_xml(report) ? "xml" : "txt";
    QTemporaryFile* file = new QTemporaryFile(QDir::temp().filePath("MediaConch_XXXXXX." + extension), this);
    if (!file->open() || file->write(report.toUtf8()) < 0)
    {
        QMessageBox::critical(this, tr("Open in browser"), file->errorString());
        delete file;
        return;
    }
    file->close();
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(file->fileName())))
        QMessageBox::warning(this, tr("Open in browser"), tr("There is no application for opening the report"));
}

}
