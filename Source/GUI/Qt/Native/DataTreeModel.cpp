/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "DataTreeModel.h"
#include "NativeCommon.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace MediaConch {

//***************************************************************************
// Class DataTreeModel
//***************************************************************************

//---------------------------------------------------------------------------
DataTreeModel::DataTreeModel(QObject* parent) : QAbstractItemModel(parent)
{
}

//---------------------------------------------------------------------------
void DataTreeModel::begin(const QStringList& h)
{
    beginResetModel();
    nodes.clear();
    roots.clear();
    headers = h;
}

//---------------------------------------------------------------------------
int DataTreeModel::add(int parent, const QString& name, const QString& value, const QString& details, int state)
{
    int id = (int)nodes.size();
    nodes.push_back(Node());
    std::vector<int>& siblings = parent < 0 ? roots : nodes[parent].children;
    Node& node = nodes.back();
    node.text[0] = name;
    node.text[1] = value;
    node.text[2] = details;
    node.state = state;
    node.parent = parent;
    node.row = (int)siblings.size();
    siblings.push_back(id);
    return id;
}

//---------------------------------------------------------------------------
void DataTreeModel::set_value(int node, const QString& value, int state)
{
    nodes[node].text[1] = value;
    nodes[node].state = state;
}

//---------------------------------------------------------------------------
void DataTreeModel::set_details(int node, const QString& details)
{
    nodes[node].text[2] = details;
}

//---------------------------------------------------------------------------
void DataTreeModel::end()
{
    endResetModel();
}

//---------------------------------------------------------------------------
int DataTreeModel::find(const QString& text, int from, bool backward) const
{
    // Nodes are stored in the order of display
    int count = (int)nodes.size();
    if (text.isEmpty() || !count)
        return -1;

    if (from < 0 || from >= count)
        from = backward ? 0 : count - 1;
    for (int i = 1; i <= count; ++i)
    {
        int id = backward ? (from - i + count) % count : (from + i) % count;
        for (int column = 0; column < COLUMNS; ++column)
            if (nodes[id].text[column].contains(text, Qt::CaseInsensitive))
                return id;
    }
    return -1;
}

//---------------------------------------------------------------------------
QModelIndex DataTreeModel::index_of(int node) const
{
    return node < 0 ? QModelIndex() : createIndex(nodes[node].row, 0, (quintptr)node);
}

//---------------------------------------------------------------------------
QModelIndex DataTreeModel::index(int row, int column, const QModelIndex& parent) const
{
    const std::vector<int>& siblings = parent.isValid() ? nodes[parent.internalId()].children : roots;
    if (row < 0 || row >= (int)siblings.size() || column < 0 || column >= COLUMNS)
        return QModelIndex();
    return createIndex(row, column, (quintptr)siblings[row]);
}

//---------------------------------------------------------------------------
QModelIndex DataTreeModel::parent(const QModelIndex& index) const
{
    return index.isValid() ? index_of(nodes[index.internalId()].parent) : QModelIndex();
}

//---------------------------------------------------------------------------
int DataTreeModel::rowCount(const QModelIndex& parent) const
{
    if (!parent.isValid())
        return (int)roots.size();
    return parent.column() ? 0 : (int)nodes[parent.internalId()].children.size();
}

//---------------------------------------------------------------------------
int DataTreeModel::columnCount(const QModelIndex&) const
{
    return headers.isEmpty() ? (int)COLUMNS : (int)headers.size();
}

//---------------------------------------------------------------------------
QVariant DataTreeModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
        return QVariant();

    const Node& node = nodes[index.internalId()];
    if (role == Qt::DisplayRole)
        return node.text[index.column()];
    if (role == Qt::ToolTipRole && node.text[index.column()].size() > 40)
        return "<qt>" + node.text[index.column()].toHtmlEscaped() + "</qt>";
    if (role == Qt::DecorationRole && index.column() == 1 && node.state != STATE_NONE)
        return state_icon(node.state);
    if (role == Qt::BackgroundRole && index.column() == 1 && state_background(node.state).isValid())
        return QBrush(state_background(node.state));
    return QVariant();
}

//---------------------------------------------------------------------------
QVariant DataTreeModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section < headers.size())
        return headers[section];
    return QVariant();
}

//***************************************************************************
// Class DataTreeView
//***************************************************************************

//---------------------------------------------------------------------------
DataTreeView::DataTreeView(QWidget* parent) : QWidget(parent)
{
    tree_model = new DataTreeModel(this);

    view = new QTreeView;
    view->setModel(tree_model);
    view->setUniformRowHeights(true);
    view->setAlternatingRowColors(true);
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setContextMenuPolicy(Qt::ActionsContextMenu);

    QAction* copy = new QAction(tr("Copy"), view);
    copy->setShortcut(QKeySequence::Copy);
    copy->setShortcutContext(Qt::WidgetShortcut);
    connect(copy, &QAction::triggered, this, &DataTreeView::copy_selection);
    view->addAction(copy);
    QAction* expand = new QAction(tr("Expand all"), view);
    connect(expand, &QAction::triggered, view, &QTreeView::expandAll);
    view->addAction(expand);
    QAction* collapse = new QAction(tr("Collapse all"), view);
    connect(collapse, &QAction::triggered, view, &QTreeView::collapseAll);
    view->addAction(collapse);

    search_field = new QLineEdit;
    search_field->setPlaceholderText(tr("Search"));
    search_field->setClearButtonEnabled(true);
    search_field->setMaximumWidth(260);
    search_field->setAccessibleName(tr("Search in the report"));
    connect(search_field, &QLineEdit::textEdited, this, &DataTreeView::search_from_current);
    connect(search_field, &QLineEdit::returnPressed, this, &DataTreeView::search_next);

    QToolButton* previous = new QToolButton;
    previous->setArrowType(Qt::UpArrow);
    previous->setToolTip(tr("Previous result"));
    previous->setAccessibleName(previous->toolTip());
    connect(previous, &QToolButton::clicked, this, &DataTreeView::search_previous);
    QToolButton* next = new QToolButton;
    next->setArrowType(Qt::DownArrow);
    next->setToolTip(tr("Next result"));
    next->setAccessibleName(next->toolTip());
    connect(next, &QToolButton::clicked, this, &DataTreeView::search_next);
    search_result = new QLabel;

    QToolButton* expand_button = new QToolButton;
    expand_button->setDefaultAction(expand);
    QToolButton* collapse_button = new QToolButton;
    collapse_button->setDefaultAction(collapse);

    tools = new QHBoxLayout;
    tools->addWidget(search_field, 1);
    tools->addWidget(previous);
    tools->addWidget(next);
    tools->addWidget(search_result);
    tools->addStretch(1);
    tools->addWidget(expand_button);
    tools->addWidget(collapse_button);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(tools);
    layout->addWidget(view, 1);
}

//---------------------------------------------------------------------------
void DataTreeView::add_tool(QWidget* widget)
{
    tools->addWidget(widget);
}

//---------------------------------------------------------------------------
void DataTreeView::content_changed(int expand_depth, int name_width, int value_width)
{
    search_result->clear();
    if (expand_depth >= 0)
        view->expandToDepth(expand_depth);
    int width = view->viewport()->width();
    view->header()->setStretchLastSection(true);
    view->setColumnWidth(0, width * name_width / 100);
    if (tree_model->columnCount() > 2 && value_width)
        view->setColumnWidth(1, width * value_width / 100);
    else if (tree_model->columnCount() > 2)
        view->resizeColumnToContents(1);
}

//---------------------------------------------------------------------------
void DataTreeView::search(int from, bool backward)
{
    search_result->clear();
    if (search_field->text().isEmpty())
        return;

    int node = tree_model->find(search_field->text(), from, backward);
    if (node < 0)
    {
        search_result->setText(tr("Not found"));
        return;
    }

    QModelIndex index = tree_model->index_of(node);
    view->setCurrentIndex(index);
    view->scrollTo(index);
}

//---------------------------------------------------------------------------
void DataTreeView::search_next()
{
    search(tree_model->node_of(view->currentIndex()), false);
}

//---------------------------------------------------------------------------
void DataTreeView::search_previous()
{
    search(tree_model->node_of(view->currentIndex()), true);
}

//---------------------------------------------------------------------------
void DataTreeView::search_from_current()
{
    // Stay on the current element if it still matches
    search(tree_model->node_of(view->currentIndex()) - 1, false);
}

//---------------------------------------------------------------------------
void DataTreeView::focus_search()
{
    search_field->setFocus();
    search_field->selectAll();
}

//---------------------------------------------------------------------------
void DataTreeView::copy_selection()
{
    QStringList lines;
    const QModelIndexList rows = view->selectionModel()->selectedRows();
    for (int i = 0; i < rows.size(); ++i)
    {
        QStringList columns;
        for (int column = 0; column < tree_model->columnCount(); ++column)
            columns << rows[i].sibling(rows[i].row(), column).data().toString();
        lines << columns.join("\t");
    }
    QApplication::clipboard()->setText(lines.join("\n"));
}

}
