/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Content of the main window when the GUI is built without web engine
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef NATIVEUI_H
#define NATIVEUI_H

#include <QList>
#include <QStringList>
#include <QWidget>

class QAction;
class QLabel;
class QStackedWidget;
class QToolBar;

namespace MediaConch {

class CheckerPage;
class DatabasePage;
class DisplayPage;
class MainWindow;
class OnlineClient;
class PoliciesPage;
class PublicPoliciesPage;
class SettingsPage;

class NativeUi : public QWidget
{
    Q_OBJECT

public:
    // "views" are the actions for changing the current page
    NativeUi(MainWindow* mainwindow, const QList<QAction*>& views);

    void            show_view(int view);            // MainWindow::Run_View
    void            add_files(const QStringList& files); // To the current page
    void            open_files();
    void            close_all_files();
    bool            can_close();

public Q_SLOTS:
    void            policy_created(int id);         // By another page or from a file

protected:
    void            dragEnterEvent(QDragEnterEvent* event) override;
    void            dropEvent(QDropEvent* event) override;

private:
    QWidget*        create_header(QToolBar* bar);

    MainWindow*     mainwindow;
    QList<QAction*> views;
    int             current_view;
    QStackedWidget* pages;
    QLabel*         page_title;                     // NULL without the MediaConch theme
    OnlineClient*   online;
    CheckerPage*    checker;
    PoliciesPage*   policies;
    PublicPoliciesPage* public_policies;
    DisplayPage*    displays;
    DatabasePage*   database;
    SettingsPage*   settings;
};

}

#endif // NATIVEUI_H
