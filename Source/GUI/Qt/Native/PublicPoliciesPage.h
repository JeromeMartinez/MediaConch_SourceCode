/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Policies published on MediaConchOnline
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef PUBLICPOLICIESPAGE_H
#define PUBLICPOLICIESPAGE_H

#include <QHash>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace MediaConch {

class MainWindow;
class OnlineClient;

class PublicPoliciesPage : public QWidget
{
    Q_OBJECT

public:
    PublicPoliciesPage(MainWindow* mainwindow, OnlineClient* online);

    void            load();             // Load the list if this is not already done

Q_SIGNALS:
    void            policy_imported(int id);

private Q_SLOTS:
    void            reload();
    void            selection_changed();
    void            import_policy();
    void            save_policy();
    void            unpublish_policy();
    void            filter_list();
    void            update_login();

private:
    QTreeWidgetItem* current() const;
    QString         current_key() const;
    void            show_content(const QString& xml);

    MainWindow*     mainwindow;
    OnlineClient*   online;
    bool            is_loaded;
    bool            is_loading;
    QHash<QString, QString> contents;   // XML by policy

    QTreeWidget*    list;
    QTreeWidget*    content;
    QLineEdit*      filter_field;
    QLabel*         status;
    QLabel*         title;
    QLabel*         details;
    QPushButton*    login_button;
    QPushButton*    import_button;
    QPushButton*    save_button;
    QPushButton*    unpublish_button;
};

}

#endif // PUBLICPOLICIESPAGE_H
