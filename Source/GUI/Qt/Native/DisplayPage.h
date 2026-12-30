/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Displays (transformations of the reports)
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef DISPLAYPAGE_H
#define DISPLAYPAGE_H

#include <QStringList>
#include <QWidget>

class QPushButton;
class QTreeWidget;

namespace MediaConch {

class MainWindow;

class DisplayPage : public QWidget
{
    Q_OBJECT

public:
    explicit DisplayPage(MainWindow* mainwindow);

    void            import_files(const QStringList& files);
    void            reload();

Q_SIGNALS:
    void            displays_changed();

private Q_SLOTS:
    void            choose_import();
    void            export_display();
    void            remove_display();
    void            update_actions();

private:
    int             current() const; // Index in the list of displays, -1 if none

    MainWindow*     mainwindow;
    QTreeWidget*    list;
    QPushButton*    export_button;
    QPushButton*    remove_button;
};

}

#endif // DISPLAYPAGE_H
