/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "NativeUi.h"
#include "CheckerPage.h"
#include "DatabasePage.h"
#include "DisplayPage.h"
#include "OnlineClient.h"
#include "PoliciesPage.h"
#include "PublicPoliciesPage.h"
#include "SettingsPage.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"

#include <QAction>
#include <QDragEnterEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPixmap>
#include <QStackedWidget>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

namespace MediaConch {

//---------------------------------------------------------------------------
NativeUi::NativeUi(MainWindow* m, const QList<QAction*>& v)
    : QWidget(m), mainwindow(m), views(v), current_view(MainWindow::RUN_CHECKER_VIEW), page_title(NULL)
{
    setAcceptDrops(true);

    QToolBar* bar = new QToolBar;
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    for (int i = 0; i < views.size(); ++i)
    {
        views[i]->setShortcut(QKeySequence(Qt::CTRL | (Qt::Key)(Qt::Key_1 + i)));
        bar->addAction(views[i]);
    }

    online = new OnlineClient(mainwindow);
    checker = new CheckerPage(mainwindow);
    policies = new PoliciesPage(mainwindow, online);
    public_policies = new PublicPoliciesPage(mainwindow, online);
    displays = new DisplayPage(mainwindow);
    database = new DatabasePage(mainwindow);
    settings = new SettingsPage(mainwindow, online);

    // Same order as in MainWindow::Run_View
    pages = new QStackedWidget;
    pages->addWidget(checker);
    pages->addWidget(policies);
    pages->addWidget(displays);
    pages->addWidget(database);
    pages->addWidget(settings);
    pages->addWidget(public_policies);

    connect(checker, &CheckerPage::policy_created, this, &NativeUi::policy_created);
    connect(policies, &PoliciesPage::policies_changed, checker, &CheckerPage::refresh_lists);
    connect(policies, &PoliciesPage::policy_changed, checker, &CheckerPage::policy_changed);
    connect(public_policies, &PublicPoliciesPage::policy_imported, this, &NativeUi::policy_created);
    connect(displays, &DisplayPage::displays_changed, checker, &CheckerPage::refresh_lists);
    connect(database, &DatabasePage::files_added, mainwindow, &MainWindow::on_actionChecker_triggered);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (has_theme())
    {
        layout->addWidget(create_header(bar));
        page_title = new QLabel;
        page_title->setContentsMargins(12, 10, 12, 0);
        QFont font = page_title->font();
        font.setPointSizeF(font.pointSizeF() * 1.7);
        page_title->setFont(font);
        layout->addWidget(page_title);
    }
    else
        layout->addWidget(bar);
    layout->addWidget(pages, 1);
}

//---------------------------------------------------------------------------
QWidget* NativeUi::create_header(QToolBar* bar)
{
    QWidget* header = new QWidget;
    header->setObjectName("header");
    header->setAttribute(Qt::WA_StyledBackground);

    QPixmap logo(":/native/logo.png");
    logo = logo.copy(0, logo.height() / 5, logo.width(), logo.height() * 5 / 8); // Without the empty borders
    logo = logo.scaledToHeight((int)(36 * devicePixelRatioF()), Qt::SmoothTransformation);
    logo.setDevicePixelRatio(devicePixelRatioF());
    QLabel* image = new QLabel;
    image->setPixmap(logo);
    QLabel* name = new QLabel("MediaConch");
    QFont font = name->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.6);
    name->setFont(font);

    QHBoxLayout* layout = new QHBoxLayout(header);
    layout->setContentsMargins(16, 0, 0, 0);
    layout->setSpacing(10);
    layout->addWidget(image);
    layout->addWidget(name);
    layout->addStretch(1);
    bar->layout()->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(bar);
    return header;
}

//---------------------------------------------------------------------------
void NativeUi::show_view(int view)
{
    if (current_view == MainWindow::RUN_POLICIES_VIEW && view != current_view && !policies->leave())
    {
        // Canceled by the user, the action of the current page must be selected again
        for (int i = 0; i < views.size(); ++i)
            if (views[i]->objectName() == "actionPolicies")
                views[i]->setChecked(true);
        return;
    }

    current_view = view;
    switch (view)
    {
        case MainWindow::RUN_CHECKER_VIEW:         checker->refresh(); break;
        case MainWindow::RUN_POLICIES_VIEW:        policies->reload(); break;
        case MainWindow::RUN_PUBLIC_POLICIES_VIEW: public_policies->load(); break;
        case MainWindow::RUN_DATABASE_VIEW:        database->reload(); break;
        case MainWindow::RUN_SETTINGS_VIEW:        settings->reload(); break;
        default: break;
    }
    pages->setCurrentIndex(view);

    if (page_title)
    {
        const QString titles[] = {tr("Check files"), tr("Policy editor"), tr("Displays"), tr("Database"), tr("Settings"), tr("Public policies")};
        page_title->setText(titles[view]);
    }
}

//---------------------------------------------------------------------------
void NativeUi::policy_created(int id)
{
    policies->reload();
    if (!policies->has_changes())
        policies->select_policy(id);
    checker->refresh_lists();
}

//---------------------------------------------------------------------------
void NativeUi::open_files()
{
    checker->choose_files();
}

//---------------------------------------------------------------------------
void NativeUi::close_all_files()
{
    checker->close_all();
}

//---------------------------------------------------------------------------
bool NativeUi::can_close()
{
    return policies->leave();
}

//---------------------------------------------------------------------------
void NativeUi::add_files(const QStringList& files)
{
    if (current_view == MainWindow::RUN_POLICIES_VIEW)
        policies->import_files(files);
    else if (current_view == MainWindow::RUN_DISPLAY_VIEW)
        displays->import_files(files);
    else
    {
        if (current_view != MainWindow::RUN_CHECKER_VIEW)
            mainwindow->on_actionChecker_triggered();
        checker->add_paths(files);
    }
}

//---------------------------------------------------------------------------
void NativeUi::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

//---------------------------------------------------------------------------
void NativeUi::dropEvent(QDropEvent* event)
{
    QStringList files;
    const QList<QUrl> urls = event->mimeData()->urls();
    for (int i = 0; i < urls.size(); ++i)
        if (urls[i].isLocalFile())
            files << urls[i].toLocalFile();
    event->acceptProposedAction();
    if (!files.isEmpty())
        add_files(files);
}

}
