/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "Theme.h"
#include "NativeCommon.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QIconEngine>
#include <QLayout>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QProxyStyle>
#include <QSettings>
#include <QStyleOptionButton>
#include <QVariant>
#include <QWidget>

namespace MediaConch {

//***************************************************************************
// Colors
//***************************************************************************

namespace {

struct Theme_Color
{
    const char* name; // In the style sheet, with "@" as prefix
    const char* light;
    const char* dark;
};

const Theme_Color colors[] =
{
    {"window",         "#f2f5f8", "#1e242a"},
    {"card",           "#ffffff", "#272e35"},
    {"base",           "#ffffff", "#20262c"},
    {"text",           "#333333", "#e4e7ea"},
    {"muted",          "#6b7278", "#9aa4ad"},
    {"border",         "#c6ccd2", "#4b5660"},
    {"line",           "#dde2e7", "#3a434c"},
    {"button",         "#ffffff", "#323b44"},
    {"button_hover",   "#e8edf2", "#3d4852"},
    {"accent",         "#3472a1", "#5b9fd0"},
    {"selection",      "#cde3f4", "#2f546e"},
    {"primary",        "#f0ad4e", "#f0ad4e"},
    {"primary_hover",  "#ec971f", "#f5c277"},
    {"primary_border", "#d58512", "#f0ad4e"},
    {"primary_text",   "#222222", "#222222"},
    {"pass",           "#dff0d8", "#25452d"},
    {"info",           "#d9edf7", "#23465b"},
    {"warning",        "#fcf0cf", "#53431d"},
    {"fail",           "#f2dede", "#582c2f"},
};
const size_t colors_size = sizeof(colors) / sizeof(*colors);

bool active = false;
bool dark = false;
QString glyph_family;

//---------------------------------------------------------------------------
QColor color(const char* name)
{
    for (size_t i = 0; i < colors_size; ++i)
        if (!qstrcmp(colors[i].name, name))
            return QColor(QString(dark ? colors[i].dark : colors[i].light));
    return QColor();
}

//***************************************************************************
// Icons
//***************************************************************************

// Drawn from a font, so it is sharp whatever is the scale of the screen
class GlyphEngine : public QIconEngine
{
public:
    explicit GlyphEngine(Glyph g, bool p = false) : glyph(g), is_primary(p) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override
    {
        QFont font(glyph_family);
        font.setPixelSize(qMax(1, rect.height() * 7 / 8));
        painter->save();
        painter->setFont(font);
        if (is_primary && mode != QIcon::Disabled)
            painter->setPen(color("primary_text"));
        else
            painter->setPen(QApplication::palette().color(mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active, QPalette::ButtonText));
        painter->drawText(rect, Qt::AlignCenter, QString(QChar((ushort)glyph)));
        painter->restore();
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return result;
    }

    QIconEngine* clone() const override { return new GlyphEngine(glyph, is_primary); }

private:
    Glyph glyph;
    bool  is_primary;
};

//***************************************************************************
// Style
//***************************************************************************

// Fusion, because the other styles do not follow the colors
class Theme_Style : public QProxyStyle
{
public:
    Theme_Style() : QProxyStyle("Fusion") {}

    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* data) const override
    {
        if (hint == SH_ItemView_ScrollMode)
            return QAbstractItemView::ScrollPerPixel; // As in the web pages
        return QProxyStyle::styleHint(hint, option, widget, data);
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override
    {
        const QStyleOptionButton* button = qstyleoption_cast<const QStyleOptionButton*>(option);
        if (!dark || !button || (element != PE_IndicatorCheckBox && element != PE_IndicatorRadioButton))
        {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }

        // The outline is darker than the window, so not visible in dark mode
        QStyleOptionButton copy(*button);
        copy.palette.setColor(QPalette::Window, color("muted"));
        QProxyStyle::drawPrimitive(element, &copy, painter, widget);
    }
};

}

//***************************************************************************
// Theme
//***************************************************************************

//---------------------------------------------------------------------------
void apply_theme()
{
    if (use_system_theme())
        return;

    QFile file(":/native/style.qss");
    if (!file.open(QIODevice::ReadOnly))
        return;

    // The system may be in dark mode
    const QPalette system = QApplication::palette();
    dark = system.color(QPalette::Window).lightness() < system.color(QPalette::WindowText).lightness();
    active = true;

    int font = QFontDatabase::addApplicationFont(":/native/glyphicons.ttf");
    const QStringList families = QFontDatabase::applicationFontFamilies(font);
    if (!families.isEmpty())
        glyph_family = families.first();

    QPalette palette(color("button"), color("window"));
    palette.setColor(QPalette::Window, color("window"));
    palette.setColor(QPalette::Base, color("base"));
    palette.setColor(QPalette::AlternateBase, color("window"));
    const QPalette::ColorRole texts[] = {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText, QPalette::ToolTipText};
    for (size_t i = 0; i < sizeof(texts) / sizeof(*texts); ++i)
    {
        palette.setColor(texts[i], color("text"));
        palette.setColor(QPalette::Disabled, texts[i], color(dark ? "muted" : "border").darker(dark ? 130 : 120));
    }
    palette.setColor(QPalette::PlaceholderText, color("muted"));
    palette.setColor(QPalette::ToolTipBase, color("card"));
    palette.setColor(QPalette::Highlight, color("selection"));
    palette.setColor(QPalette::Link, color("accent"));
    palette.setColor(QPalette::LinkVisited, color("accent"));

    QString sheet = QString::fromUtf8(file.readAll());
    // Longest names first, "@primary" is also the start of "@primary_text"
    for (int length = 20; length; --length)
        for (size_t i = 0; i < colors_size; ++i)
            if ((int)qstrlen(colors[i].name) == length)
                sheet.replace("@" + QString(colors[i].name), dark ? colors[i].dark : colors[i].light);

    QApplication::setStyle(new Theme_Style);
    QApplication::setPalette(palette);
    qApp->setStyleSheet(sheet);
}

//---------------------------------------------------------------------------
bool use_system_theme()
{
    return QSettings("MediaArea", "MediaConch").value("system_theme").toBool();
}

//---------------------------------------------------------------------------
void set_use_system_theme(bool value)
{
    QSettings("MediaArea", "MediaConch").setValue("system_theme", value);
}

//---------------------------------------------------------------------------
bool has_theme()
{
    return active;
}

//---------------------------------------------------------------------------
QIcon theme_icon(Glyph glyph)
{
    return glyph_family.isEmpty() ? QIcon() : QIcon(new GlyphEngine(glyph));
}

//---------------------------------------------------------------------------
QIcon theme_icon(Glyph glyph, QStyle::StandardPixmap fallback)
{
    return glyph_family.isEmpty() ? QApplication::style()->standardIcon(fallback) : theme_icon(glyph);
}

//---------------------------------------------------------------------------
QColor state_background(int state)
{
    if (!active)
        return QColor();
    switch (state)
    {
        case STATE_PASS:    return color("pass");
        case STATE_INFO:    return color("info");
        case STATE_WARNING: return color("warning");
        case STATE_FAIL:    return color("fail");
        default:            return QColor();
    }
}

//---------------------------------------------------------------------------
void set_card(QWidget* widget)
{
    if (!active)
        return;
    widget->setProperty("card", true);
    widget->setAttribute(Qt::WA_StyledBackground);
    if (widget->layout())
        widget->layout()->setContentsMargins(12, 10, 12, 12);
}

//---------------------------------------------------------------------------
void set_primary(QAbstractButton* button, Glyph glyph)
{
    if (!active)
        return;
    button->setProperty("primary", true);
    if (!glyph_family.isEmpty())
        button->setIcon(QIcon(new GlyphEngine(glyph, true)));
}

}
