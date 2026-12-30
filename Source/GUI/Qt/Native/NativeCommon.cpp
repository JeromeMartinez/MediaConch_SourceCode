/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "NativeCommon.h"
#include "GUI/Qt/mainwindow.h"

#include <QCoreApplication>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QTextStream>
#include <QXmlStreamReader>

namespace MediaConch {

namespace {

QString tr(const char* text)
{
    return QCoreApplication::translate("NativeCommon", text);
}

}

//***************************************************************************
// Result of a check
//***************************************************************************

//---------------------------------------------------------------------------
Result_State state_from_outcome(const QString& outcome)
{
    if (outcome == "pass")
        return STATE_PASS;
    if (outcome == "info")
        return STATE_INFO;
    if (outcome == "warn")
        return STATE_WARNING;
    if (outcome == "fail")
        return STATE_FAIL;
    if (outcome.toLower() == "n/a")
        return STATE_NOT_CHECKED;
    return STATE_NONE;
}

//---------------------------------------------------------------------------
QString state_text(int state)
{
    switch (state)
    {
        case STATE_PASS:        return tr("Valid");
        case STATE_INFO:        return tr("Valid (info)");
        case STATE_WARNING:     return tr("Valid (warning)");
        case STATE_FAIL:        return tr("Not valid");
        case STATE_NOT_CHECKED: return tr("Not checked");
        case STATE_PENDING:     return tr("Analyzing...");
        default:                return QString();
    }
}

//---------------------------------------------------------------------------
static QPixmap state_pixmap(int state, int size)
{
    // Shapes differ, so results are readable without relying on colors only
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 16.0, size / 16.0);
    p.setPen(Qt::NoPen);

    QPen pen(Qt::white, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    switch (state)
    {
        case STATE_PASS:
            p.setBrush(QColor(0x2e, 0x94, 0x44));
            p.drawEllipse(1, 1, 14, 14);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF() << QPointF(4.7, 8.3) << QPointF(7, 10.6) << QPointF(11.3, 5.8));
            break;
        case STATE_INFO:
            p.setBrush(QColor(0x2b, 0x78, 0xc5));
            p.drawEllipse(1, 1, 14, 14);
            p.setPen(pen);
            p.drawPoint(QPointF(8, 4.9));
            p.drawLine(QPointF(8, 7.8), QPointF(8, 11.2));
            break;
        case STATE_WARNING:
            p.setBrush(QColor(0xd4, 0x83, 0x00));
            p.drawPolygon(QPolygonF() << QPointF(8, 1) << QPointF(15.5, 14.5) << QPointF(0.5, 14.5));
            p.setPen(pen);
            p.drawLine(QPointF(8, 6.2), QPointF(8, 9.2));
            p.drawPoint(QPointF(8, 12.2));
            break;
        case STATE_FAIL:
            p.setBrush(QColor(0xcc, 0x33, 0x33));
            p.drawRoundedRect(1, 1, 14, 14, 3, 3);
            p.setPen(pen);
            p.drawLine(QPointF(5.2, 5.2), QPointF(10.8, 10.8));
            p.drawLine(QPointF(10.8, 5.2), QPointF(5.2, 10.8));
            break;
        case STATE_PENDING:
        case STATE_NOT_CHECKED:
            pen.setColor(QColor(0x88, 0x88, 0x88));
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            if (state == STATE_PENDING)
                p.drawArc(QRectF(2, 2, 12, 12), 0, 270 * 16);
            else
                p.drawLine(QPointF(4, 8), QPointF(12, 8));
            break;
        default:
            break;
    }
    return pixmap;
}

//---------------------------------------------------------------------------
QIcon state_icon(int state)
{
    static QIcon icons[STATE_NOT_CHECKED + 1];

    if (state <= STATE_NONE || state > STATE_NOT_CHECKED)
        return QIcon();
    if (icons[state].isNull())
    {
        for (int size = 16; size <= 48; size += 16)
        {
            icons[state].addPixmap(state_pixmap(state, size));
            icons[state].addPixmap(state_pixmap(state, size), QIcon::Selected); // Else colors are modified by the style
        }
    }
    return icons[state];
}

//***************************************************************************
// Policies
//***************************************************************************

//---------------------------------------------------------------------------
static QString field_summary(const PolicyNode::Field& f)
{
    if (f.scope == "mmt")
        return f.field;

    QString ret = f.track_type;
    if (!f.occurrence.isEmpty() && f.occurrence != "*")
        ret += " (" + f.occurrence + ")";
    return ret + "/" + f.field;
}

//---------------------------------------------------------------------------
QString PolicyNode::summary() const
{
    if (!is_rule)
        return type.toUpper();

    if (target.field.isEmpty())
        return QString();
    if (ope.isEmpty() || ope == "exists")
        return field_summary(target) + " " + tr("exists");
    if (ope == "must not exist")
        return field_summary(target) + " " + ope;
    return field_summary(target) + " " + ope + " " + (has_source ? field_summary(source) : value);
}

//---------------------------------------------------------------------------
static void copy_policy(const MediaConchLib::Policy_Policy* p, PolicyNode& node)
{
    node.id = p->id;
    node.parent_id = p->parent_id;
    node.is_system = p->is_system;
    node.editable = p->kind == "XSLT";
    node.type = to_qstring(p->type);
    node.name = to_qstring(p->name);
    node.description = to_qstring(p->description);
    node.level = to_qstring(p->level);
    node.license = to_qstring(p->license);
    for (size_t i = 0; i < p->tags.size(); ++i)
        node.tags << to_qstring(p->tags[i]);

    for (size_t i = 0; i < p->children.size(); ++i)
    {
        PolicyNode child;
        if (p->children[i].first == 0)
        {
            if (!p->children[i].second.policy)
                continue;
            copy_policy(p->children[i].second.policy, child);
        }
        else
        {
            const MediaConchLib::XSLT_Policy_Rule* r = p->children[i].second.rule;
            if (!r)
                continue;
            child.is_rule = true;
            child.id = r->id;
            child.name = to_qstring(r->name);
            child.level = to_qstring(r->level);
            child.target.track_type = to_qstring(r->tracktype);
            child.target.field = to_qstring(r->field);
            child.target.scope = to_qstring(r->scope);
            child.target.occurrence = to_qstring(r->occurrence);
            child.ope = to_qstring(r->ope);
            child.value = to_qstring(r->value);
            if (r->source)
            {
                child.has_source = true;
                child.source.track_type = to_qstring(r->source->tracktype);
                child.source.field = to_qstring(r->source->field);
                child.source.scope = to_qstring(r->source->scope);
                child.source.occurrence = to_qstring(r->source->occurrence);
            }
        }
        child.parent_id = node.id;
        child.is_system = node.is_system;
        node.children.push_back(child);
    }
}

//---------------------------------------------------------------------------
static void delete_policy_children(MediaConchLib::Policy_Policy* p)
{
    // Children are not owned by the structure provided by the library
    for (size_t i = 0; i < p->children.size(); ++i)
    {
        if (p->children[i].first == 0)
        {
            if (p->children[i].second.policy)
                delete_policy_children(p->children[i].second.policy);
            delete p->children[i].second.policy;
        }
        else
            delete p->children[i].second.rule;
    }
    p->children.clear();
}

//---------------------------------------------------------------------------
int load_policies(MainWindow* mainwindow, std::vector<PolicyNode>& policies, QString& err)
{
    policies.clear();

    MediaConchLib::Get_Policies res;
    if (mainwindow->get_policies("JSON", res, err) < 0)
        return -1;
    if (!res.policies)
        return 0;

    for (size_t i = 0; i < res.policies->size(); ++i)
    {
        MediaConchLib::Policy_Policy* p = res.policies->at(i);
        if (!p)
            continue;
        PolicyNode node;
        copy_policy(p, node);
        delete_policy_children(p);
        policies.push_back(node);
    }
    return 0;
}

//---------------------------------------------------------------------------
static void parse_policy_element(QXmlStreamReader& xml, PolicyNode& node)
{
    const QXmlStreamAttributes attributes = xml.attributes();
    node.is_rule = xml.name() == QLatin1String("rule");
    node.name = attributes.value("name").toString();
    node.level = attributes.value("level").toString();
    if (node.is_rule)
    {
        node.target.track_type = attributes.value("tracktype").toString();
        node.target.field = attributes.value("value").toString();
        node.target.scope = attributes.value("scope").toString();
        node.target.occurrence = attributes.value("occurrence").toString();
        node.ope = attributes.value("operator").toString();
    }
    else
    {
        node.type = attributes.value("type").toString();
        node.license = attributes.value("license").toString();
    }

    while (!xml.atEnd())
    {
        xml.readNext();
        if (xml.isEndElement())
            return;
        if (xml.isCharacters() && node.is_rule)
            node.value += xml.text().toString();
        if (!xml.isStartElement())
            continue;

        if (xml.name() == QLatin1String("policy") || xml.name() == QLatin1String("rule"))
        {
            node.children.push_back(PolicyNode());
            parse_policy_element(xml, node.children.back());
        }
        else if (xml.name() == QLatin1String("description"))
            node.description = xml.readElementText(QXmlStreamReader::IncludeChildElements);
        else if (xml.name() == QLatin1String("tag"))
            node.tags << xml.readElementText(QXmlStreamReader::IncludeChildElements);
        else if (xml.name() == QLatin1String("source") && node.is_rule)
        {
            const QXmlStreamAttributes source = xml.attributes();
            node.has_source = true;
            node.source.track_type = source.value("tracktype").toString();
            node.source.field = source.value("value").toString();
            node.source.scope = source.value("scope").toString();
            node.source.occurrence = source.value("occurrence").toString();
            xml.skipCurrentElement();
        }
        else
            xml.skipCurrentElement();
    }
}

//---------------------------------------------------------------------------
bool parse_policy_xml(const QString& content, PolicyNode& policy, QString& err)
{
    QXmlStreamReader xml(content);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("policy"))
    {
        err = xml.hasError() ? xml.errorString() : tr("This is not a MediaConch policy.");
        return false;
    }
    parse_policy_element(xml, policy);
    if (xml.hasError())
    {
        err = xml.errorString();
        return false;
    }
    return true;
}

//***************************************************************************
// Form elements
//***************************************************************************

//---------------------------------------------------------------------------
void select_data(QComboBox* combo, const QVariant& data)
{
    int index = combo->findData(data);
    combo->setCurrentIndex(index < 0 ? 0 : index);
}

//---------------------------------------------------------------------------
void fill_policy_combo(QComboBox* combo, MainWindow* mainwindow, const QVariant& selected)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(tr("No policy"), -1);

    std::vector<PolicyNode> policies;
    QString err;
    if (load_policies(mainwindow, policies, err) < 0)
        mainwindow->set_msg_to_status_bar(err);

    for (int system = 0; system < 2; ++system)
    {
        bool first = true;
        for (size_t i = 0; i < policies.size(); ++i)
        {
            if (policies[i].is_system != (system == 1))
                continue;
            if (first)
                combo->insertSeparator(combo->count());
            first = false;
            combo->addItem(policies[i].name.isEmpty() ? tr("(no name)") : policies[i].name, policies[i].id);
            combo->setItemData(combo->count() - 1, policies[i].description, Qt::ToolTipRole);
        }
    }
    select_data(combo, selected);
}

//---------------------------------------------------------------------------
QString display_name(const QString& path)
{
    QString name = QFileInfo(path).completeBaseName();
    if (path.startsWith(":/displays") && name.startsWith("MediaConch"))
        name.remove(0, 10);
    return name;
}

//---------------------------------------------------------------------------
int find_display(MainWindow* mainwindow, const QString& path)
{
    const std::vector<QString>& displays = mainwindow->get_displays();
    for (size_t i = 0; i < displays.size(); ++i)
        if (displays[i] == path)
            return (int)i;
    return -1;
}

//---------------------------------------------------------------------------
void fill_display_combo(QComboBox* combo, MainWindow* mainwindow, const QVariant& selected)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    const std::vector<QString>& displays = mainwindow->get_displays();
    for (size_t i = 0; i < displays.size(); ++i)
        combo->addItem(display_name(displays[i]), (int)i);
    select_data(combo, selected);
}

//---------------------------------------------------------------------------
void fill_verbosity_combo(QComboBox* combo, const QVariant& selected)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(tr("0 (least verbose)"), 0);
    for (int i = 1; i < 5; ++i)
        combo->addItem(QString::number(i), i);
    combo->addItem(tr("5 (most verbose)"), 5);
    select_data(combo, selected);
}

//---------------------------------------------------------------------------
void fill_parsespeed_combo(QComboBox* combo, const QVariant& selected)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    combo->addItem(tr("Fastest (0)"), "0");
    combo->addItem(tr("Fast (0.3)"), "0.3");
    combo->addItem(tr("Normal (0.5)"), "0.5");
    combo->addItem(tr("Slow (0.7)"), "0.7");
    combo->addItem(tr("Full file (1)"), "1");
    combo->setToolTip(tr("Share of the file which is parsed. \"Full file\" is the most complete analysis, "
                         "and may be long with big files."));
    select_data(combo, selected);
}

//***************************************************************************
// Reports
//***************************************************************************

//---------------------------------------------------------------------------
bool report_is_html(const QString& report)
{
    static const QRegularExpression reg("^\\s*(<!DOCTYPE\\s+html|<html[\\s>])", QRegularExpression::CaseInsensitiveOption);
    return reg.match(report).hasMatch();
}

//---------------------------------------------------------------------------
bool report_is_xml(const QString& report)
{
    return report.left(1024).contains("<?xml ", Qt::CaseInsensitive);
}

//---------------------------------------------------------------------------
bool report_is_json(const QString& report)
{
    const QString trimmed = report.trimmed();
    return trimmed.startsWith('{') && trimmed.endsWith('}');
}

//---------------------------------------------------------------------------
void save_report(MainWindow* mainwindow, const QString& report, long file_id, const QString& report_name)
{
    if (report.isEmpty())
    {
        QMessageBox::warning(mainwindow, tr("Save report"), tr("The report is empty."));
        return;
    }

    QString extension = "txt";
    if (report_is_html(report))
        extension = "html";
    else if (report_is_xml(report))
        extension = "xml";
    else if (report_is_json(report))
        extension = "json";

    QString name = QFileInfo(to_qstring(mainwindow->get_filename_from_registered_file_id(file_id))).fileName();
    name.replace(QRegularExpression("[/\\\\:*?\"<>|]"), "_");
    QDir dir(to_qstring(mainwindow->select_correct_save_report_path()));
    QString path = QFileDialog::getSaveFileName(mainwindow, tr("Save report"),
                                                dir.absoluteFilePath(name + "_" + report_name + "." + extension));
    if (path.isEmpty())
        return;

    mainwindow->set_last_save_report_path(to_string(QFileInfo(path).absolutePath()));

    // Normalize line endings, the text mode provides the ones of the platform
    QByteArray content = QString(report).replace("\r\n", "\n").toUtf8();
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)
     || file.write(content) != content.size() || !file.flush())
    {
        QMessageBox::critical(mainwindow, tr("Save report"),
                              tr("Unable to write %1: %2").arg(QDir::toNativeSeparators(path), file.errorString()));
        return;
    }
    mainwindow->set_msg_to_status_bar(tr("Report saved in %1").arg(QDir::toNativeSeparators(path)));
}

}
