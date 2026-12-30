/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Helpers shared by the pages of the native (without web engine) GUI
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef NATIVECOMMON_H
#define NATIVECOMMON_H

#include <QIcon>
#include <QString>
#include <QStringList>
#include <string>
#include <vector>

class QComboBox;
class QWidget;

namespace MediaConch {

class MainWindow;

//***************************************************************************
// Strings
//***************************************************************************

inline QString to_qstring(const std::string& s) { return QString::fromUtf8(s.c_str(), (int)s.size()); }
inline std::string to_string(const QString& s)
{
    QByteArray utf8 = s.toUtf8();
    return std::string(utf8.constData(), utf8.size());
}

//***************************************************************************
// Result of a check
//***************************************************************************

enum Result_State
{
    STATE_NONE,        // No result to show
    STATE_PENDING,     // Analysis is not finished
    STATE_PASS,
    STATE_INFO,
    STATE_WARNING,
    STATE_FAIL,
    STATE_NOT_CHECKED, // There is no checker for this format
};

Result_State state_from_outcome(const QString& outcome);
QIcon        state_icon(int state);
QString      state_text(int state);

//***************************************************************************
// Policies
//***************************************************************************

// Copy of a policy or a rule, independent of the lifetime of the Core objects
struct PolicyNode
{
    struct Field
    {
        QString track_type;
        QString field;
        QString scope;
        QString occurrence;
    };

    PolicyNode() : is_rule(false), id(-1), parent_id(-1), is_system(false), editable(true), has_source(false) {}

    bool                    is_rule;
    int                     id;
    int                     parent_id;
    bool                    is_system;
    bool                    editable;  // false if this is not a policy in the MediaConch format
    QString                 name;
    QString                 level;

    // Policy
    QString                 type;
    QString                 description;
    QString                 license;
    QStringList             tags;
    std::vector<PolicyNode> children;

    // Rule
    Field                   target;
    QString                 ope;
    QString                 value;
    bool                    has_source;
    Field                   source;

    QString                 summary() const; // Human readable description of the rule
};

int  load_policies(MainWindow* mainwindow, std::vector<PolicyNode>& policies, QString& err);
bool parse_policy_xml(const QString& xml, PolicyNode& policy, QString& err);

//***************************************************************************
// Form elements
//***************************************************************************

// Item data are policy ID / index of the display / verbosity / parse speed
void fill_policy_combo(QComboBox* combo, MainWindow* mainwindow, const QVariant& selected);
void fill_display_combo(QComboBox* combo, MainWindow* mainwindow, const QVariant& selected);
void fill_verbosity_combo(QComboBox* combo, const QVariant& selected);
void fill_parsespeed_combo(QComboBox* combo, const QVariant& selected);
void select_data(QComboBox* combo, const QVariant& data);
QString display_name(const QString& path);
int  find_display(MainWindow* mainwindow, const QString& path);

//***************************************************************************
// Reports
//***************************************************************************

bool report_is_html(const QString& report);
bool report_is_xml(const QString& report);
bool report_is_json(const QString& report);
void save_report(MainWindow* mainwindow, const QString& report, long file_id, const QString& report_name);

}

#endif // NATIVECOMMON_H
