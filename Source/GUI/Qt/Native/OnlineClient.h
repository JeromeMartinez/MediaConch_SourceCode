/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//
// Client of the MediaConchOnline API
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

#ifndef ONLINECLIENT_H
#define ONLINECLIENT_H

#include <QByteArray>
#include <QJsonDocument>
#include <QObject>
#include <QString>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;
class QWidget;

namespace MediaConch {

class MainWindow;

class OnlineClient : public QObject
{
    Q_OBJECT

public:
    // "err" is empty if the request is successful
    typedef std::function<void(const QByteArray& content, const QString& err)> Callback;

    explicit OnlineClient(MainWindow* mainwindow);

    bool            is_logged() const;
    void            log_out();
    // Ask for the login if needed, then call "next" if the user is logged
    void            with_login(QWidget* parent, const std::function<void()>& next);

    void            get_public_policies(const Callback& callback);
    void            get_public_policy(const QString& id, const QString& user, const Callback& callback);
    void            unpublish_policy(const QString& id, const Callback& callback);
    void            get_my_policies(const Callback& callback);
    void            get_my_policy(const QString& id, const Callback& callback);
    void            send_policy(const QByteArray& xml, bool is_public, const Callback& callback);

Q_SIGNALS:
    void            login_changed();

private:
    void            log_in(const QString& user, const QString& password, const Callback& callback);
    QNetworkRequest request(const QString& path, bool is_protected) const;
    void            handle(QNetworkReply* reply, const Callback& callback);

    MainWindow*     mainwindow;
    QNetworkAccessManager* network;
};

}

#endif // ONLINECLIENT_H
