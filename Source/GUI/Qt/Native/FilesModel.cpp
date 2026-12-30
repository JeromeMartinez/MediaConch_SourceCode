/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "FilesModel.h"
#include "NativeCommon.h"
#include "Theme.h"

#include <QBrush>
#include <QDir>
#include <QHash>

namespace MediaConch {

//---------------------------------------------------------------------------
void FilesModel::update(const std::vector<FileRow>& files)
{
    QHash<QString, int> positions;
    for (size_t i = 0; i < files.size(); ++i)
        positions.insert(files[i].key, (int)i);

    // Removed files, by contiguous ranges
    for (int last = (int)rows.size() - 1; last >= 0; --last)
    {
        if (positions.contains(rows[last].key))
            continue;
        int first = last;
        while (first > 0 && !positions.contains(rows[first - 1].key))
            --first;
        beginRemoveRows(QModelIndex(), first, last);
        rows.erase(rows.begin() + first, rows.begin() + last + 1);
        endRemoveRows();
        last = first;
    }

    // Updated files
    QHash<QString, bool> known;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const FileRow& file = files[positions.value(rows[i].key)];
        known.insert(file.key, true);
        if (rows[i] == file)
            continue;
        rows[i] = file;
        Q_EMIT dataChanged(index((int)i, 0), index((int)i, COLUMN_MAX - 1));
    }

    // New files
    std::vector<FileRow> added;
    for (size_t i = 0; i < files.size(); ++i)
        if (!known.contains(files[i].key))
            added.push_back(files[i]);
    if (!added.empty())
    {
        beginInsertRows(QModelIndex(), (int)rows.size(), (int)(rows.size() + added.size()) - 1);
        rows.insert(rows.end(), added.begin(), added.end());
        endInsertRows();
    }
}

//---------------------------------------------------------------------------
int FilesModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : (int)rows.size();
}

//---------------------------------------------------------------------------
int FilesModel::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : COLUMN_MAX;
}

//---------------------------------------------------------------------------
QVariant FilesModel::data(const QModelIndex& index, int role) const
{
    const FileRow* f = file(index.row());
    if (!f)
        return QVariant();

    if (index.column() == COLUMN_IMPLEMENTATION || index.column() == COLUMN_POLICY_RESULT)
    {
        int state = index.column() == COLUMN_IMPLEMENTATION ? f->implementation : f->policy_result;
        if (role == Qt::DecorationRole)
            return state_icon(state);
        if (role == Qt::BackgroundRole)
        {
            const QColor color = state_background(state);
            return color.isValid() ? QVariant(QBrush(color)) : QVariant();
        }
        if (role == SORT_ROLE)
            return state;
        if (role == Qt::DisplayRole)
        {
            if (state == STATE_PENDING && f->percent > 0)
                return tr("Analyzing %1%").arg((int)f->percent);
            return state_text(state);
        }
        if (role == Qt::ToolTipRole && state == STATE_NOT_CHECKED)
            return tr("There is no implementation check for the format of this file");
        return QVariant();
    }

    if (role != Qt::DisplayRole && role != SORT_ROLE && role != Qt::ToolTipRole)
        return QVariant();
    switch (index.column())
    {
        case COLUMN_NAME:
            if (role == Qt::ToolTipRole) // Escaped, because a file name may look like HTML
                return "<qt>" + QDir::toNativeSeparators(f->key).toHtmlEscaped() + "</qt>";
            return f->name;
        case COLUMN_POLICY:
            return role == Qt::ToolTipRole ? QVariant() : f->policy_name;
        case COLUMN_LOCATION:
            return role == Qt::ToolTipRole ? QVariant() : QDir::toNativeSeparators(f->location);
        default:
            return QVariant();
    }
}

//---------------------------------------------------------------------------
QVariant FilesModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section)
    {
        case COLUMN_NAME:           return tr("File");
        case COLUMN_IMPLEMENTATION: return tr("Implementation");
        case COLUMN_POLICY_RESULT:  return tr("Policy result");
        case COLUMN_POLICY:         return tr("Policy");
        case COLUMN_LOCATION:       return tr("Folder");
        default:                    return QVariant();
    }
}

}
