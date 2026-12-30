/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Checker: options, list of files with their results, reports of a file
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef CHECKERPAGE_H
#define CHECKERPAGE_H

#include <QHash>
#include <QList>
#include <QPair>
#include <QStringList>
#include <QWidget>
#include <set>
#include <vector>

class QAction;
class QCheckBox;
class QComboBox;
class QItemSelection;
class QLabel;
class QLineEdit;
class QPushButton;
class QSortFilterProxyModel;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTableView;
class QTimer;

namespace MediaConch {

class FileRegistered;
class FilesModel;
class MainWindow;
class ReportView;
struct FileRow;

class CheckerPage : public QWidget
{
    Q_OBJECT

public:
    explicit CheckerPage(MainWindow* mainwindow);
    ~CheckerPage();

    void            add_paths(const QStringList& paths); // Files or folders
    void            refresh_lists();                     // Policies or displays may have changed
    void            policy_changed(int id);              // Content of a policy is modified

public Q_SLOTS:
    void            choose_files();
    void            choose_folder();
    void            choose_url();
    void            close_all();
    void            refresh();

Q_SIGNALS:
    void            policy_created(int id);

private Q_SLOTS:
    void            process_pending();
    void            apply_policy();
    void            analyze_again();
    void            close_selection();
    void            create_policy();
    void            selection_changed();
    void            update_report();
    void            save_current_report();
    void            open_in_browser();

private:
    enum Tab
    {
        TAB_IMPLEMENTATION,
        TAB_POLICY,
        TAB_MEDIAINFO,
        TAB_MEDIATRACE,
        TAB_MAX,
    };

    struct PendingFile
    {
        QString     name;
        QString     path;
        QString     policy;
        QString     display;
        QString     verbosity;
        bool        fixer;
        QStringList options;
    };

    QWidget*        create_options();
    QWidget*        create_list();
    QWidget*        create_details();
    PendingFile     new_pending_file() const;
    void            start_adding();
    void            check_policy(const std::vector<long>& files, int policy);
    void            set_report_options(const FileRow* file);
    void            fill_row(const FileRegistered* file, FileRow& row);
    std::vector<FileRow> selected_files() const;
    const FileRow*  current_file() const;
    void            update_summary();
    void            update_actions();
    QString         report_content(int tab, long id, bool for_saving);

    MainWindow*     mainwindow;

    // Options
    QComboBox*      policy_combo;
    QComboBox*      display_combo;
    QComboBox*      verbosity_combo;
    QComboBox*      parsespeed_combo;
    QCheckBox*      fixer_check;
    QCheckBox*      hidden_check;

    // List
    QSplitter*      splitter;
    QStackedWidget* list_stack;
    QTableView*     table;
    FilesModel*     model;
    QSortFilterProxyModel* proxy;
    QLineEdit*      filter_field;
    QLabel*         summary;
    QAction*        apply_policy_action;
    QAction*        analyze_action;
    QAction*        create_policy_action;
    QAction*        close_action;
    QAction*        close_all_action;

    // Reports
    QTabWidget*     tabs;
    QWidget*        options_bar;
    QLabel*         details_title;
    QComboBox*      report_policy_combo;
    QComboBox*      report_display_combo;
    QComboBox*      report_verbosity_combo;
    QComboBox*      output_combo;
    QCheckBox*      problems_check;
    QLabel*         report_labels[4]; // Policy, display, verbosity, output
    QPushButton*    browser_button;
    QPushButton*    save_button;
    ReportView*     views[TAB_MAX];
    QString         loaded[TAB_MAX];   // What is shown in the view, for avoiding to load it again
    long            details_id;        // File having its reports shown, -1 if none
    int             xml_display;
    int             html_display;

    // Update
    QTimer*         refresh_timer;
    QTimer*         pending_timer;
    QList<PendingFile> pending;                          // Files to add
    QList<QPair<long, int> > pending_policies;           // File ID and policy ID to check again
    int             pending_total;
    QStringList     pending_errors;
    QHash<int, QString> policy_names;
    std::set<long>  attached;              // Files having their attachments already handled
};

}

#endif // CHECKERPAGE_H
