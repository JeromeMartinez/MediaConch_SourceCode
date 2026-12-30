/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "mainwindow.h"
#if defined(WEB_MACHINE_NONE)
#include "Native/Theme.h"
#endif
#include <QApplication>

//#include <QtCore/QtPlugin>
//#if defined(_WIN32) && QT_VERSION >= 0x00050000 //Qt5
    //Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
//#endif

#ifdef __MACOSX__
    #include <ApplicationServices/ApplicationServices.h>
#endif //__MACOSX__

int main(int argc, char *argv[])
{
#if QT_VERSION >= 0x050700 && !defined(WEB_MACHINE_NONE)
    char disable_security[] = "--disable-web-security"; //Fonts are not loaded if this is not set

    char **old_argv = argv;
    argv = new char*[argc + 2]; 
    memcpy(argv, old_argv, argc * sizeof(char*));
    argv[argc] = disable_security;
    argc++;
    argv[argc] = NULL;
#endif

#if defined(WEB_MACHINE_NONE) && QT_VERSION < 0x060000
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication a(argc, argv);
    a.setApplicationName("MediaConch");
#if defined(WEB_MACHINE_NONE)
    MediaConch::apply_theme();
#endif
    MediaConch::MainWindow w;
    w.show();
#if defined(WEB_MACHINE_NONE)
    w.open_paths(a.arguments().mid(1)); // e.g. "Open with" of the file manager
#endif
    int ret = a.exec();

#if QT_VERSION >= 0x050700 && !defined(WEB_MACHINE_NONE)
    delete [] argv;
#endif

    return ret;
}
