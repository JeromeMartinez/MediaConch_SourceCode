/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "SettingsPage.h"
#include "NativeCommon.h"
#include "OnlineClient.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace MediaConch {

//---------------------------------------------------------------------------
struct PathSetting
{
    const char* label;
    std::string (UiSettings::*get)() const;
    void (UiSettings::*set)(const std::string&);
};

static const PathSetting path_settings[] =
{
    {QT_TRANSLATE_NOOP("MediaConch::SettingsPage", "Files to check:"),    &UiSettings::get_default_load_files_path,   &UiSettings::change_default_load_files_path},
    {QT_TRANSLATE_NOOP("MediaConch::SettingsPage", "Saved reports:"),     &UiSettings::get_default_save_report_path,  &UiSettings::change_default_save_report_path},
    {QT_TRANSLATE_NOOP("MediaConch::SettingsPage", "Imported policies:"), &UiSettings::get_default_load_policy_path,  &UiSettings::change_default_load_policy_path},
    {QT_TRANSLATE_NOOP("MediaConch::SettingsPage", "Exported policies:"), &UiSettings::get_default_save_policy_path,  &UiSettings::change_default_save_policy_path},
    {QT_TRANSLATE_NOOP("MediaConch::SettingsPage", "Imported displays:"), &UiSettings::get_default_load_display_path, &UiSettings::change_default_load_display_path},
    {QT_TRANSLATE_NOOP("MediaConch::SettingsPage", "Exported displays:"), &UiSettings::get_default_save_display_path, &UiSettings::change_default_save_display_path},
};

//---------------------------------------------------------------------------
SettingsPage::SettingsPage(MainWindow* m, OnlineClient* o) : QWidget(m), mainwindow(m), online(o)
{
    void (QComboBox::*activated)(int) = &QComboBox::activated;

    // Checker
    policy_combo = new QComboBox;
    connect(policy_combo, activated, this, [this]()
    {
        mainwindow->change_default_policy(policy_combo->currentData().toInt());
        saved();
    });
    display_combo = new QComboBox;
    connect(display_combo, activated, this, [this]()
    {
        const std::vector<QString>& displays = mainwindow->get_displays();
        int display = display_combo->currentData().toInt();
        mainwindow->get_settings().change_default_display(display < 0 || display >= (int)displays.size() ? std::string("last") : to_string(displays[display]));
        saved();
    });
    verbosity_combo = new QComboBox;
    connect(verbosity_combo, activated, this, [this]()
    {
        mainwindow->get_settings().change_default_verbosity(verbosity_combo->currentData().toInt());
        saved();
    });
    parsespeed_combo = new QComboBox;
    connect(parsespeed_combo, activated, this, [this]()
    {
        mainwindow->get_settings().change_default_parsespeed(to_string(parsespeed_combo->currentData().toString()));
        saved();
    });
    captions_combo = new QComboBox;
    captions_combo->addItem(tr("Report a stream only if some content is detected"), "Content");
    captions_combo->addItem(tr("Report a stream if a command is detected, even without content"), "Command");
    captions_combo->addItem(tr("Report all streams, even without content"), "Stream");
    connect(captions_combo, activated, this, [this]()
    {
        mainwindow->get_settings().change_displaycaptions_option(to_string(captions_combo->currentData().toString()));
        saved();
    });

    QGroupBox* checker = new QGroupBox(tr("Default options of the checker"));
    QFormLayout* checker_layout = new QFormLayout(checker);
    checker_layout->addRow(tr("&Policy:"), policy_combo);
    checker_layout->addRow(tr("&Display:"), display_combo);
    checker_layout->addRow(tr("&Verbosity:"), verbosity_combo);
    checker_layout->addRow(tr("Parse &speed:"), parsespeed_combo);
    checker_layout->addRow(tr("608/708 &captions:"), captions_combo);

    // Folders
    QGroupBox* folders = new QGroupBox(tr("Default folders"));
    QFormLayout* folders_layout = new QFormLayout(folders);
    folders_layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (int i = 0; i < PATHS; ++i)
    {
        path_combos[i] = new QComboBox;
        path_combos[i]->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        path_combos[i]->setMinimumContentsLength(30);
        connect(path_combos[i], activated, this, [this, i](int index) { choose_path(i, index); });
        folders_layout->addRow(tr(path_settings[i].label), path_combos[i]);
    }

    // Appearance
    QGroupBox* appearance = new QGroupBox(tr("Appearance"));
    theme_combo = new QComboBox;
    theme_combo->addItem("MediaConch", false);
    theme_combo->addItem(tr("Style of the system"), true);
    select_data(theme_combo, use_system_theme());
    connect(theme_combo, activated, this, [this]()
    {
        set_use_system_theme(theme_combo->currentData().toBool());
        mainwindow->set_msg_to_status_bar(tr("The new appearance is used at the next start of MediaConch"));
    });
    QFormLayout* appearance_layout = new QFormLayout(appearance);
    appearance_layout->addRow(tr("S&tyle:"), theme_combo);

    // MediaConchOnline
    QGroupBox* account = new QGroupBox("MediaConchOnline");
    login_label = new QLabel;
    login_button = new QPushButton;
    connect(login_button, &QPushButton::clicked, this, [this]()
    {
        if (online->is_logged())
            online->log_out();
        else
            online->with_login(this, []() {});
    });
    connect(online, &OnlineClient::login_changed, this, &SettingsPage::update_login);
    QHBoxLayout* account_layout = new QHBoxLayout(account);
    account_layout->addWidget(login_label);
    account_layout->addWidget(login_button);
    account_layout->addStretch(1);

    QWidget* content = new QWidget;
    content->setObjectName("scrolled");
    content->setMaximumWidth(fontMetrics().averageCharWidth() * 130);
    QVBoxLayout* content_layout = new QVBoxLayout(content);
    content_layout->addWidget(checker);
    content_layout->addWidget(folders);
    content_layout->addWidget(appearance);
    content_layout->addWidget(account);
    content_layout->addWidget(new QLabel(tr("Changes are saved immediately.")));
    content_layout->addStretch(1);
    QScrollArea* scroll = new QScrollArea;
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll);

    reload();
}

//---------------------------------------------------------------------------
void SettingsPage::reload()
{
    const UiSettings& settings = mainwindow->get_settings();
    const QString last = tr("Last used");

    fill_policy_combo(policy_combo, mainwindow, -1);
    policy_combo->insertItem(0, last, -2);
    select_data(policy_combo, mainwindow->get_default_policy());

    const QString display = to_qstring(settings.get_default_display());
    fill_display_combo(display_combo, mainwindow, 0);
    display_combo->insertItem(0, last, -1);
    select_data(display_combo, display == "last" ? -1 : mainwindow->get_display_index_by_filename(to_string(display)));

    fill_verbosity_combo(verbosity_combo, 0);
    verbosity_combo->insertItem(0, last, -1);
    select_data(verbosity_combo, settings.get_default_verbosity());

    const std::string parsespeed = settings.get_default_parsespeed();
    fill_parsespeed_combo(parsespeed_combo, "0.5");
    parsespeed_combo->insertItem(0, last, "last");
    select_data(parsespeed_combo, parsespeed.empty() ? QString("0.5") : to_qstring(parsespeed));

    select_data(captions_combo, to_qstring(settings.get_displaycaptions_option()));
    for (int i = 0; i < PATHS; ++i)
        fill_path(i);
    update_login();
}

//---------------------------------------------------------------------------
void SettingsPage::fill_path(int path)
{
    const QString value = to_qstring((mainwindow->get_settings().*path_settings[path].get)());
    QComboBox* combo = path_combos[path];
    combo->clear();
    combo->addItem(tr("Last used"), "last");
    if (!value.isEmpty() && value != "last")
    {
        combo->addItem(QDir::toNativeSeparators(value), value);
        combo->setCurrentIndex(1);
    }
    combo->addItem(tr("Choose a folder..."), QString());
    combo->setToolTip(combo->currentText());
}

//---------------------------------------------------------------------------
void SettingsPage::choose_path(int path, int index)
{
    QString value = path_combos[path]->itemData(index).toString();
    if (value.isEmpty())
    {
        const QString current = to_qstring((mainwindow->get_settings().*path_settings[path].get)());
        value = QFileDialog::getExistingDirectory(this, tr("Choose a folder"), current == "last" ? QString() : current);
    }
    if (!value.isEmpty())
    {
        (mainwindow->get_settings().*path_settings[path].set)(to_string(value));
        saved();
    }
    fill_path(path);
}

//---------------------------------------------------------------------------
void SettingsPage::update_login()
{
    login_label->setText(online->is_logged() ? tr("You are logged in.") : tr("You are not logged in."));
    login_button->setText(online->is_logged() ? tr("Log out") : tr("Log in..."));
}

//---------------------------------------------------------------------------
void SettingsPage::saved()
{
    mainwindow->set_msg_to_status_bar(tr("Settings saved"));
}

}
