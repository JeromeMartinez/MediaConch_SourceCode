/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "PoliciesPage.h"
#include "OnlineClient.h"
#include "PolicyForms.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"
#include "Common/XsltPolicy.h"

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace MediaConch {

//***************************************************************************
// Items
//***************************************************************************

enum Item_Role
{
    ROLE_KIND = Qt::UserRole,
    ROLE_ID,
    ROLE_POLICY,
    ROLE_EDITABLE,
};

//---------------------------------------------------------------------------
static void set_item_key(QTreeWidgetItem* item, const PolicyKey& key)
{
    item->setData(0, ROLE_KIND, (int)key.kind);
    item->setData(0, ROLE_ID, key.id);
    item->setData(0, ROLE_POLICY, key.policy);
    item->setData(0, ROLE_EDITABLE, key.editable);

    Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (key.kind == PolicyKey::POLICY || key.kind == PolicyKey::RULE)
        flags |= Qt::ItemIsDragEnabled;
    if (key.editable && key.kind != PolicyKey::RULE)
        flags |= Qt::ItemIsDropEnabled;
    item->setFlags(flags);
}

//---------------------------------------------------------------------------
PolicyKey policy_item_key(const QTreeWidgetItem* item)
{
    if (!item)
        return PolicyKey();
    return PolicyKey((PolicyKey::Kind)item->data(0, ROLE_KIND).toInt(), item->data(0, ROLE_ID).toInt(),
                     item->data(0, ROLE_POLICY).toInt(), item->data(0, ROLE_EDITABLE).toBool());
}

//---------------------------------------------------------------------------
QTreeWidgetItem* new_policy_item(const PolicyNode& node)
{
    QTreeWidgetItem* item = new QTreeWidgetItem;
    item->setText(0, node.name.isEmpty() ? QObject::tr("(no name)") : node.name);
    item->setText(1, node.summary());
    item->setToolTip(1, "<qt>" + item->text(1).toHtmlEscaped() + "</qt>");
    if (!node.description.isEmpty())
        item->setToolTip(0, "<qt>" + node.description.toHtmlEscaped() + "</qt>");
    set_item_key(item, PolicyKey(node.is_rule ? PolicyKey::RULE : PolicyKey::POLICY, node.id, node.parent_id,
                                 !node.is_system && node.editable));
    item->setIcon(0, theme_icon(node.is_rule ? GLYPH_FILE : GLYPH_FOLDER));
    if (!node.is_rule)
    {
        QFont font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
    }
    for (size_t i = 0; i < node.children.size(); ++i)
        item->addChild(new_policy_item(node.children[i]));
    return item;
}

//***************************************************************************
// Class PolicyTree
//***************************************************************************

//---------------------------------------------------------------------------
PolicyTree::PolicyTree(QWidget* parent) : QTreeWidget(parent)
{
    setColumnCount(2);
    setHeaderLabels(QStringList() << tr("Name") << tr("Content"));
    setUniformRowHeights(true);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setDragDropOverwriteMode(true); // Order can not be modified, so there is no drop between elements
    setExpandsOnDoubleClick(true);
}

//---------------------------------------------------------------------------
static QPoint event_position(const QDropEvent* event)
{
#if QT_VERSION >= 0x060000
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

//---------------------------------------------------------------------------
void PolicyTree::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->source() != this)
    {
        event->ignore(); // Files are handled by the window
        return;
    }
    QTreeWidget::dragMoveEvent(event);
}

//---------------------------------------------------------------------------
void PolicyTree::dropEvent(QDropEvent* event)
{
    if (event->source() != this)
    {
        event->ignore();
        return;
    }

    // Only the page modifies the policies, then the tree is updated
    const PolicyKey what = policy_item_key(currentItem());
    const QTreeWidgetItem* item = itemAt(event_position(event));
    event->setDropAction(Qt::IgnoreAction);
    event->accept();
    if (!item)
        return;
    PolicyKey where = policy_item_key(item);
    if (where.kind == PolicyKey::RULE)
        where = policy_item_key(item->parent());
#if QT_VERSION >= 0x060000
    bool copy = event->modifiers() & Qt::ControlModifier;
#else
    bool copy = event->keyboardModifiers() & Qt::ControlModifier;
#endif
    QTimer::singleShot(0, this, [this, what, where, copy]() { Q_EMIT dropped(what, where, copy); });
}

//***************************************************************************
// Constructor/Destructor
//***************************************************************************

//---------------------------------------------------------------------------
static QAction* new_action(QWidget* parent, const QString& text, const QKeySequence& shortcut = QKeySequence())
{
    QAction* action = new QAction(text, parent);
    action->setShortcut(shortcut);
    action->setShortcutContext(Qt::WidgetShortcut);
    return action;
}

//---------------------------------------------------------------------------
PoliciesPage::PoliciesPage(MainWindow* m, OnlineClient* o)
    : QWidget(m), mainwindow(m), online(o), clipboard_cut(false), is_dirty(false)
{
    // Actions
    new_policy_action = new_action(this, tr("New policy"));
    connect(new_policy_action, &QAction::triggered, this, &PoliciesPage::create_policy);
    new_from_file_action = new_action(this, tr("New policy from a media file..."));
    connect(new_from_file_action, &QAction::triggered, this, &PoliciesPage::create_policy_from_file);
    new_sub_policy_action = new_action(this, tr("New sub-policy"));
    connect(new_sub_policy_action, &QAction::triggered, this, &PoliciesPage::create_sub_policy);
    new_rule_action = new_action(this, tr("New rule"));
    connect(new_rule_action, &QAction::triggered, this, &PoliciesPage::create_rule);
    import_action = new_action(this, tr("Import from a file..."));
    connect(import_action, &QAction::triggered, this, &PoliciesPage::choose_import);
    import_online_action = new_action(this, tr("Import from my MediaConchOnline account..."));
    connect(import_online_action, &QAction::triggered, this, &PoliciesPage::import_online);
    export_action = new_action(this, tr("Export to a file..."));
    connect(export_action, &QAction::triggered, this, &PoliciesPage::export_policy);
    publish_action = new_action(this, tr("Publish on MediaConchOnline..."));
    connect(publish_action, &QAction::triggered, this, [this]() { publish_policy(true); });
    send_private_action = new_action(this, tr("Copy to my MediaConchOnline account"));
    connect(send_private_action, &QAction::triggered, this, [this]() { publish_policy(false); });
    duplicate_action = new_action(this, tr("Duplicate"), QKeySequence("Ctrl+D"));
    connect(duplicate_action, &QAction::triggered, this, &PoliciesPage::duplicate);
    cut_action = new_action(this, tr("Cut"), QKeySequence::Cut);
    connect(cut_action, &QAction::triggered, this, &PoliciesPage::cut);
    copy_action = new_action(this, tr("Copy"), QKeySequence::Copy);
    connect(copy_action, &QAction::triggered, this, &PoliciesPage::copy);
    paste_action = new_action(this, tr("Paste"), QKeySequence::Paste);
    connect(paste_action, &QAction::triggered, this, &PoliciesPage::paste);
    remove_action = new_action(this, tr("Delete"), QKeySequence::Delete);
    connect(remove_action, &QAction::triggered, this, &PoliciesPage::remove);

    // Tree
    tree = new PolicyTree;
    tree->setContextMenuPolicy(Qt::ActionsContextMenu);
    QAction* separators[3];
    for (int i = 0; i < 3; ++i)
    {
        separators[i] = new QAction(this);
        separators[i]->setSeparator(true);
    }
    tree->addActions(QList<QAction*>() << new_policy_action << new_sub_policy_action << new_rule_action << separators[0]
                                       << duplicate_action << cut_action << copy_action << paste_action << remove_action << separators[1]
                                       << export_action << publish_action << send_private_action);
    connect(tree, &QTreeWidget::itemSelectionChanged, this, &PoliciesPage::selection_changed, Qt::QueuedConnection);
    connect(tree, &PolicyTree::dropped, this, &PoliciesPage::transfer);

    QToolButton* const buttons[] = {new QToolButton, new QToolButton, new QToolButton, new QToolButton};
    buttons[0]->setText(tr("New"));
    QMenu* new_menu = new QMenu(this);
    new_menu->addActions(QList<QAction*>() << new_policy_action << new_from_file_action << new_sub_policy_action << new_rule_action);
    buttons[0]->setMenu(new_menu);
    buttons[1]->setText(tr("Import"));
    QMenu* import_menu = new QMenu(this);
    import_menu->addActions(QList<QAction*>() << import_action << import_online_action);
    buttons[1]->setMenu(import_menu);
    buttons[2]->setText(tr("Export"));
    QMenu* export_menu = new QMenu(this);
    export_menu->addActions(QList<QAction*>() << export_action << publish_action << send_private_action);
    buttons[2]->setMenu(export_menu);
    buttons[3]->setDefaultAction(remove_action);
    const Glyph glyphs[] = {GLYPH_PLUS, GLYPH_IMPORT, GLYPH_EXPORT, GLYPH_TRASH};
    QHBoxLayout* bar = new QHBoxLayout;
    for (int i = 0; i < 4; ++i)
    {
        if (buttons[i]->defaultAction())
            buttons[i]->defaultAction()->setIcon(theme_icon(glyphs[i]));
        else
            buttons[i]->setIcon(theme_icon(glyphs[i]));
        buttons[i]->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        buttons[i]->setPopupMode(QToolButton::InstantPopup);
        buttons[i]->setFocusPolicy(Qt::TabFocus);
        bar->addWidget(buttons[i]);
    }
    filter_field = new QLineEdit;
    filter_field->setPlaceholderText(tr("Filter"));
    filter_field->setAccessibleName(tr("Filter the policies"));
    filter_field->setClearButtonEnabled(true);
    connect(filter_field, &QLineEdit::textChanged, this, &PoliciesPage::filter_tree);
    bar->addWidget(filter_field, 1);

    QWidget* left = new QWidget;
    QVBoxLayout* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 0, 0);
    left_layout->addLayout(bar);
    left_layout->addWidget(tree, 1);
    set_card(left);

    // Forms
    QLabel* help = new QLabel(tr("Select a policy or a rule for seeing its content.\n\n"
                                 "A policy is a set of rules about the technical characteristics of files."));
    help->setAlignment(Qt::AlignCenter);
    help->setWordWrap(true);
    policy_form = new PolicyForm;
    rule_form = new RuleForm(mainwindow);
    connect(policy_form, &PolicyForm::edited, this, &PoliciesPage::form_edited);
    connect(rule_form, &RuleForm::edited, this, &PoliciesPage::form_edited);
    forms = new QStackedWidget;
    forms->setObjectName("scrolled");
    forms->addWidget(help);
    forms->addWidget(policy_form);
    forms->addWidget(rule_form);
    QScrollArea* scroll = new QScrollArea;
    scroll->setWidget(forms);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    title = new QLabel;
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    QFont font = title->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.2);
    title->setFont(font);
    message = new QLabel;
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    save_button = new QPushButton(tr("&Save"));
    save_button->setIcon(theme_icon(GLYPH_SAVE, QStyle::SP_DialogSaveButton));
    set_primary(save_button, GLYPH_SAVE);
    connect(save_button, &QPushButton::clicked, this, &PoliciesPage::save_form);
    revert_button = new QPushButton(tr("&Revert"));
    connect(revert_button, &QPushButton::clicked, this, &PoliciesPage::revert_form);
    QHBoxLayout* form_buttons = new QHBoxLayout;
    form_buttons->addWidget(message, 1);
    form_buttons->addWidget(revert_button);
    form_buttons->addWidget(save_button);

    QAction* save = new QAction(this);
    save->setShortcut(QKeySequence::Save);
    save->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(save, &QAction::triggered, this, [this]() { if (is_dirty) save_form(); });
    addAction(save);

    QWidget* right = new QWidget;
    QVBoxLayout* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(6, 0, 0, 0);
    right_layout->addWidget(title);
    right_layout->addWidget(scroll, 1);
    right_layout->addLayout(form_buttons);
    set_card(right);

    splitter = new QSplitter;
    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    splitter->setChildrenCollapsible(false);
    splitter->restoreState(QSettings("MediaArea", "MediaConch").value("policies/splitter").toByteArray());
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(splitter);

    tree->setColumnWidth(0, tree->fontMetrics().averageCharWidth() * 45);
    show_current();
    reload();
}

//---------------------------------------------------------------------------
PoliciesPage::~PoliciesPage()
{
    QSettings("MediaArea", "MediaConch").setValue("policies/splitter", splitter->saveState());
}

//***************************************************************************
// Tree
//***************************************************************************

//---------------------------------------------------------------------------
static QString expansion_key(const QTreeWidgetItem* item)
{
    const PolicyKey key = policy_item_key(item);
    return QString("%1/%2").arg((int)key.kind).arg(key.id);
}

//---------------------------------------------------------------------------
void PoliciesPage::reload()
{
    // Current state of the tree
    QStringList expanded;
    bool is_first = !tree->topLevelItemCount();
    const PolicyKey selected = current();
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if ((*it)->isExpanded())
            expanded << expansion_key(*it);
    if (is_first)
        expanded << QString("%1/0").arg((int)PolicyKey::GROUP) << QString("%1/1").arg((int)PolicyKey::GROUP);

    QString err;
    if (load_policies(mainwindow, policies, err) < 0)
        report_error(err);

    {
        const QSignalBlocker blocker(tree);
        tree->clear();
        for (int system = 0; system < 2; ++system)
        {
            QTreeWidgetItem* group = new QTreeWidgetItem;
            set_item_key(group, PolicyKey(PolicyKey::GROUP, system, -1, !system));
            int count = 0;
            for (size_t i = 0; i < policies.size(); ++i)
                if (policies[i].is_system == (system == 1))
                {
                    group->addChild(new_policy_item(policies[i]));
                    ++count;
                }
            group->setText(0, (system ? tr("System policies (read only)") : tr("My policies")) + QString(" (%1)").arg(count));
            group->sortChildren(0, Qt::AscendingOrder);
            tree->addTopLevelItem(group);
        }
        for (QTreeWidgetItemIterator it(tree); *it; ++it)
            if (expanded.contains(expansion_key(*it)))
                (*it)->setExpanded(true);
        filter_tree();
    }
    select(selected);
    update_actions();
}

//---------------------------------------------------------------------------
static bool filter_item(QTreeWidgetItem* item, const QString& text, bool parent_matches)
{
    bool matches = text.isEmpty() || item->text(0).contains(text, Qt::CaseInsensitive) || item->text(1).contains(text, Qt::CaseInsensitive);
    bool child_matches = false;
    for (int i = 0; i < item->childCount(); ++i)
        child_matches |= filter_item(item->child(i), text, matches || parent_matches);
    item->setHidden(!matches && !child_matches && !parent_matches);
    if (!text.isEmpty() && child_matches && !matches)
        item->setExpanded(true);
    return matches || child_matches;
}

//---------------------------------------------------------------------------
void PoliciesPage::filter_tree()
{
    const QString text = filter_field->text().trimmed();
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* group = tree->topLevelItem(i);
        for (int j = 0; j < group->childCount(); ++j)
            filter_item(group->child(j), text, false);
    }
}

//---------------------------------------------------------------------------
PolicyKey PoliciesPage::current() const
{
    const QList<QTreeWidgetItem*> items = tree->selectedItems();
    return items.isEmpty() ? PolicyKey() : policy_item_key(items.first());
}

//---------------------------------------------------------------------------
void PoliciesPage::select(const PolicyKey& key)
{
    // The form is updated later by selection_changed()
    if (key.kind == PolicyKey::NONE)
        return;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if (policy_item_key(*it) == key)
        {
            tree->setCurrentItem(*it);
            tree->scrollToItem(*it);
            return;
        }
    selection_changed();
}

//---------------------------------------------------------------------------
void PoliciesPage::select_policy(int id)
{
    select(PolicyKey(PolicyKey::POLICY, id));
}

//---------------------------------------------------------------------------
static const PolicyNode* find_node(const std::vector<PolicyNode>& nodes, bool is_rule, int id)
{
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        if (nodes[i].is_rule == is_rule && nodes[i].id == id)
            return &nodes[i];
        if (const PolicyNode* node = find_node(nodes[i].children, is_rule, id))
            return node;
    }
    return NULL;
}

//---------------------------------------------------------------------------
const PolicyNode* PoliciesPage::find(const PolicyKey& key) const
{
    if (key.kind != PolicyKey::POLICY && key.kind != PolicyKey::RULE)
        return NULL;
    return find_node(policies, key.kind == PolicyKey::RULE, key.id);
}

//---------------------------------------------------------------------------
int PoliciesPage::root_of(int policy) const
{
    const PolicyNode* node = find_node(policies, false, policy);
    while (node && node->parent_id != -1)
        node = find_node(policies, false, node->parent_id);
    return node ? node->id : -1;
}

//---------------------------------------------------------------------------
bool PoliciesPage::is_inside(int policy, int container) const
{
    for (const PolicyNode* node = find_node(policies, false, policy); node; node = find_node(policies, false, node->parent_id))
        if (node->id == container)
            return true;
    return false;
}

//---------------------------------------------------------------------------
int PoliciesPage::target_policy() const
{
    const PolicyKey key = current();
    if (!key.editable)
        return -1;
    return key.kind == PolicyKey::POLICY ? key.id : key.kind == PolicyKey::RULE ? key.policy : -1;
}

//---------------------------------------------------------------------------
void PoliciesPage::update_actions()
{
    const PolicyKey key = current();
    bool is_element = key.kind == PolicyKey::POLICY || key.kind == PolicyKey::RULE;
    bool is_group = key.kind == PolicyKey::GROUP && key.editable;
    bool has_target = target_policy() >= 0;
    bool is_policy = key.kind == PolicyKey::POLICY;
    new_sub_policy_action->setEnabled(has_target);
    new_rule_action->setEnabled(has_target);
    export_action->setEnabled(is_policy);
    publish_action->setEnabled(is_policy);
    send_private_action->setEnabled(is_policy);
    duplicate_action->setEnabled(is_element && (key.editable || is_policy));
    cut_action->setEnabled(is_element && key.editable);
    copy_action->setEnabled(is_element);
    paste_action->setEnabled(find(clipboard) && (has_target || (is_group && clipboard.kind == PolicyKey::POLICY)));
    remove_action->setEnabled(is_element && key.editable);
}

//***************************************************************************
// Form
//***************************************************************************

//---------------------------------------------------------------------------
void PoliciesPage::selection_changed()
{
    const PolicyKey key = current();
    if (is_dirty && !(key == shown))
    {
        if (!leave())
        {
            select(shown);
            return;
        }
        // The tree is modified if the form was saved
        select(key);
    }
    show_current();
    update_actions();
}

//---------------------------------------------------------------------------
void PoliciesPage::show_current()
{
    const PolicyKey key = current();
    if (is_dirty && key == shown)
        return; // Do not lose the changes

    shown = key;
    const PolicyNode* node = find(key);
    is_dirty = false;
    message->clear();
    title->setText(node ? node->name : QString());
    save_button->setEnabled(false);
    revert_button->setEnabled(false);
    save_button->setVisible(node && key.editable);
    revert_button->setVisible(node && key.editable);
    if (!node)
    {
        forms->setCurrentIndex(0);
        return;
    }
    if (node->is_rule)
        rule_form->set_rule(*node);
    else
        policy_form->set_policy(*node);
    forms->setCurrentIndex(node->is_rule ? 2 : 1);
    if (node->is_system)
        message->setText(tr("System policies are read only. Duplicate it if you want to modify it."));
    else if (!node->editable)
        message->setText(tr("This is not a MediaConch policy, it can not be modified here."));
}

//---------------------------------------------------------------------------
void PoliciesPage::form_edited()
{
    if (!shown.editable)
        return;
    is_dirty = true;
    const QString problem = shown.kind == PolicyKey::RULE ? rule_form->problem() : policy_form->problem();
    message->setText(problem.isEmpty() ? tr("Modified, not saved") : problem);
    save_button->setEnabled(problem.isEmpty());
    revert_button->setEnabled(true);
}

//---------------------------------------------------------------------------
bool PoliciesPage::save_form()
{
    const bool is_rule = shown.kind == PolicyKey::RULE;
    const QString problem = is_rule ? rule_form->problem() : policy_form->problem();
    if (!problem.isEmpty())
    {
        report_error(problem);
        return false;
    }

    QString err;
    int policy;
    if (is_rule)
    {
        const PolicyNode node = rule_form->rule();
        XsltPolicyRule rule;
        rule.node_name = to_string(node.name);
        rule.track_type = to_string(node.target.track_type);
        rule.field = to_string(node.target.field);
        rule.scope = to_string(node.target.scope);
        rule.occurrence = to_string(node.target.occurrence);
        rule.ope = to_string(node.ope);
        rule.value = to_string(node.value);
        rule.level = to_string(node.level);
        if (node.has_source)
        {
            rule.source = new XsltPolicyRule::Source; // Deleted with the rule
            rule.source->track_type = to_string(node.source.track_type);
            rule.source->field = to_string(node.source.field);
            rule.source->scope = to_string(node.source.scope);
            rule.source->occurrence = to_string(node.source.occurrence);
        }
        policy = node.parent_id;
        if (mainwindow->xslt_policy_rule_edit(policy, node.id, &rule, err) < 0)
        {
            report_error(err);
            return false;
        }
    }
    else
    {
        const PolicyNode node = policy_form->policy();
        std::vector<std::string> tags;
        for (int i = 0; i < node.tags.size(); ++i)
            tags.push_back(to_string(node.tags[i]));
        policy = node.id;
        if (mainwindow->policy_change_info(policy, to_string(node.name), to_string(node.description), tags,
                                           to_string(node.level), to_string(node.license), err) < 0
         || mainwindow->policy_change_type(policy, to_string(node.type), err) < 0)
        {
            report_error(err);
            return false;
        }
    }

    is_dirty = false;
    content_changed(policy, shown);
    return true;
}

//---------------------------------------------------------------------------
void PoliciesPage::revert_form()
{
    is_dirty = false;
    show_current();
}

//---------------------------------------------------------------------------
bool PoliciesPage::leave()
{
    if (!is_dirty)
        return true;

    const PolicyNode* node = find(shown);
    QMessageBox box(QMessageBox::Question, tr("Policies"),
                    tr("\"%1\" is modified. Do you want to save the changes?").arg(node ? node->name : QString()),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    switch (box.exec())
    {
        case QMessageBox::Save:
            return save_form();
        case QMessageBox::Discard:
            is_dirty = false;
            return true;
        default:
            return false;
    }
}

//***************************************************************************
// Changes
//***************************************************************************

//---------------------------------------------------------------------------
void PoliciesPage::report_error(const QString& err)
{
    QMessageBox box(QMessageBox::Critical, tr("Policies"), err.isEmpty() ? tr("Unknown error") : err, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

//---------------------------------------------------------------------------
// "policy" is the one having its content modified, -1 if none
void PoliciesPage::content_changed(int policy, const PolicyKey& to_select)
{
    if (policy >= 0)
    {
        QString err;
        if (mainwindow->policy_save(policy, err) < 0)
            report_error(tr("The policy is modified but can not be saved: %1").arg(err));
    }

    reload();
    select(to_select);
    show_current();
    update_actions();
    Q_EMIT policies_changed();
    int root = policy < 0 ? -1 : root_of(policy);
    if (root >= 0)
        Q_EMIT policy_changed(root);
}

//---------------------------------------------------------------------------
void PoliciesPage::create_policy()
{
    if (!leave())
        return;
    QString err;
    int id = mainwindow->xslt_policy_create(-1, err);
    if (id < 0)
    {
        report_error(err);
        return;
    }

    // Same default license as in the web pages
    std::string name;
    if (mainwindow->policy_get_name(id, name, err) < 0
     || mainwindow->policy_change_info(id, name, std::string(), std::vector<std::string>(), std::string(), "CC-BY-SA-4.0+", err) < 0)
        report_error(err);
    content_changed(id, PolicyKey(PolicyKey::POLICY, id));
    policy_form->focus_name();
}

//---------------------------------------------------------------------------
void PoliciesPage::create_policy_from_file()
{
    if (!leave())
        return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Create a policy with the characteristics of a file"),
        to_qstring(mainwindow->select_correct_load_files_path()));
    if (path.isEmpty())
        return;

    // The file is added to the checker, the policy is created when the analysis is finished (see NativeUi::policy_created())
    const QFileInfo file(path);
    mainwindow->set_last_load_files_path(to_string(file.absolutePath()));
    std::string err;
    if (mainwindow->add_file_to_list(file.fileName(), file.absolutePath(), QString::number(mainwindow->select_correct_policy()),
                                     QString::number(mainwindow->select_correct_display()),
                                     QString::number(mainwindow->select_correct_verbosity()), false, true, QStringList(), err) < 0)
        report_error(to_qstring(err));
    else
        mainwindow->set_msg_to_status_bar(tr("Analysis in progress, the policy will be created when it is finished"));
}

//---------------------------------------------------------------------------
void PoliciesPage::create_sub_policy()
{
    int target = target_policy();
    if (target < 0 || !leave())
        return;
    QString err;
    int id = mainwindow->xslt_policy_create(target, err);
    if (id < 0)
    {
        report_error(err);
        return;
    }
    content_changed(target, PolicyKey(PolicyKey::POLICY, id));
    policy_form->focus_name();
}

//---------------------------------------------------------------------------
void PoliciesPage::create_rule()
{
    int target = target_policy();
    if (target < 0 || !leave())
        return;
    QString err;
    int id = mainwindow->xslt_policy_rule_create(target, err);
    if (id < 0)
    {
        report_error(err);
        return;
    }
    content_changed(target, PolicyKey(PolicyKey::RULE, id));
    rule_form->focus_name();
}

//---------------------------------------------------------------------------
void PoliciesPage::duplicate()
{
    const PolicyKey key = current();
    const PolicyNode* node = find(key);
    if (!node)
        return;
    if (node->is_rule)
        transfer(key, PolicyKey(PolicyKey::POLICY, key.policy, -1, key.editable), true);
    else if (key.editable && node->parent_id != -1)
        transfer(key, PolicyKey(PolicyKey::POLICY, node->parent_id, -1, true), true);
    else
        transfer(key, PolicyKey(PolicyKey::GROUP, 0, -1, true), true);
}

//---------------------------------------------------------------------------
void PoliciesPage::cut()
{
    clipboard = current();
    clipboard_cut = true;
    update_actions();
}

//---------------------------------------------------------------------------
void PoliciesPage::copy()
{
    clipboard = current();
    clipboard_cut = false;
    update_actions();
}

//---------------------------------------------------------------------------
void PoliciesPage::paste()
{
    PolicyKey where = current();
    if (where.kind == PolicyKey::RULE)
        where = PolicyKey(PolicyKey::POLICY, where.policy, -1, where.editable);
    bool is_cut = clipboard_cut;
    const PolicyKey what = clipboard;
    if (is_cut)
        clipboard = PolicyKey();
    transfer(what, where, !is_cut);
}

//---------------------------------------------------------------------------
void PoliciesPage::transfer(const PolicyKey& what, const PolicyKey& where, bool copy)
{
    const PolicyNode* node = find(what);
    if (!node || !where.editable || !leave())
        return;
    node = find(what); // The list is modified if there were some changes to save
    if (!node)
        return;

    const int source = node->parent_id;
    const int destination = where.kind == PolicyKey::POLICY ? where.id : -1;
    if (!copy)
    {
        if (!what.editable)
        {
            report_error(tr("System policies are read only, they can only be copied."));
            return;
        }
        if (source == destination)
            return;
        if (!node->is_rule && destination >= 0 && is_inside(destination, node->id))
        {
            report_error(tr("A policy can not be moved inside itself."));
            return;
        }
    }

    QString err;
    int id;
    if (node->is_rule)
    {
        if (destination < 0)
        {
            report_error(tr("A rule must be in a policy."));
            return;
        }
        id = copy ? mainwindow->xslt_policy_rule_duplicate(source, node->id, destination, err)
                  : mainwindow->xslt_policy_rule_move(source, node->id, destination, err);
    }
    else
        id = copy ? mainwindow->policy_duplicate(node->id, destination, err)
                  : mainwindow->policy_move(node->id, destination, err);
    if (id < 0)
    {
        report_error(err);
        return;
    }

    if (!copy && source >= 0)
    {
        if (mainwindow->policy_save(source, err) < 0)
            report_error(err);
        int root = root_of(source);
        if (root >= 0)
            Q_EMIT policy_changed(root);
    }
    content_changed(destination >= 0 ? destination : id,
                    PolicyKey(what.kind, id));
}

//---------------------------------------------------------------------------
void PoliciesPage::remove()
{
    const PolicyKey key = current();
    const PolicyNode* node = find(key);
    if (!node || !key.editable)
        return;

    QMessageBox box(QMessageBox::Question, tr("Delete"),
                    (node->is_rule ? tr("Delete the rule \"%1\"?") : tr("Delete the policy \"%1\" and all its content?")).arg(node->name),
                    QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    if (box.exec() != QMessageBox::Yes)
        return;

    int parent = node->parent_id;
    QString err;
    if ((node->is_rule ? mainwindow->xslt_policy_rule_delete(parent, node->id, err)
                       : mainwindow->policy_remove(node->id, err)) < 0)
    {
        report_error(err);
        return;
    }
    is_dirty = false;
    content_changed(parent, parent >= 0 ? PolicyKey(PolicyKey::POLICY, parent) : PolicyKey(PolicyKey::GROUP, 0));
}

//***************************************************************************
// Import/Export
//***************************************************************************

//---------------------------------------------------------------------------
void PoliciesPage::choose_import()
{
    import_files(QFileDialog::getOpenFileNames(this, tr("Import policies"),
        to_qstring(mainwindow->select_correct_load_policy_path()), tr("Policies (*.xml *.xsl);;All files (*)")));
}

//---------------------------------------------------------------------------
void PoliciesPage::import_files(const QStringList& files)
{
    if (files.isEmpty() || !leave())
        return;

    int last = -1;
    QStringList errors;
    for (int i = 0; i < files.size(); ++i)
    {
        QString err;
        int id = mainwindow->policy_import(files[i], err);
        if (id < 0 || mainwindow->policy_save(id, err) < 0)
            errors << QFileInfo(files[i]).fileName() + ": " + err;
        if (id >= 0)
            last = id;
    }
    mainwindow->set_last_load_policy_path(to_string(QFileInfo(files.last()).absolutePath()));

    if (last >= 0)
    {
        content_changed(-1, PolicyKey(PolicyKey::POLICY, last));
        mainwindow->set_msg_to_status_bar(tr("Policies imported: %1").arg(files.size() - errors.size()));
    }
    if (!errors.isEmpty())
        report_error(tr("Some files can not be imported:") + "\n" + errors.join("\n"));
}

//---------------------------------------------------------------------------
void PoliciesPage::export_policy()
{
    const PolicyKey key = current();
    if (key.kind != PolicyKey::POLICY || !leave())
        return;
    QString err;
    if (mainwindow->policy_export(key.id, err) < 0)
    {
        if (err != "No file name selected.") // Canceled
            report_error(err);
    }
    else
        mainwindow->set_msg_to_status_bar(tr("Policy exported"));
}

//---------------------------------------------------------------------------
void PoliciesPage::publish_policy(bool is_public)
{
    const PolicyKey key = current();
    if (key.kind != PolicyKey::POLICY || !leave())
        return;

    const PolicyNode* node = find(key);
    if (!node)
        return;
    if (is_public)
    {
        QMessageBox box(QMessageBox::Question, tr("Publish"),
                        tr("\"%1\" will be visible by everybody on MediaConchOnline. Do you want to publish it?").arg(node->name),
                        QMessageBox::Yes | QMessageBox::Cancel, this);
        box.setTextFormat(Qt::PlainText);
        if (box.exec() != QMessageBox::Yes)
            return;
    }

    std::string xml;
    QString err;
    if (mainwindow->policy_dump(key.id, xml, err) < 0)
    {
        report_error(err);
        return;
    }
    const QByteArray content(xml.c_str(), (int)xml.size());
    QPointer<PoliciesPage> alive(this);
    online->with_login(this, [this, alive, content, is_public]()
    {
        online->send_policy(content, is_public, [this, alive](const QByteArray&, const QString& err)
        {
            if (!alive)
                return;
            if (err.isEmpty())
                mainwindow->set_msg_to_status_bar(tr("Policy sent to MediaConchOnline"));
            else
                report_error(tr("The policy is not sent: %1").arg(err));
        });
    });
}

//---------------------------------------------------------------------------
void PoliciesPage::import_online()
{
    if (!leave())
        return;

    online->with_login(this, [this]()
    {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("My policies on MediaConchOnline"));
        dialog.resize(500, 350);
        QListWidget* list = new QListWidget;
        list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        QLabel* status = new QLabel(tr("Loading..."));
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
        QPushButton* import = buttons->addButton(tr("Import"), QDialogButtonBox::ActionRole);
        import->setEnabled(false);
        QVBoxLayout* layout = new QVBoxLayout(&dialog);
        layout->addWidget(list);
        layout->addWidget(status);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(list, &QListWidget::itemSelectionChanged, &dialog, [list, import]() { import->setEnabled(!list->selectedItems().isEmpty()); });

        QPointer<QDialog> alive(&dialog);
        online->get_my_policies([alive, list, status](const QByteArray& content, const QString& err)
        {
            if (!alive)
                return;
            const QJsonArray policies = QJsonDocument::fromJson(content).object().value("list").toArray();
            for (int i = 0; i < policies.size(); ++i)
            {
                const QJsonObject policy = policies[i].toObject();
                QListWidgetItem* item = new QListWidgetItem(policy.value("name").toString(), list);
                item->setData(Qt::UserRole, policy.value("id").toVariant().toString());
                item->setToolTip("<qt>" + policy.value("description").toString().toHtmlEscaped() + "</qt>");
            }
            status->setText(!err.isEmpty() ? tr("The policies can not be loaded: %1").arg(err)
                          : policies.isEmpty() ? tr("You have no policy on MediaConchOnline.") : QString());
        });
        connect(import, &QPushButton::clicked, &dialog, [this, alive, list, status]()
        {
            const QList<QListWidgetItem*> items = list->selectedItems();
            for (int i = 0; i < items.size(); ++i)
            {
                const QString name = items[i]->text();
                online->get_my_policy(items[i]->data(Qt::UserRole).toString(), [this, alive, status, name](const QByteArray& content, const QString& network_err)
                {
                    QString err = network_err;
                    int id = -1;
                    if (err.isEmpty())
                        id = mainwindow->policy_import_data(QString::fromUtf8(content), err);
                    if (id >= 0)
                        content_changed(id, PolicyKey(PolicyKey::POLICY, id));
                    if (alive)
                        status->setText(id >= 0 ? tr("\"%1\" is imported").arg(name) : tr("\"%1\" is not imported: %2").arg(name, err));
                });
            }
        });
        dialog.exec();
    });
}

}
