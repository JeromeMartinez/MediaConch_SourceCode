/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "PublicPoliciesPage.h"
#include "NativeCommon.h"
#include "OnlineClient.h"
#include "PoliciesPage.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace MediaConch {

enum Role
{
    ROLE_ID = Qt::UserRole,
    ROLE_USER,
    ROLE_DESCRIPTION,
    ROLE_OWNER,         // This is a policy from the user
};

//---------------------------------------------------------------------------
PublicPoliciesPage::PublicPoliciesPage(MainWindow* m, OnlineClient* o)
    : QWidget(m), mainwindow(m), online(o), is_loaded(false), is_loading(false)
{
    // List
    filter_field = new QLineEdit;
    filter_field->setPlaceholderText(tr("Search in names, descriptions and authors"));
    filter_field->setAccessibleName(filter_field->placeholderText());
    filter_field->setClearButtonEnabled(true);
    connect(filter_field, &QLineEdit::textChanged, this, &PublicPoliciesPage::filter_list);
    QPushButton* refresh = new QPushButton(tr("Refresh"));
    refresh->setIcon(theme_icon(GLYPH_REFRESH, QStyle::SP_BrowserReload));
    connect(refresh, &QPushButton::clicked, this, &PublicPoliciesPage::reload);
    login_button = new QPushButton;
    connect(login_button, &QPushButton::clicked, this, [this]()
    {
        if (online->is_logged())
            online->log_out();
        else
            online->with_login(this, []() {});
    });
    connect(online, &OnlineClient::login_changed, this, &PublicPoliciesPage::update_login);
    QHBoxLayout* bar = new QHBoxLayout;
    bar->addWidget(filter_field, 1);
    bar->addWidget(refresh);
    bar->addWidget(login_button);

    list = new QTreeWidget;
    list->setRootIsDecorated(false);
    list->setUniformRowHeights(true);
    list->setAlternatingRowColors(true);
    list->setSortingEnabled(true);
    list->sortByColumn(0, Qt::AscendingOrder);
    list->setHeaderLabels(QStringList() << tr("Policy") << tr("Author") << tr("License"));
    list->header()->setStretchLastSection(true);
    list->setColumnWidth(0, list->fontMetrics().averageCharWidth() * 32);
    list->setColumnWidth(1, list->fontMetrics().averageCharWidth() * 13);
    connect(list, &QTreeWidget::itemSelectionChanged, this, &PublicPoliciesPage::selection_changed);
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);

    QWidget* left = new QWidget;
    QVBoxLayout* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(0, 0, 0, 0);
    left_layout->addLayout(bar);
    left_layout->addWidget(list, 1);
    left_layout->addWidget(status);
    set_card(left);

    // Content
    title = new QLabel;
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    QFont font = title->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.2);
    title->setFont(font);
    details = new QLabel;
    details->setTextFormat(Qt::PlainText);
    details->setWordWrap(true);
    details->setTextInteractionFlags(Qt::TextSelectableByMouse);
    content = new QTreeWidget;
    content->setUniformRowHeights(true);
    content->setHeaderLabels(QStringList() << tr("Name") << tr("Content"));
    content->setColumnWidth(0, content->fontMetrics().averageCharWidth() * 45);
    import_button = new QPushButton(tr("&Add to my policies"));
    set_primary(import_button, GLYPH_IMPORT);
    connect(import_button, &QPushButton::clicked, this, &PublicPoliciesPage::import_policy);
    save_button = new QPushButton(tr("&Save as a file..."));
    save_button->setIcon(theme_icon(GLYPH_SAVE));
    connect(save_button, &QPushButton::clicked, this, &PublicPoliciesPage::save_policy);
    unpublish_button = new QPushButton(tr("&Unpublish"));
    connect(unpublish_button, &QPushButton::clicked, this, &PublicPoliciesPage::unpublish_policy);
    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(import_button);
    buttons->addWidget(save_button);
    buttons->addStretch(1);
    buttons->addWidget(unpublish_button);

    QWidget* right = new QWidget;
    QVBoxLayout* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(6, 0, 0, 0);
    right_layout->addWidget(title);
    right_layout->addWidget(details);
    right_layout->addWidget(content, 1);
    right_layout->addLayout(buttons);
    set_card(right);

    QSplitter* splitter = new QSplitter;
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(left);
    splitter->addWidget(right);
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(splitter);

    login_button->setText(online->is_logged() ? tr("Log out") : tr("Log in..."));
    selection_changed();
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::load()
{
    if (!is_loaded)
        reload();
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::update_login()
{
    login_button->setText(online->is_logged() ? tr("Log out") : tr("Log in..."));
    if (is_loaded)
        reload(); // Policies which can be unpublished depend on the user
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::reload()
{
    if (is_loading)
        return;
    is_loading = true;
    status->setText(tr("Loading..."));
    online->get_public_policies([this](const QByteArray& answer, const QString& network_err)
    {
        is_loading = false;
        const QJsonDocument json = QJsonDocument::fromJson(answer);
        QString err = network_err;
        if (err.isEmpty() && !json.object().value("list").isArray())
            err = tr("unexpected answer from the server");
        if (!err.isEmpty())
        {
            status->setText(tr("Public policies can not be loaded: %1").arg(err));
            return;
        }

        is_loaded = true;
        const QString selected = current_key();
        contents.clear();
        list->setSortingEnabled(false);
        list->clear();
        const QJsonArray policies = json.object().value("list").toArray();
        for (int i = 0; i < policies.size(); ++i)
        {
            const QJsonObject policy = policies[i].toObject();
            const QJsonObject user = policy.value("user").toObject();
            QTreeWidgetItem* item = new QTreeWidgetItem(list);
            const QString license = policy.value("license").toString();
            const QString description = policy.value("description").toString();
            item->setText(0, policy.value("name").toString());
            item->setText(1, user.value("name").toString());
            item->setText(2, license.isEmpty() ? tr("Other") : license);
            item->setToolTip(0, "<qt>" + (description.isEmpty() ? item->text(0) : description).toHtmlEscaped() + "</qt>");
            item->setData(0, ROLE_ID, policy.value("id").toVariant().toString());
            item->setData(0, ROLE_USER, user.value("id").toVariant().toString());
            item->setData(0, ROLE_DESCRIPTION, description);
            item->setData(0, ROLE_OWNER, policy.value("allowEdit").toBool());
        }
        list->setSortingEnabled(true);
        filter_list();
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            if (!selected.isEmpty() && list->topLevelItem(i)->data(0, ROLE_ID).toString() + "/" + list->topLevelItem(i)->data(0, ROLE_USER).toString() == selected)
                list->setCurrentItem(list->topLevelItem(i));
        selection_changed();
    });
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::filter_list()
{
    const QString text = filter_field->text().trimmed();
    int visible = 0;
    for (int i = 0; i < list->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem* item = list->topLevelItem(i);
        bool matches = item->text(0).contains(text, Qt::CaseInsensitive) || item->text(1).contains(text, Qt::CaseInsensitive)
                    || item->data(0, ROLE_DESCRIPTION).toString().contains(text, Qt::CaseInsensitive);
        item->setHidden(!matches);
        visible += matches;
    }
    if (is_loaded)
        status->setText(text.isEmpty() ? tr("Public policies: %1").arg(visible)
                                       : tr("Public policies: %1 of %2").arg(visible).arg(list->topLevelItemCount()));
}

//---------------------------------------------------------------------------
QTreeWidgetItem* PublicPoliciesPage::current() const
{
    const QList<QTreeWidgetItem*> items = list->selectedItems();
    return items.isEmpty() ? NULL : items.first();
}

//---------------------------------------------------------------------------
QString PublicPoliciesPage::current_key() const
{
    const QTreeWidgetItem* item = current();
    return item ? item->data(0, ROLE_ID).toString() + "/" + item->data(0, ROLE_USER).toString() : QString();
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::selection_changed()
{
    const QTreeWidgetItem* item = current();
    content->clear();
    import_button->setEnabled(false);
    save_button->setEnabled(false);
    unpublish_button->setVisible(item && item->data(0, ROLE_OWNER).toBool());
    title->setText(item ? item->text(0) : tr("Select a policy for seeing its content"));
    details->setText(item ? item->data(0, ROLE_DESCRIPTION).toString() : QString());
    if (!item)
        return;

    const QString key = current_key();
    if (contents.contains(key))
    {
        show_content(contents[key]);
        return;
    }

    new QTreeWidgetItem(content, QStringList(tr("Loading...")));
    online->get_public_policy(item->data(0, ROLE_ID).toString(), item->data(0, ROLE_USER).toString(),
                              [this, key](const QByteArray& answer, const QString& err)
    {
        if (err.isEmpty())
            contents.insert(key, QString::fromUtf8(answer));
        if (key != current_key())
            return;
        content->clear();
        if (err.isEmpty())
            show_content(contents[key]);
        else
            new QTreeWidgetItem(content, QStringList(tr("Error: %1").arg(err)));
    });
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::show_content(const QString& xml)
{
    PolicyNode policy;
    QString err;
    if (!parse_policy_xml(xml, policy, err))
    {
        new QTreeWidgetItem(content, QStringList(tr("Error: %1").arg(err)));
        return;
    }
    content->addTopLevelItem(new_policy_item(policy));
    content->expandAll();
    import_button->setEnabled(true);
    save_button->setEnabled(true);
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::import_policy()
{
    const QString name = title->text();
    QString err;
    int id = mainwindow->policy_import_data(contents.value(current_key()), err);
    if (id < 0 || mainwindow->policy_save(id, err) < 0)
    {
        QMessageBox::critical(this, tr("Public policies"), tr("The policy can not be added: %1").arg(err));
        return;
    }
    mainwindow->set_msg_to_status_bar(tr("\"%1\" is added to your policies").arg(name));
    Q_EMIT policy_imported(id);
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::save_policy()
{
    QString err;
    if (mainwindow->policy_export_data(contents.value(current_key()), title->text(), err) < 0
     && err != "No file name selected.") // Canceled
        QMessageBox::critical(this, tr("Public policies"), err);
}

//---------------------------------------------------------------------------
void PublicPoliciesPage::unpublish_policy()
{
    const QTreeWidgetItem* item = current();
    if (!item)
        return;
    const QString id = item->data(0, ROLE_ID).toString();
    QMessageBox box(QMessageBox::Question, tr("Unpublish"),
                    tr("\"%1\" will be no more visible by other people. Do you want to continue?").arg(item->text(0)),
                    QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    if (box.exec() != QMessageBox::Yes)
        return;

    online->with_login(this, [this, id]()
    {
        online->unpublish_policy(id, [this](const QByteArray&, const QString& err)
        {
            if (err.isEmpty())
                reload();
            else
                QMessageBox::critical(this, tr("Unpublish"), tr("The policy is still public: %1").arg(err));
        });
    });
}

}
