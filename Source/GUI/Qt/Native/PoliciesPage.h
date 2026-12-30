/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Editor of policies
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef POLICIESPAGE_H
#define POLICIESPAGE_H

#include "NativeCommon.h"

#include <QTreeWidget>
#include <QWidget>

class QAction;
class QLabel;
class QLineEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;

namespace MediaConch {

class MainWindow;
class OnlineClient;
class PolicyForm;
class RuleForm;

//***************************************************************************
// Item in the tree
//***************************************************************************

struct PolicyKey
{
    enum Kind { NONE, GROUP, POLICY, RULE };

    PolicyKey(Kind k = NONE, int i = -1, int p = -1, bool e = false) : kind(k), id(i), policy(p), editable(e) {}
    bool operator==(const PolicyKey& k) const { return kind == k.kind && id == k.id; }

    Kind    kind;
    int     id;
    int     policy;   // Policy containing the element, -1 if none
    bool    editable;
};

// Fill a tree with the content of a policy
QTreeWidgetItem* new_policy_item(const PolicyNode& node);
PolicyKey        policy_item_key(const QTreeWidgetItem* item);

//***************************************************************************
// Class PolicyTree
//***************************************************************************

class PolicyTree : public QTreeWidget
{
    Q_OBJECT

public:
    explicit PolicyTree(QWidget* parent = 0);

Q_SIGNALS:
    void            dropped(const PolicyKey& what, const PolicyKey& where, bool copy);

protected:
    void            dragMoveEvent(QDragMoveEvent* event) override;
    void            dropEvent(QDropEvent* event) override;
};

//***************************************************************************
// Class PoliciesPage
//***************************************************************************

class PoliciesPage : public QWidget
{
    Q_OBJECT

public:
    PoliciesPage(MainWindow* mainwindow, OnlineClient* online);
    ~PoliciesPage();

    void            reload();
    bool            leave();                              // Ask what to do with unsaved changes, false if canceled
    bool            has_changes() const { return is_dirty; }
    void            select_policy(int id);
    void            import_files(const QStringList& files);

Q_SIGNALS:
    void            policies_changed();                   // List of policies
    void            policy_changed(int id);               // Content of a policy (root)

private Q_SLOTS:
    void            selection_changed();
    void            form_edited();
    bool            save_form();
    void            revert_form();
    void            create_policy();
    void            create_policy_from_file();
    void            create_sub_policy();
    void            create_rule();
    void            choose_import();
    void            import_online();
    void            export_policy();
    void            publish_policy(bool is_public);
    void            duplicate();
    void            remove();
    void            cut();
    void            copy();
    void            paste();
    void            transfer(const PolicyKey& what, const PolicyKey& where, bool copy);

private:
    void            show_current();
    void            select(const PolicyKey& key);
    PolicyKey       current() const;
    const PolicyNode* find(const PolicyKey& key) const;
    int             root_of(int policy) const;
    bool            is_inside(int policy, int container) const;
    int             target_policy() const;                // Where to add something, -1 if nowhere
    void            content_changed(int policy, const PolicyKey& to_select);
    void            report_error(const QString& err);
    void            update_actions();
    void            filter_tree();

    MainWindow*     mainwindow;
    OnlineClient*   online;
    std::vector<PolicyNode> policies;
    PolicyKey       shown;        // Element in the form
    PolicyKey       clipboard;
    bool            clipboard_cut;
    bool            is_dirty;

    PolicyTree*     tree;
    QLineEdit*      filter_field;
    QSplitter*      splitter;
    QStackedWidget* forms;
    PolicyForm*     policy_form;
    RuleForm*       rule_form;
    QLabel*         title;
    QLabel*         message;
    QPushButton*    save_button;
    QPushButton*    revert_button;
    QAction*        new_policy_action;
    QAction*        new_from_file_action;
    QAction*        new_sub_policy_action;
    QAction*        new_rule_action;
    QAction*        import_action;
    QAction*        import_online_action;
    QAction*        export_action;
    QAction*        publish_action;
    QAction*        send_private_action;
    QAction*        duplicate_action;
    QAction*        cut_action;
    QAction*        copy_action;
    QAction*        paste_action;
    QAction*        remove_action;
};

}

#endif // POLICIESPAGE_H
