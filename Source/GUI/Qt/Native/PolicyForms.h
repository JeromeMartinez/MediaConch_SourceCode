/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Forms for the edition of a policy and of a rule
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef POLICYFORMS_H
#define POLICYFORMS_H

#include "NativeCommon.h"

#include <QGridLayout>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QRadioButton;

namespace MediaConch {

class MainWindow;

//***************************************************************************
// Class FormGrid
//***************************************************************************

// Same as QFormLayout, but which correctly handles lines hidden then shown again
class FormGrid : public QGridLayout
{
public:
    explicit FormGrid(QWidget* parent);

    void            add_row(const QString& label, QWidget* field);
    void            set_row_visible(QWidget* field, bool visible);
    void            finish(); // After the last line
};

//***************************************************************************
// Class PolicyForm
//***************************************************************************

class PolicyForm : public QWidget
{
    Q_OBJECT

public:
    explicit PolicyForm(QWidget* parent = 0);

    void            set_policy(const PolicyNode& policy);
    PolicyNode      policy() const;  // Values from the form
    QString         problem() const; // Why the policy cannot be saved, empty if it can
    void            focus_name();

Q_SIGNALS:
    void            edited();

private:
    PolicyNode      node;
    FormGrid*       layout;
    QLineEdit*      name_field;
    QPlainTextEdit* description_field;
    QComboBox*      type_combo;
    QComboBox*      level_combo;
    QComboBox*      license_combo;
    QLineEdit*      tags_field;
};

//***************************************************************************
// Class FieldForm
//***************************************************************************

// Track type, field and occurrence
class FieldForm : public QObject
{
    Q_OBJECT

public:
    FieldForm(MainWindow* mainwindow, FormGrid* layout, QWidget* parent, const QString& prefix);

    void            set_field(const PolicyNode::Field& field);
    PolicyNode::Field field() const;
    void            set_trace(bool is_trace); // MediaTrace: free path instead of a MediaInfo field
    void            set_visible(bool visible);
    void            set_enabled(bool enabled);
    bool            is_valid() const;

Q_SIGNALS:
    void            edited();
    void            field_changed();

private:
    void            update_fields();
    void            update_occurrence();

    MainWindow*     mainwindow;
    FormGrid*       layout;
    QComboBox*      type_combo;
    QComboBox*      field_combo;
    QComboBox*      occurrence_combo;
    QLineEdit*      path_field;
    bool            is_trace;
    bool            is_visible;
    bool            is_enabled;
};

//***************************************************************************
// Class RuleForm
//***************************************************************************

class RuleForm : public QWidget
{
    Q_OBJECT

public:
    RuleForm(MainWindow* mainwindow, QWidget* parent = 0);

    void            set_rule(const PolicyNode& rule);
    PolicyNode      rule() const;    // Values from the form
    QString         problem() const; // Why the rule cannot be saved, empty if it can
    void            focus_name();

Q_SIGNALS:
    void            edited();

private:
    void            update_values();
    void            update_visibility();
    void            update_preview();

    MainWindow*     mainwindow;
    PolicyNode      node;
    FormGrid*       layout;
    QLineEdit*      name_field;
    QRadioButton*   info_radio;
    QRadioButton*   trace_radio;
    FieldForm*      target;
    QComboBox*      operator_combo;
    QCheckBox*      source_check;
    QComboBox*      value_combo;
    FieldForm*      source;
    QComboBox*      level_combo;
    QLabel*         preview;
    bool            is_loading;
};

}

#endif // POLICYFORMS_H
