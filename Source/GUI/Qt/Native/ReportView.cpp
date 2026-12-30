/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "ReportView.h"
#include "DataTreeModel.h"
#include "NativeCommon.h"

#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTextBrowser>
#include <QXmlStreamReader>

namespace MediaConch {

//***************************************************************************
// Parsing of the reports
//***************************************************************************

//---------------------------------------------------------------------------
static QString attribute(const QXmlStreamReader& xml, const char* name)
{
    return xml.attributes().value(QLatin1String(name)).toString();
}

//---------------------------------------------------------------------------
static void append(QString& text, const QString& value, const QString& label = QString())
{
    if (value.isEmpty())
        return;
    if (!text.isEmpty())
        text += QString::fromUtf8(" \xC2\xB7 ");
    if (!label.isEmpty())
        text += label + ": ";
    text += value;
}

//---------------------------------------------------------------------------
static QString outcome_text(const QString& outcome)
{
    switch (state_from_outcome(outcome))
    {
        case STATE_PASS:        return ReportView::tr("Pass");
        case STATE_INFO:        return ReportView::tr("Info");
        case STATE_WARNING:     return ReportView::tr("Warning");
        case STATE_FAIL:        return ReportView::tr("Fail");
        case STATE_NOT_CHECKED: return ReportView::tr("Not applicable");
        default:                return outcome;
    }
}

//---------------------------------------------------------------------------
static QString counts_outcome(const QXmlStreamReader& xml)
{
    if (attribute(xml, "fail_count").toLongLong() > 0)
        return "fail";
    if (attribute(xml, "warn_count").toLongLong() > 0)
        return "warn";
    if (attribute(xml, "info_count").toLongLong() > 0)
        return "info";
    if (attribute(xml, "pass_count").toLongLong() > 0)
        return "pass";
    return "n/a";
}

//---------------------------------------------------------------------------
static QString counts_text(const QXmlStreamReader& xml)
{
    QString text;
    static const char* const names[] = {"fail_count", "warn_count", "info_count", "pass_count"};
    const QString labels[] = {ReportView::tr("fail"), ReportView::tr("warning"), ReportView::tr("info"), ReportView::tr("pass")};
    for (int i = 0; i < 4; ++i)
    {
        QString count = attribute(xml, names[i]);
        if (!count.isEmpty() && count != "0")
            append(text, count + " " + labels[i]);
    }
    return text;
}

//---------------------------------------------------------------------------
static bool is_problem(const QString& outcome)
{
    int state = state_from_outcome(outcome);
    return state == STATE_FAIL || state == STATE_WARNING || state == STATE_INFO;
}

//---------------------------------------------------------------------------
// <test outcome="" reason=""><value name="" offset="" context="" formatid="">value</value></test>
static void parse_test(QXmlStreamReader& xml, DataTreeModel& model, int parent)
{
    const QString outcome = attribute(xml, "outcome");
    const QString reason = attribute(xml, "reason");

    int first = -1;
    while (xml.readNextStartElement())
    {
        if (xml.name() != QLatin1String("value"))
        {
            xml.skipCurrentElement();
            continue;
        }

        const QString name = attribute(xml, "name");
        const QString offset = attribute(xml, "offset");
        const QString context = attribute(xml, "context");
        const QString id = attribute(xml, "formatid");
        QString details;
        if (first < 0)
            append(details, reason);
        append(details, xml.readElementText(QXmlStreamReader::IncludeChildElements), ReportView::tr("value"));
        append(details, offset, ReportView::tr("offset"));
        append(details, context);
        append(details, id);
        // All values after the first one are details of the same test
        int node = model.add(first < 0 ? parent : first, name.isEmpty() ? ReportView::tr("Test") : name,
                             first < 0 ? outcome_text(outcome) : QString(), details,
                             first < 0 ? state_from_outcome(outcome) : STATE_NONE);
        if (first < 0)
            first = node;
    }
    if (first < 0)
        model.add(parent, ReportView::tr("Test"), outcome_text(outcome), reason, state_from_outcome(outcome));
}

//---------------------------------------------------------------------------
static void parse_check(QXmlStreamReader& xml, DataTreeModel& model, int parent, bool problems_only)
{
    const QString outcome = counts_outcome(xml);
    if (problems_only && !is_problem(outcome))
    {
        xml.skipCurrentElement();
        return;
    }

    QString details = attribute(xml, "name");
    append(details, attribute(xml, "tests_run"), ReportView::tr("tests run"));
    int node = model.add(parent, attribute(xml, "icid"), outcome_text(outcome), QString(), state_from_outcome(outcome));
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String("context"))
        {
            const QString name = attribute(xml, "name");
            append(details, xml.readElementText(QXmlStreamReader::IncludeChildElements), name);
        }
        else if (xml.name() == QLatin1String("test") && !(problems_only && !is_problem(attribute(xml, "outcome"))))
            parse_test(xml, model, node);
        else
            xml.skipCurrentElement();
    }
    model.set_details(node, details);
}

//---------------------------------------------------------------------------
static int parse_implementation(QXmlStreamReader& xml, DataTreeModel& model, bool problems_only)
{
    const QString outcome = counts_outcome(xml);
    const QString counts = counts_text(xml);
    int node = model.add(-1, QString(), outcome_text(outcome), counts, state_from_outcome(outcome));
    QString name;
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String("name"))
            name = xml.readElementText(QXmlStreamReader::IncludeChildElements);
        else if (xml.name() == QLatin1String("description"))
            append(name, xml.readElementText(QXmlStreamReader::IncludeChildElements));
        else if (xml.name() == QLatin1String("check"))
            parse_check(xml, model, node, problems_only);
        else
            xml.skipCurrentElement();
    }
    model.set_name(node, name);
    return node;
}

//---------------------------------------------------------------------------
static void add_attribute(const QXmlStreamReader& xml, DataTreeModel& model, int parent, const char* name, const QString& label)
{
    const QString value = attribute(xml, name);
    if (!value.isEmpty())
        model.add(parent, label, QString(), value);
}

//---------------------------------------------------------------------------
static void parse_policy(QXmlStreamReader& xml, DataTreeModel& model, int parent, bool problems_only)
{
    const bool is_rule = xml.name() == QLatin1String("rule");
    const QString outcome = attribute(xml, "outcome");
    if (problems_only && !is_problem(outcome))
    {
        xml.skipCurrentElement();
        return;
    }

    const QString actual = attribute(xml, "actual");
    const QString requested = attribute(xml, "requested");
    QString details;
    if (is_rule)
    {
        if (!requested.isEmpty())
            append(details, (attribute(xml, "operator") + " " + requested).trimmed(), ReportView::tr("requested"));
        if (!actual.isEmpty() || !requested.isEmpty())
            append(details, actual.isEmpty() ? ReportView::tr("(none)") : actual, ReportView::tr("actual"));
    }
    else
    {
        append(details, attribute(xml, "type").toUpper());
        append(details, counts_text(xml));
    }

    int node = model.add(parent, attribute(xml, "name"), outcome_text(outcome), details, state_from_outcome(outcome));
    if (is_rule)
    {
        add_attribute(xml, model, node, "tracktype", ReportView::tr("Track type"));
        add_attribute(xml, model, node, "value", ReportView::tr("Field"));
        add_attribute(xml, model, node, "occurrence", ReportView::tr("Occurrence"));
        add_attribute(xml, model, node, "operator", ReportView::tr("Operator"));
        add_attribute(xml, model, node, "requested", ReportView::tr("Requested"));
        add_attribute(xml, model, node, "actual", ReportView::tr("Actual"));
        add_attribute(xml, model, node, "compared_to", ReportView::tr("Compared to"));
    }
    add_attribute(xml, model, node, "level", ReportView::tr("Level"));
    if (is_rule)
        add_attribute(xml, model, node, "xpath", ReportView::tr("XPath"));

    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String("description"))
        {
            const QString description = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            if (!description.isEmpty())
                model.add(node, ReportView::tr("Description"), QString(), description);
        }
        else if (xml.name() == QLatin1String("source"))
        {
            QString source = attribute(xml, "tracktype");
            append(source, attribute(xml, "occurrence"));
            append(source, attribute(xml, "value"));
            model.add(node, ReportView::tr("Source"), QString(), source);
            xml.skipCurrentElement();
        }
        else if (xml.name() == QLatin1String("policy") || xml.name() == QLatin1String("rule"))
            parse_policy(xml, model, node, problems_only);
        else
            xml.skipCurrentElement();
    }
}

//---------------------------------------------------------------------------
static bool parse_checks(QXmlStreamReader& xml, DataTreeModel& model, bool problems_only)
{
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("MediaConch"))
        return false;
    while (xml.readNextStartElement())
    {
        if (xml.name() != QLatin1String("media"))
        {
            xml.skipCurrentElement();
            continue;
        }
        while (xml.readNextStartElement())
        {
            if (xml.name() == QLatin1String("implementationChecks"))
                parse_implementation(xml, model, problems_only);
            else if (xml.name() == QLatin1String("policy") || xml.name() == QLatin1String("rule"))
            {
                int first = model.size();
                parse_policy(xml, model, -1, problems_only);
                if (problems_only && model.size() == first)
                    model.add(-1, ReportView::tr("No problem found"), QString(), QString(), STATE_PASS);
            }
            else
                xml.skipCurrentElement();
        }
    }
    return !xml.hasError() && model.size() > 0;
}

//---------------------------------------------------------------------------
static void parse_fields(QXmlStreamReader& xml, DataTreeModel& model, int parent)
{
    // Leaf: text. Node: other fields
    while (xml.readNextStartElement())
    {
        const QString name = xml.name().toString();
        QString text;
        int node = model.add(parent, name);
        while (!xml.atEnd())
        {
            xml.readNext();
            if (xml.isEndElement())
                break;
            if (xml.isCharacters())
                text += xml.text().toString();
            else if (xml.isStartElement())
            {
                const QString child_name = xml.name().toString();
                model.add(node, child_name, xml.readElementText(QXmlStreamReader::IncludeChildElements));
            }
        }
        model.set_value(node, text.trimmed());
    }
}

//---------------------------------------------------------------------------
static bool parse_mediainfo(QXmlStreamReader& xml, DataTreeModel& model)
{
    if (!xml.readNextStartElement())
        return false;
    while (xml.readNextStartElement())
    {
        if (xml.name() != QLatin1String("media"))
        {
            xml.skipCurrentElement();
            continue;
        }
        while (xml.readNextStartElement())
        {
            if (xml.name() != QLatin1String("track"))
            {
                xml.skipCurrentElement();
                continue;
            }
            const QString order = attribute(xml, "typeorder");
            int node = model.add(-1, attribute(xml, "type") + (order.isEmpty() ? QString() : " #" + order));
            parse_fields(xml, model, node);
        }
    }
    return !xml.hasError() && model.size() > 0;
}

//---------------------------------------------------------------------------
static QString hexa_offset(const QString& offset)
{
    bool ok;
    qulonglong value = offset.toULongLong(&ok);
    return ok ? QString("0x%1").arg(value, 8, 16, QLatin1Char('0')).toUpper().replace("0X", "0x") : offset;
}

//---------------------------------------------------------------------------
static void parse_block(QXmlStreamReader& xml, DataTreeModel& model, int parent)
{
    // Not recursive, for being safe with deeply nested files
    std::vector<int> parents(1, parent);
    while (!xml.atEnd())
    {
        xml.readNext();
        if (xml.isEndElement())
        {
            parents.pop_back();
            if (parents.empty())
                return;
        }
        else if (xml.isStartElement())
        {
            const QString name = attribute(xml, "name");
            const QString offset = hexa_offset(attribute(xml, "offset"));
            if (xml.name() == QLatin1String("block"))
            {
                QString value = attribute(xml, "info");
                const QXmlStreamAttributes attributes = xml.attributes();
                for (int i = 2; ; ++i) // info2, info3...
                {
                    const QString info = attributes.value(QString("info%1").arg(i)).toString();
                    if (info.isEmpty())
                        break;
                    append(value, info);
                }
                const QString size = attribute(xml, "size");
                if (!size.isEmpty())
                    append(value, ReportView::tr("%1 bytes").arg(size));
                parents.push_back(model.add(parents.back(), name, value, offset));
            }
            else if (xml.name() == QLatin1String("data"))
            {
                const QString info = attribute(xml, "info");
                QString value = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                append(value, info);
                model.add(parents.back(), name, value, offset);
            }
            else
                xml.skipCurrentElement();
        }
    }
}

//---------------------------------------------------------------------------
static bool parse_mediatrace(QXmlStreamReader& xml, DataTreeModel& model)
{
    if (!xml.readNextStartElement())
        return false;
    while (xml.readNextStartElement())
    {
        if (xml.name() == QLatin1String("media"))
            parse_block(xml, model, -1);
        else
            xml.skipCurrentElement();
    }
    return !xml.hasError() && model.size() > 0;
}

//---------------------------------------------------------------------------
QString reason_not_checked(const QString& report)
{
    QXmlStreamReader xml(report);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("MediaConch"))
        return QString();

    QString reason;
    bool has_media = false;
    while (!xml.atEnd())
    {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == QLatin1String("media"))
            has_media = true;
        else if (xml.name() == QLatin1String("implementationChecks"))
        {
            if (attribute(xml, "checks_run").toLongLong() > 0)
                return QString();
        }
        else if (xml.name() == QLatin1String("check") || xml.name() == QLatin1String("policy") || xml.name() == QLatin1String("rule"))
            return QString();
        else if (xml.name() == QLatin1String("name") && reason.isEmpty())
            reason = xml.readElementText(QXmlStreamReader::IncludeChildElements);
    }
    if (xml.hasError() || !has_media)
        return QString();
    return reason.isEmpty() ? ReportView::tr("There is no implementation checker for this file") : reason;
}

//***************************************************************************
// Class ReportView
//***************************************************************************

//---------------------------------------------------------------------------
ReportView::ReportView(QWidget* parent) : QStackedWidget(parent)
{
    message_label = new QLabel;
    message_label->setAlignment(Qt::AlignCenter);
    message_label->setWordWrap(true);
    message_label->setTextFormat(Qt::PlainText);
    addWidget(message_label);

    tree = new DataTreeView;
    addWidget(tree);

    browser = new QTextBrowser;
    browser->setOpenLinks(false); // A report is not trusted content
    browser->setAcceptDrops(false);
    addWidget(browser);

    text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    text->setAcceptDrops(false);
    addWidget(text);
}

//---------------------------------------------------------------------------
void ReportView::show_message(const QString& message)
{
    message_label->setText(message);
    setCurrentWidget(message_label);
}

//---------------------------------------------------------------------------
void ReportView::show_text(const QString& report)
{
    if (report_is_html(report))
    {
        browser->setHtml(report);
        setCurrentWidget(browser);
    }
    else
    {
        text->setPlainText(report);
        setCurrentWidget(text);
    }
}

//---------------------------------------------------------------------------
bool ReportView::show_checks(const QString& content, bool problems_only)
{
    QXmlStreamReader xml(content);
    tree->model()->begin(QStringList() << tr("Check") << tr("Result") << tr("Details"));
    bool ok = parse_checks(xml, *tree->model(), problems_only);
    tree->model()->end();
    if (!ok)
        return false;
    tree->content_changed(problems_only ? 2 : 0, 45, 15);
    setCurrentWidget(tree);
    return true;
}

//---------------------------------------------------------------------------
bool ReportView::show_mediainfo(const QString& content)
{
    QXmlStreamReader xml(content);
    tree->model()->begin(QStringList() << tr("Field") << tr("Value"));
    bool ok = parse_mediainfo(xml, *tree->model());
    tree->model()->end();
    if (!ok)
        return false;
    tree->content_changed(0, 40, 0);
    setCurrentWidget(tree);
    return true;
}

//---------------------------------------------------------------------------
bool ReportView::show_mediatrace(const QString& content)
{
    QXmlStreamReader xml(content);
    tree->model()->begin(QStringList() << tr("Element") << tr("Value") << tr("Offset"));
    bool ok = parse_mediatrace(xml, *tree->model());
    tree->model()->end();
    if (!ok)
        return false;
    tree->content_changed(-1, 45, 40);
    setCurrentWidget(tree);
    return true;
}

//---------------------------------------------------------------------------
void ReportView::focus_search()
{
    if (currentWidget() == tree)
        tree->focus_search();
}

}
