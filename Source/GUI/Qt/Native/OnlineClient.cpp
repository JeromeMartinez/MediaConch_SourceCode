/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "OnlineClient.h"
#include "NativeCommon.h"
#include "GUI/Qt/mainwindow.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPushButton>
#include <QUrl>

// Can be defined at build time, for using another server
#ifndef MEDIACONCHONLINE_URL
    #define MEDIACONCHONLINE_URL "https://mediaarea.net/MediaConchOnline/"
#endif

namespace MediaConch {

//---------------------------------------------------------------------------
OnlineClient::OnlineClient(MainWindow* m) : QObject(m), mainwindow(m)
{
    network = new QNetworkAccessManager(this);
}

//---------------------------------------------------------------------------
bool OnlineClient::is_logged() const
{
    return !mainwindow->get_settings().get_mco_token().empty();
}

//---------------------------------------------------------------------------
void OnlineClient::log_out()
{
    mainwindow->get_settings().change_mco_token("");
    Q_EMIT login_changed();
}

//---------------------------------------------------------------------------
QNetworkRequest OnlineClient::request(const QString& path, bool is_protected) const
{
    QNetworkRequest req(QUrl(QString(MEDIACONCHONLINE_URL) + "api/" + (is_protected ? "protected" : "public") + "/v1/" + path));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
#if QT_VERSION >= 0x050F00
    req.setTransferTimeout(30000);
#endif
    if (is_protected)
        req.setRawHeader("X-apiKey", QByteArray(mainwindow->get_settings().get_mco_token().c_str()));
    return req;
}

//---------------------------------------------------------------------------
void OnlineClient::handle(QNetworkReply* reply, const Callback& callback)
{
    connect(reply, &QNetworkReply::finished, this, [this, reply, callback]()
    {
        const QByteArray content = reply->readAll();
        QString err;
        if (reply->error() != QNetworkReply::NoError)
        {
            // Message from the server, if any
            err = QJsonDocument::fromJson(content).object().value("message").toString();
            if (err.isEmpty())
                err = reply->errorString();

            // The key is no more valid, a new login is needed
            if (reply->request().hasRawHeader("X-apiKey")
             && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 401)
                log_out();
        }
        reply->deleteLater();
        callback(content, err);
    });
}

//---------------------------------------------------------------------------
static QByteArray form_data(const QList<QPair<QString, QString> >& fields)
{
    // QUrlQuery does not encode "+", which means space in a form
    QByteArray data;
    for (int i = 0; i < fields.size(); ++i)
    {
        if (i)
            data += '&';
        data += QUrl::toPercentEncoding(fields[i].first) + '=' + QUrl::toPercentEncoding(fields[i].second);
    }
    return data;
}

//---------------------------------------------------------------------------
void OnlineClient::log_in(const QString& user, const QString& password, const Callback& callback)
{
    std::string version;
    mainwindow->get_version(version);
    QList<QPair<QString, QString> > fields;
    fields << qMakePair(QString("username"), user) << qMakePair(QString("password"), password)
           << qMakePair(QString("app"), QString("mc-gui")) << qMakePair(QString("version"), to_qstring(version));

    QNetworkRequest req = request("login/ckeck", false); // Typo is in the API
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    handle(network->post(req, form_data(fields)), callback);
}

//---------------------------------------------------------------------------
void OnlineClient::with_login(QWidget* parent, const std::function<void()>& next)
{
    if (is_logged())
    {
        next();
        return;
    }

    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Log in to MediaConchOnline"));
    QLineEdit* user = new QLineEdit;
    QLineEdit* password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    QLabel* message = new QLabel;
    message->setWordWrap(true);
    message->setTextFormat(Qt::PlainText);
    QLabel* help = new QLabel("<a href=\"" MEDIACONCHONLINE_URL "\">" + tr("Create an account or recover a password") + "</a>");
    help->setOpenExternalLinks(true);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Log in"));
    QFormLayout* layout = new QFormLayout(&dialog);
    layout->addRow(tr("&User name:"), user);
    layout->addRow(tr("&Password:"), password);
    layout->addRow(help);
    layout->addRow(message);
    layout->addRow(buttons);

    QPointer<QDialog> alive(&dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]()
    {
        if (user->text().isEmpty() || password->text().isEmpty())
        {
            message->setText(tr("Fill the user name and the password."));
            return;
        }
        buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        message->setText(tr("Connection..."));
        log_in(user->text(), password->text(), [this, alive, message, buttons](const QByteArray& content, const QString& err)
        {
            const QString key = err.isEmpty() ? QJsonDocument::fromJson(content).object().value("key").toString() : QString();
            if (!alive) // Canceled
                return;
            if (key.isEmpty())
            {
                message->setText(tr("Login failed: %1").arg(err.isEmpty() ? tr("unexpected answer from the server") : err));
                buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
                return;
            }
            mainwindow->get_settings().change_mco_token(to_string(key));
            Q_EMIT login_changed();
            alive->accept();
        });
    });
    if (dialog.exec() == QDialog::Accepted)
        next();
}

//---------------------------------------------------------------------------
void OnlineClient::get_public_policies(const Callback& callback)
{
    // If logged, the server indicates the policies of the user
    handle(network->get(request("publicpolicies/list", is_logged())), callback);
}

//---------------------------------------------------------------------------
void OnlineClient::get_public_policy(const QString& id, const QString& user, const Callback& callback)
{
    handle(network->get(request("publicpolicies/policy/export/" + id + "/" + user, false)), callback);
}

//---------------------------------------------------------------------------
void OnlineClient::unpublish_policy(const QString& id, const Callback& callback)
{
    handle(network->put(request("publicpolicies/unpublish/" + id, true), QByteArray()), callback);
}

//---------------------------------------------------------------------------
void OnlineClient::get_my_policies(const Callback& callback)
{
    handle(network->get(request("userpolicies/list", true)), callback);
}

//---------------------------------------------------------------------------
void OnlineClient::get_my_policy(const QString& id, const Callback& callback)
{
    handle(network->get(request("userpolicies/policy/" + id, true)), callback);
}

//---------------------------------------------------------------------------
void OnlineClient::send_policy(const QByteArray& xml, bool is_public, const Callback& callback)
{
    QList<QPair<QString, QString> > fields;
    fields << qMakePair(QString("xml"), QString::fromUtf8(xml))
           << qMakePair(QString("visibility"), QString(is_public ? "public" : "private"));
    QNetworkRequest req = request("policies/import", true);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    handle(network->post(req, form_data(fields)), callback);
}

}
