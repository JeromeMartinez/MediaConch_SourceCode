/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "PolicyForms.h"
#include "GUI/Qt/mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRadioButton>

namespace MediaConch {

//---------------------------------------------------------------------------
FormGrid::FormGrid(QWidget* parent) : QGridLayout(parent)
{
    setColumnStretch(1, 1);
}

//---------------------------------------------------------------------------
void FormGrid::add_row(const QString& text, QWidget* field)
{
    const int row = rowCount();
    if (!text.isEmpty())
    {
        QLabel* label = new QLabel(text);
        label->setBuddy(field);
        addWidget(label, row, 0, qobject_cast<QPlainTextEdit*>(field) ? Qt::AlignTop : Qt::AlignVCenter);
    }
    addWidget(field, row, 1);
}

//---------------------------------------------------------------------------
void FormGrid::set_row_visible(QWidget* field, bool visible)
{
    int row, column, row_span, column_span;
    getItemPosition(indexOf(field), &row, &column, &row_span, &column_span);
    if (QLayoutItem* label = itemAtPosition(row, 0))
        label->widget()->setVisible(visible);
    field->setVisible(visible);
}

//---------------------------------------------------------------------------
void FormGrid::finish()
{
    setRowStretch(rowCount(), 1);
}

//---------------------------------------------------------------------------
// Select a value, which is added if it is not one of the expected ones
static void select_or_add(QComboBox* combo, const QString& data)
{
    int index = combo->findData(data);
    if (index < 0)
    {
        combo->addItem(data, data);
        index = combo->count() - 1;
    }
    combo->setCurrentIndex(index);
}

//---------------------------------------------------------------------------
static QComboBox* new_level_combo()
{
    QComboBox* combo = new QComboBox;
    combo->addItem(QObject::tr("Default (error)"), "");
    combo->addItem(QObject::tr("Info"), "info");
    combo->addItem(QObject::tr("Warning"), "warn");
    combo->addItem(QObject::tr("Error"), "error");
    combo->setToolTip(QObject::tr("Consequence on the result when the check fails"));
    return combo;
}

//---------------------------------------------------------------------------
// The library ignores an empty level or license, so it is proposed only if this is the current value
static void set_empty_allowed(QComboBox* combo, const QString& text, bool allowed)
{
    int index = combo->findData("");
    if (allowed && index < 0)
        combo->insertItem(0, text, "");
    else if (!allowed && index >= 0)
        combo->removeItem(index);
}

//***************************************************************************
// Class PolicyForm
//***************************************************************************

//---------------------------------------------------------------------------
PolicyForm::PolicyForm(QWidget* parent) : QWidget(parent)
{
    name_field = new QLineEdit;
    description_field = new QPlainTextEdit;
    description_field->setTabChangesFocus(true);
    description_field->setFixedHeight(description_field->fontMetrics().lineSpacing() * 5);
    type_combo = new QComboBox;
    type_combo->addItem(tr("All rules must be valid (AND)"), "and");
    type_combo->addItem(tr("At least one rule must be valid (OR)"), "or");
    level_combo = new_level_combo();
    license_combo = new QComboBox;
    license_combo->addItem(tr("Other"), "");
    license_combo->addItem("Creative Commons Zero", "CC0-1.0+");
    license_combo->addItem("Creative Commons Attribution", "CC-BY-4.0+");
    license_combo->addItem("Creative Commons Attribution-ShareAlike", "CC-BY-SA-4.0+");
    tags_field = new QLineEdit;
    tags_field->setPlaceholderText(tr("Separated by commas"));

    layout = new FormGrid(this);
    layout->add_row(tr("&Name:"), name_field);
    layout->add_row(tr("&Description:"), description_field);
    layout->add_row(tr("&Type:"), type_combo);
    layout->add_row(tr("&Level:"), level_combo);
    layout->add_row(tr("L&icense:"), license_combo);
    layout->add_row(tr("Ta&gs:"), tags_field);
    layout->finish();

    connect(name_field, &QLineEdit::textEdited, this, &PolicyForm::edited);
    connect(description_field, &QPlainTextEdit::textChanged, this, &PolicyForm::edited);
    connect(tags_field, &QLineEdit::textEdited, this, &PolicyForm::edited);
    QComboBox* const combos[] = {type_combo, level_combo, license_combo};
    for (int i = 0; i < 3; ++i)
        connect(combos[i], static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &PolicyForm::edited);
}

//---------------------------------------------------------------------------
void PolicyForm::set_policy(const PolicyNode& policy)
{
    const QSignalBlocker blocker(this);
    node = policy;
    name_field->setText(policy.name);
    description_field->setPlainText(policy.description);
    select_or_add(type_combo, policy.type.isEmpty() ? QString("and") : policy.type);
    set_empty_allowed(level_combo, tr("Default (error)"), policy.level.isEmpty());
    set_empty_allowed(license_combo, tr("Other"), policy.license.isEmpty());
    select_or_add(level_combo, policy.level);
    select_or_add(license_combo, policy.license);
    tags_field->setText(policy.tags.join(", "));
    layout->set_row_visible(license_combo, policy.parent_id == -1);

    bool read_only = policy.is_system || !policy.editable;
    name_field->setReadOnly(read_only);
    description_field->setReadOnly(read_only);
    tags_field->setReadOnly(read_only);
    type_combo->setEnabled(!read_only);
    level_combo->setEnabled(!read_only);
    license_combo->setEnabled(!read_only);
}

//---------------------------------------------------------------------------
PolicyNode PolicyForm::policy() const
{
    PolicyNode policy = node;
    policy.children.clear();
    policy.name = name_field->text().trimmed();
    policy.description = description_field->toPlainText();
    policy.type = type_combo->currentData().toString();
    policy.level = level_combo->currentData().toString();
    policy.license = license_combo->currentData().toString();
    policy.tags.clear();
    const QStringList tags = tags_field->text().split(',');
    for (int i = 0; i < tags.size(); ++i)
        if (!tags[i].trimmed().isEmpty())
            policy.tags << tags[i].trimmed();
    return policy;
}

//---------------------------------------------------------------------------
QString PolicyForm::problem() const
{
    const PolicyNode p = policy();
    if (p.name.isEmpty())
        return tr("The policy needs a name.");
    if (p.tags.isEmpty() && !node.tags.isEmpty()) // Ignored by the library
        return tr("It is not possible to remove all the tags of a policy, at least one must be kept.");
    return QString();
}

//---------------------------------------------------------------------------
void PolicyForm::focus_name()
{
    name_field->setFocus();
    name_field->selectAll();
}

//***************************************************************************
// Class FieldForm
//***************************************************************************

//---------------------------------------------------------------------------
FieldForm::FieldForm(MainWindow* m, FormGrid* l, QWidget* parent, const QString& prefix)
    : QObject(parent), mainwindow(m), layout(l), is_trace(false), is_visible(true), is_enabled(true)
{
    type_combo = new QComboBox;
    type_combo->addItem(tr("Choose a track type"), "");
    static const char* const types[] = {"General", "Video", "Audio", "Text", "Other", "Image", "Menu"};
    for (int i = 0; i < 7; ++i)
        type_combo->addItem(types[i], types[i]);

    field_combo = new QComboBox;
    field_combo->setEditable(true);
    field_combo->setInsertPolicy(QComboBox::NoInsert);
    field_combo->completer()->setFilterMode(Qt::MatchContains);
    field_combo->completer()->setCompletionMode(QCompleter::PopupCompletion);
    field_combo->lineEdit()->setPlaceholderText(tr("Type for searching a field, e.g. Format"));

    path_field = new QLineEdit;
    path_field->setPlaceholderText("/EBML/EBMLVersion");

    occurrence_combo = new QComboBox;
    occurrence_combo->addItem(tr("Not specified"), "");
    occurrence_combo->addItem(tr("Any"), "any");
    occurrence_combo->addItem(tr("All"), "all");
    for (int i = 1; i <= 16; ++i)
        occurrence_combo->addItem(QString::number(i), QString::number(i));
    occurrence_combo->setToolTip(tr("Which tracks of this type are checked"));

    layout->add_row(prefix + tr("Track type:"), type_combo);
    layout->add_row(prefix + tr("Field:"), field_combo);
    layout->add_row(prefix + tr("Element:"), path_field);
    layout->add_row(prefix + tr("Occurrence:"), occurrence_combo);

    connect(type_combo, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, [this]() {
        update_fields();
        update_occurrence();
        Q_EMIT field_changed();
        Q_EMIT edited();
    });
    connect(field_combo, &QComboBox::currentTextChanged, this, [this]() {
        Q_EMIT field_changed();
        Q_EMIT edited();
    });
    connect(path_field, &QLineEdit::textEdited, this, &FieldForm::edited);
    connect(occurrence_combo, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &FieldForm::edited);
}

//---------------------------------------------------------------------------
void FieldForm::update_fields()
{
    const QSignalBlocker blocker(field_combo);
    const QString current = field_combo->currentText();
    field_combo->clear();

    const std::string type = to_string(type_combo->currentData().toString());
    std::vector<std::string> fields;
    if (!type.empty())
        mainwindow->get_fields_for_type(type, fields);
    for (size_t i = 0; i < fields.size(); ++i)
        field_combo->addItem(to_qstring(fields[i]));
    field_combo->setCurrentIndex(field_combo->findText(current, Qt::MatchExactly | Qt::MatchCaseSensitive));
    field_combo->setEditText(current);
}

//---------------------------------------------------------------------------
void FieldForm::update_occurrence()
{
    // There is always only 1 General track
    bool is_general = type_combo->currentData().toString() == "General";
    int all = occurrence_combo->findData("*");
    if (is_general && all < 0)
    {
        occurrence_combo->addItem("*", "*");
        all = occurrence_combo->count() - 1;
    }
    if (is_general)
        occurrence_combo->setCurrentIndex(all);
    else if (occurrence_combo->currentIndex() == all && occurrence_combo->isEnabled() == false)
        occurrence_combo->setCurrentIndex(0);
    occurrence_combo->setEnabled(is_enabled && !is_general);
}

//---------------------------------------------------------------------------
void FieldForm::set_field(const PolicyNode::Field& field)
{
    const QSignalBlocker blocker(this);
    is_trace = field.scope == "mmt";
    select_or_add(type_combo, field.track_type);
    {
        const QSignalBlocker field_blocker(field_combo);
        field_combo->setEditText(is_trace ? QString() : field.field);
    }
    update_fields();
    path_field->setText(is_trace ? field.field : QString());
    occurrence_combo->setEnabled(true);
    select_or_add(occurrence_combo, field.occurrence);
    // The occurrence of an existing rule is not modified, even if it is not useful
    occurrence_combo->setEnabled(is_enabled && field.track_type != "General");
}

//---------------------------------------------------------------------------
PolicyNode::Field FieldForm::field() const
{
    PolicyNode::Field field;
    if (is_trace)
    {
        field.scope = "mmt";
        field.field = path_field->text().trimmed();
        return field;
    }
    field.track_type = type_combo->currentData().toString();
    field.field = field_combo->currentText().trimmed();
    field.occurrence = occurrence_combo->currentData().toString();
    return field;
}

//---------------------------------------------------------------------------
void FieldForm::set_trace(bool trace)
{
    is_trace = trace;
    set_visible(is_visible);
}

//---------------------------------------------------------------------------
void FieldForm::set_visible(bool visible)
{
    is_visible = visible;
    layout->set_row_visible(type_combo, visible && !is_trace);
    layout->set_row_visible(field_combo, visible && !is_trace);
    layout->set_row_visible(occurrence_combo, visible && !is_trace);
    layout->set_row_visible(path_field, visible && is_trace);
}

//---------------------------------------------------------------------------
void FieldForm::set_enabled(bool enabled)
{
    is_enabled = enabled;
    type_combo->setEnabled(enabled);
    field_combo->setEnabled(enabled);
    path_field->setReadOnly(!enabled);
    occurrence_combo->setEnabled(enabled && type_combo->currentData().toString() != "General");
}

//---------------------------------------------------------------------------
bool FieldForm::is_valid() const
{
    const PolicyNode::Field f = field();
    return !f.field.isEmpty() && (is_trace || !f.track_type.isEmpty());
}

//***************************************************************************
// Class RuleForm
//***************************************************************************

//---------------------------------------------------------------------------
RuleForm::RuleForm(MainWindow* m, QWidget* parent) : QWidget(parent), mainwindow(m), is_loading(false)
{
    name_field = new QLineEdit;
    name_field->setPlaceholderText(tr("Generated from the content if empty"));

    info_radio = new QRadioButton(tr("&MediaInfo field"));
    info_radio->setToolTip(tr("Technical metadata: format, width, duration..."));
    trace_radio = new QRadioButton(tr("Media&Trace element"));
    trace_radio->setToolTip(tr("Any element of the container or of the stream, by its path"));
    QWidget* scope = new QWidget;
    QHBoxLayout* scope_layout = new QHBoxLayout(scope);
    scope_layout->setContentsMargins(0, 0, 0, 0);
    scope_layout->addWidget(info_radio);
    scope_layout->addWidget(trace_radio);
    scope_layout->addStretch(1);

    operator_combo = new QComboBox;
    operator_combo->addItem(tr("exists"), "exists");
    operator_combo->addItem(tr("must not exist"), "must not exist");
    operator_combo->addItem(tr("is equal to (=)"), "=");
    operator_combo->addItem(tr("is not equal to (!=)"), "!=");
    operator_combo->addItem(tr("is less than (<)"), "<");
    operator_combo->addItem(tr("is less than or equal to (<=)"), "<=");
    operator_combo->addItem(tr("is greater than (>)"), ">");
    operator_combo->addItem(tr("is greater than or equal to (>=)"), ">=");
    operator_combo->addItem(tr("starts with"), "starts with");
    operator_combo->addItem(tr("must not start with"), "must not start with");
    operator_combo->addItem(tr("contains"), "contains");
    operator_combo->addItem(tr("must not contain"), "must not contain");

    source_check = new QCheckBox(tr("&Compare to another field instead of a value"));
    value_combo = new QComboBox;
    value_combo->setEditable(true);
    value_combo->setInsertPolicy(QComboBox::NoInsert);
    value_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    value_combo->completer()->setFilterMode(Qt::MatchContains);
    value_combo->completer()->setCompletionMode(QCompleter::PopupCompletion);
    level_combo = new_level_combo();
    preview = new QLabel;
    preview->setTextFormat(Qt::PlainText);
    preview->setWordWrap(true);
    preview->setTextInteractionFlags(Qt::TextSelectableByMouse);

    layout = new FormGrid(this);
    layout->add_row(tr("&Name:"), name_field);
    layout->add_row(tr("Check:"), scope);
    target = new FieldForm(mainwindow, layout, this, QString());
    layout->add_row(tr("&Operator:"), operator_combo);
    layout->add_row(QString(), source_check);
    layout->add_row(tr("&Value:"), value_combo);
    source = new FieldForm(mainwindow, layout, this, tr("Compared to: "));
    layout->add_row(tr("&Level:"), level_combo);
    layout->add_row(tr("Rule:"), preview);
    layout->finish();

    connect(info_radio, &QRadioButton::toggled, this, [this]() { update_visibility(); Q_EMIT edited(); });
    connect(source_check, &QCheckBox::toggled, this, [this]() { update_visibility(); Q_EMIT edited(); });
    connect(operator_combo, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, [this]() { update_visibility(); Q_EMIT edited(); });
    connect(level_combo, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &RuleForm::edited);
    connect(name_field, &QLineEdit::textEdited, this, &RuleForm::edited);
    connect(value_combo, &QComboBox::editTextChanged, this, &RuleForm::edited);
    connect(target, &FieldForm::field_changed, this, &RuleForm::update_values);
    connect(target, &FieldForm::edited, this, &RuleForm::edited);
    connect(source, &FieldForm::edited, this, &RuleForm::edited);
    connect(this, &RuleForm::edited, this, &RuleForm::update_preview);
}

//---------------------------------------------------------------------------
void RuleForm::set_rule(const PolicyNode& rule)
{
    is_loading = true;
    {
        const QSignalBlocker blocker(this);
        node = rule;
        name_field->setText(rule.name);
        // "blocker" does not block the lambda functions, they only update the visibility
        (rule.target.scope == "mmt" ? trace_radio : info_radio)->setChecked(true);
        target->set_field(rule.target);
        select_or_add(operator_combo, rule.ope.isEmpty() ? QString("exists") : rule.ope);
        source_check->setChecked(rule.has_source);
        PolicyNode::Field source_field = rule.source;
        if (!rule.has_source)
            source_field.scope = rule.target.scope;
        source->set_field(source_field);
        select_or_add(level_combo, rule.level);
        value_combo->setEditText(rule.value);
        update_values();

        bool enabled = !rule.is_system;
        name_field->setReadOnly(!enabled);
        QWidget* const fields[] = {info_radio, trace_radio, operator_combo, source_check, value_combo, level_combo};
        for (int i = 0; i < 6; ++i)
            fields[i]->setEnabled(enabled);
        target->set_enabled(enabled);
        source->set_enabled(enabled);
    }
    is_loading = false;
    update_visibility();
    update_preview();
}

//---------------------------------------------------------------------------
PolicyNode RuleForm::rule() const
{
    PolicyNode rule = node;
    rule.name = name_field->text().trimmed();
    rule.target = target->field();
    rule.ope = operator_combo->currentData().toString();
    rule.level = level_combo->currentData().toString();
    rule.has_source = false;
    rule.source = PolicyNode::Field();
    rule.value.clear();
    if (rule.ope != "exists" && rule.ope != "must not exist")
    {
        rule.has_source = source_check->isChecked();
        if (rule.has_source)
            rule.source = source->field();
        else
            rule.value = value_combo->currentText();
    }
    if (rule.name.isEmpty())
        rule.name = rule.summary();
    return rule;
}

//---------------------------------------------------------------------------
QString RuleForm::problem() const
{
    const PolicyNode r = rule();
    if (!target->is_valid())
        return r.target.scope == "mmt" ? tr("Choose the element to check.") : tr("Choose the track type and the field to check.");
    if (r.has_source && !source->is_valid())
        return tr("Choose the field to compare to.");
    if (!r.has_source && r.ope != "exists" && r.ope != "must not exist" && r.value.isEmpty())
        return tr("Set the value to compare to.");
    return QString();
}

//---------------------------------------------------------------------------
void RuleForm::update_values()
{
    const QSignalBlocker blocker(value_combo);
    const QString current = value_combo->currentText();
    value_combo->clear();

    const PolicyNode::Field field = target->field();
    std::vector<std::string> values;
    if (field.scope.isEmpty() && !field.track_type.isEmpty() && !field.field.isEmpty())
        mainwindow->get_values_for_type_field(to_string(field.track_type), to_string(field.field), values);
    for (size_t i = 0; i < values.size(); ++i)
        value_combo->addItem(to_qstring(values[i]));
    value_combo->setCurrentIndex(value_combo->findText(current, Qt::MatchExactly | Qt::MatchCaseSensitive));
    value_combo->setEditText(current);
}

//---------------------------------------------------------------------------
void RuleForm::update_visibility()
{
    if (is_loading)
        return;

    bool is_trace = trace_radio->isChecked();
    const QString ope = operator_combo->currentData().toString();
    bool has_value = ope != "exists" && ope != "must not exist";
    bool has_source = source_check->isChecked();
    target->set_trace(is_trace);
    layout->set_row_visible(source_check, has_value);
    layout->set_row_visible(value_combo, has_value && !has_source);
    source->set_trace(is_trace);
    source->set_visible(has_value && has_source);
}

//---------------------------------------------------------------------------
void RuleForm::update_preview()
{
    const QString text = problem();
    preview->setText(text.isEmpty() ? rule().summary() : text);
}

//---------------------------------------------------------------------------
void RuleForm::focus_name()
{
    name_field->setFocus();
    name_field->selectAll();
}

}
