/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Compact read only tree, and its view with a search field.
// Used for big reports (MediaInfo, MediaTrace, checks)
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef DATATREEMODEL_H
#define DATATREEMODEL_H

#include <QAbstractItemModel>
#include <QWidget>
#include <vector>

class QHBoxLayout;
class QLabel;
class QLineEdit;
class QTreeView;

namespace MediaConch {

//***************************************************************************
// Class DataTreeModel
//***************************************************************************

class DataTreeModel : public QAbstractItemModel
{
    Q_OBJECT

public:
    enum { COLUMNS = 3 };

    explicit DataTreeModel(QObject* parent = 0);

    // Content: call begin(), add() in display order (parent first), then end()
    void            begin(const QStringList& headers);
    int             add(int parent, const QString& name, const QString& value = QString(),
                        const QString& details = QString(), int state = 0);
    void            set_value(int node, const QString& value, int state = 0);
    void            set_details(int node, const QString& details);
    void            set_name(int node, const QString& name) { nodes[node].text[0] = name; }
    void            end();
    int             size() const { return (int)nodes.size(); }

    // Search from the node after (or before) "from", -1 if not found
    int             find(const QString& text, int from, bool backward) const;
    QModelIndex     index_of(int node) const;
    int             node_of(const QModelIndex& index) const { return index.isValid() ? (int)index.internalId() : -1; }

    // QAbstractItemModel
    QModelIndex     index(int row, int column, const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex     parent(const QModelIndex& index) const override;
    int             rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int             columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant        data(const QModelIndex& index, int role) const override;
    QVariant        headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    struct Node
    {
        QString          text[COLUMNS];
        int              parent;
        int              row;
        int              state;
        std::vector<int> children;
    };

    std::vector<Node>    nodes;
    std::vector<int>     roots;
    QStringList          headers;
};

//***************************************************************************
// Class DataTreeView
//***************************************************************************

class DataTreeView : public QWidget
{
    Q_OBJECT

public:
    explicit DataTreeView(QWidget* parent = 0);

    DataTreeModel*  model() { return tree_model; }
    void            content_changed(int expand_depth, int name_width, int value_width); // Width in %, 0 for the width of the value
    void            add_tool(QWidget* widget);

public Q_SLOTS:
    void            focus_search();

private Q_SLOTS:
    void            search_next();
    void            search_previous();
    void            search_from_current();
    void            copy_selection();

private:
    void            search(int from, bool backward);

    DataTreeModel*  tree_model;
    QTreeView*      view;
    QHBoxLayout*    tools;
    QLineEdit*      search_field;
    QLabel*         search_result;
};

}

#endif // DATATREEMODEL_H
