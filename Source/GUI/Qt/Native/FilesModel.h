/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// List of the files in the checker
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef FILESMODEL_H
#define FILESMODEL_H

#include <QAbstractTableModel>
#include <QString>
#include <vector>

namespace MediaConch {

struct FileRow
{
    FileRow() : id(-1), index(0), policy(-1), display(-1), verbosity(-1), implementation(0), policy_result(0), percent(0),
                is_attachment(false) {}

    QString      key;            // Full path or URL
    long         id;
    unsigned int index;          // Order of adding
    QString      name;
    QString      location;
    int          policy;
    QString      policy_name;
    int          display;
    int          verbosity;
    int          implementation; // Result_State
    int          policy_result;  // Result_State
    double       percent;
    bool         is_attachment;  // Of another file

    bool operator==(const FileRow& r) const
    {
        return id == r.id && policy == r.policy && policy_name == r.policy_name && display == r.display
            && verbosity == r.verbosity && implementation == r.implementation && policy_result == r.policy_result
            && percent == r.percent;
    }
};

class FilesModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column
    {
        COLUMN_NAME,
        COLUMN_IMPLEMENTATION,
        COLUMN_POLICY_RESULT,
        COLUMN_POLICY,
        COLUMN_LOCATION,
        COLUMN_MAX,
    };
    enum { SORT_ROLE = Qt::UserRole };

    explicit FilesModel(QObject* parent = 0) : QAbstractTableModel(parent) {}

    // "files" must be sorted by index. The selection in the views is kept
    void            update(const std::vector<FileRow>& files);
    const std::vector<FileRow>& files() const { return rows; }
    const FileRow*  file(int row) const { return row >= 0 && row < (int)rows.size() ? &rows[row] : NULL; }

    int             rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int             columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant        data(const QModelIndex& index, int role) const override;
    QVariant        headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    std::vector<FileRow> rows;
};

}

#endif // FILESMODEL_H
