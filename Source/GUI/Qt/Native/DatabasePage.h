/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Files already analyzed
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef DATABASEPAGE_H
#define DATABASEPAGE_H

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QSortFilterProxyModel;
class QStandardItemModel;
class QTableView;

namespace MediaConch {

class MainWindow;

class DatabasePage : public QWidget
{
    Q_OBJECT

public:
    explicit DatabasePage(MainWindow* mainwindow);

public Q_SLOTS:
    void            reload();

Q_SIGNALS:
    void            files_added(); // To the checker

private Q_SLOTS:
    void            add_to_checker();
    void            remove_files();
    void            remove_all();
    void            update_actions();

private:
    QList<long>     selected_files() const;

    MainWindow*     mainwindow;
    QStandardItemModel* model;
    QSortFilterProxyModel* proxy;
    QTableView*     table;
    QLineEdit*      filter_field;
    QLabel*         summary;
    QPushButton*    add_button;
    QPushButton*    remove_button;
    QPushButton*    remove_all_button;
};

}

#endif // DATABASEPAGE_H
