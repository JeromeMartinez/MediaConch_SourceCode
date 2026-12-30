/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// View of a report: interactive tree if the content is known, text or HTML else
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef REPORTVIEW_H
#define REPORTVIEW_H

#include <QStackedWidget>

class QLabel;
class QTextBrowser;
class QPlainTextEdit;

namespace MediaConch {

class DataTreeView;

class ReportView : public QStackedWidget
{
    Q_OBJECT

public:
    explicit ReportView(QWidget* parent = 0);

    void            show_message(const QString& message);
    void            show_text(const QString& report); // HTML is detected

    // XML content. Return false (and keep the view as is) if there is nothing to show
    bool            show_checks(const QString& xml, bool problems_only);
    bool            show_mediainfo(const QString& xml);
    bool            show_mediatrace(const QString& xml);

    void            focus_search();

private:
    QLabel*         message_label;
    DataTreeView*   tree;
    QTextBrowser*   browser;
    QPlainTextEdit* text;
};

// Message from the implementation checker if it did not do any check, empty else
QString reason_not_checked(const QString& xml);

}

#endif // REPORTVIEW_H
