/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Settings. Changes are saved immediately
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef SETTINGSPAGE_H
#define SETTINGSPAGE_H

#include <QWidget>

class QComboBox;
class QLabel;
class QPushButton;

namespace MediaConch {

class MainWindow;
class OnlineClient;

class SettingsPage : public QWidget
{
    Q_OBJECT

public:
    SettingsPage(MainWindow* mainwindow, OnlineClient* online);

    void            reload();

private Q_SLOTS:
    void            update_login();

private:
    enum { PATHS = 6 };

    void            fill_path(int path);
    void            choose_path(int path, int index);
    void            saved();

    MainWindow*     mainwindow;
    OnlineClient*   online;
    QComboBox*      policy_combo;
    QComboBox*      display_combo;
    QComboBox*      verbosity_combo;
    QComboBox*      parsespeed_combo;
    QComboBox*      captions_combo;
    QComboBox*      path_combos[PATHS];
    QComboBox*      theme_combo;
    QLabel*         login_label;
    QPushButton*    login_button;
};

}

#endif // SETTINGSPAGE_H
