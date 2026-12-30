/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Look of the native GUI: colors and icons of the MediaConch web pages, or
// nothing more than the style of the system if the user prefers it
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef THEME_H
#define THEME_H

#include <QColor>
#include <QIcon>
#include <QStyle>

class QAbstractButton;
class QWidget;

namespace MediaConch {

// Characters of the Glyphicons font
enum Glyph
{
    GLYPH_PLUS        = 0x002b,
    GLYPH_REMOVE      = 0xe014,
    GLYPH_TRASH       = 0xe020,
    GLYPH_FILE        = 0xe022,
    GLYPH_REPEAT      = 0xe030,
    GLYPH_REFRESH     = 0xe031,
    GLYPH_LIST        = 0xe032,
    GLYPH_FOLDER      = 0xe118,
    GLYPH_GLOBE       = 0xe135,
    GLYPH_OK          = 0xe013,
    GLYPH_NEW_WINDOW  = 0xe164,
    GLYPH_IMPORT      = 0xe169,
    GLYPH_EXPORT      = 0xe170,
    GLYPH_SAVE        = 0xe172,
};

// To be called once, before the creation of the widgets
void   apply_theme();

// The choice of the user, a change is applied at the next start
bool   use_system_theme();
void   set_use_system_theme(bool value);

// Following functions do nothing more than the fallback if the style of the system is used
bool   has_theme();
QIcon  theme_icon(Glyph glyph);
QIcon  theme_icon(Glyph glyph, QStyle::StandardPixmap fallback);
QColor state_background(int state);
void   set_card(QWidget* widget);    // Frame around a part of a page
void   set_primary(QAbstractButton* button, Glyph glyph); // Main action of a page

}

#endif // THEME_H
