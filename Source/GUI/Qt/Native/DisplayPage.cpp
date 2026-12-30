/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "DisplayPage.h"
#include "NativeCommon.h"
#include "Theme.h"
#include "GUI/Qt/mainwindow.h"
#include "Common/Core.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QXmlStreamReader>

namespace MediaConch {

//---------------------------------------------------------------------------
DisplayPage::DisplayPage(MainWindow* m) : QWidget(m), mainwindow(m)
{
    QLabel* help = new QLabel(tr("A display is an XSL file which transforms a report into another format: HTML, text, CSV..."));
    help->setWordWrap(true);

    list = new QTreeWidget;
    list->setRootIsDecorated(false);
    list->setAlternatingRowColors(true);
    list->setHeaderLabels(QStringList() << tr("Name") << tr("Type") << tr("File"));
    list->setColumnWidth(0, list->fontMetrics().averageCharWidth() * 40);
    list->setColumnWidth(1, list->fontMetrics().averageCharWidth() * 20);
    connect(list, &QTreeWidget::itemSelectionChanged, this, &DisplayPage::update_actions);

    QPushButton* import_button = new QPushButton(tr("&Import..."));
    set_primary(import_button, GLYPH_IMPORT);
    connect(import_button, &QPushButton::clicked, this, &DisplayPage::choose_import);
    export_button = new QPushButton(tr("&Export..."));
    export_button->setIcon(theme_icon(GLYPH_EXPORT));
    connect(export_button, &QPushButton::clicked, this, &DisplayPage::export_display);
    remove_button = new QPushButton(tr("&Delete"));
    remove_button->setIcon(theme_icon(GLYPH_TRASH));
    connect(remove_button, &QPushButton::clicked, this, &DisplayPage::remove_display);
    QAction* remove_action = new QAction(this);
    remove_action->setShortcut(QKeySequence::Delete);
    remove_action->setShortcutContext(Qt::WidgetShortcut);
    connect(remove_action, &QAction::triggered, remove_button, &QPushButton::click);
    list->addAction(remove_action);
    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(import_button);
    buttons->addWidget(export_button);
    buttons->addWidget(remove_button);
    buttons->addStretch(1);

    QWidget* card = new QWidget;
    QVBoxLayout* layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(help);
    layout->addLayout(buttons);
    layout->addWidget(list, 1);
    set_card(card);
    QVBoxLayout* page_layout = new QVBoxLayout(this);
    page_layout->addWidget(card);
    list->ensurePolished(); // The height of the rows depends on the style
    reload();
}

//---------------------------------------------------------------------------
void DisplayPage::reload()
{
    list->clear();
    const std::vector<QString>& displays = mainwindow->get_displays();
    for (size_t i = 0; i < displays.size(); ++i)
    {
        bool is_system = displays[i].startsWith(":/");
        QTreeWidgetItem* item = new QTreeWidgetItem(list);
        item->setText(0, display_name(displays[i]));
        item->setText(1, is_system ? tr("System") : tr("User"));
        item->setText(2, is_system ? QString() : QDir::toNativeSeparators(displays[i]));
        item->setData(0, Qt::UserRole, (int)i);
    }
    update_actions();
}

//---------------------------------------------------------------------------
int DisplayPage::current() const
{
    const QList<QTreeWidgetItem*> items = list->selectedItems();
    return items.isEmpty() ? -1 : items.first()->data(0, Qt::UserRole).toInt();
}

//---------------------------------------------------------------------------
void DisplayPage::update_actions()
{
    int index = current();
    export_button->setEnabled(index >= 0);
    remove_button->setEnabled(index >= 0 && !mainwindow->get_displays()[index].startsWith(":/"));
}

//---------------------------------------------------------------------------
void DisplayPage::choose_import()
{
    import_files(QFileDialog::getOpenFileNames(this, tr("Import displays"),
        to_qstring(mainwindow->select_correct_load_display_path()), tr("Display files (*.xsl *.xslt);;All files (*)")));
}

//---------------------------------------------------------------------------
static QString check_display(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    QXmlStreamReader xml(&file);
    if (xml.readNextStartElement() && xml.name() != QLatin1String("stylesheet") && xml.name() != QLatin1String("transform"))
        return DisplayPage::tr("this is not an XSL file");
    while (!xml.atEnd())
        xml.readNext();
    return xml.hasError() ? xml.errorString() : QString();
}

//---------------------------------------------------------------------------
void DisplayPage::import_files(const QStringList& files)
{
    if (files.isEmpty())
        return;

    // Same place as the one used for loading displays at startup
    QDir dir(to_qstring(Core::get_local_data_path()) + "displays");
    QStringList errors;
    if (!dir.mkpath("."))
        errors << tr("Unable to create the folder %1").arg(QDir::toNativeSeparators(dir.absolutePath()));

    int imported = 0;
    for (int i = 0; errors.isEmpty() && i < files.size(); ++i)
    {
        const QFileInfo info(files[i]);
        const QString problem = check_display(files[i]);
        if (!problem.isEmpty())
        {
            errors << info.fileName() + ": " + problem;
            break;
        }
        QString path = dir.absoluteFilePath(info.completeBaseName() + ".xsl");
        for (int j = 1; QFile::exists(path); ++j)
            path = dir.absoluteFilePath(QString("%1_%2.xsl").arg(info.completeBaseName()).arg(j));
        QFile file(files[i]);
        if (!file.copy(path))
        {
            errors << info.fileName() + ": " + file.errorString();
            break;
        }
        mainwindow->get_displays().push_back(path);
        ++imported;
    }
    mainwindow->set_last_load_display_path(to_string(QFileInfo(files.last()).absolutePath()));

    if (imported)
    {
        reload();
        list->setCurrentItem(list->topLevelItem(list->topLevelItemCount() - 1));
        Q_EMIT displays_changed();
        mainwindow->set_msg_to_status_bar(tr("Displays imported: %1").arg(imported));
    }
    if (!errors.isEmpty())
    {
        QMessageBox box(QMessageBox::Critical, tr("Import"), errors.join("\n"), QMessageBox::Ok, this);
        box.setTextFormat(Qt::PlainText);
        box.exec();
    }
}

//---------------------------------------------------------------------------
void DisplayPage::export_display()
{
    int index = current();
    if (index < 0)
        return;
    const QString source = mainwindow->get_displays()[index];
    QDir dir(to_qstring(mainwindow->select_correct_save_display_path()));
    const QString path = QFileDialog::getSaveFileName(this, tr("Export a display"),
        dir.absoluteFilePath(QFileInfo(source).completeBaseName() + ".xsl"), tr("Display files (*.xsl)"));
    if (path.isEmpty())
        return;
    mainwindow->set_last_save_display_path(to_string(QFileInfo(path).absolutePath()));
    if (QFileInfo(path) == QFileInfo(source))
        return; // Same file

    // Read then write, for not keeping the read only attribute of the resources
    QFile input(source), output(path);
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly | QIODevice::Truncate)
     || output.write(input.readAll()) != input.size() || !output.flush())
        QMessageBox::critical(this, tr("Export"), tr("Unable to write %1: %2").arg(QDir::toNativeSeparators(path), output.errorString()));
    else
        mainwindow->set_msg_to_status_bar(tr("Display exported"));
}

//---------------------------------------------------------------------------
void DisplayPage::remove_display()
{
    int index = current();
    std::vector<QString>& displays = mainwindow->get_displays();
    if (index < 0 || displays[index].startsWith(":/"))
        return;

    QMessageBox box(QMessageBox::Question, tr("Delete"), tr("Delete the display \"%1\"?").arg(display_name(displays[index])),
                    QMessageBox::Yes | QMessageBox::Cancel, this);
    box.setTextFormat(Qt::PlainText);
    if (box.exec() != QMessageBox::Yes)
        return;

    QFile file(displays[index]);
    if (!file.remove() && file.exists())
    {
        QMessageBox::critical(this, tr("Delete"), file.errorString());
        return;
    }
    displays.erase(displays.begin() + index);
    reload();
    Q_EMIT displays_changed();
}

}
