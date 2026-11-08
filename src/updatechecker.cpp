// SPDX-License-Identifier: MIT
#include "updatechecker.h"
#include "version.h"
#include <QSettings>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QVersionNumber>

UpdateChecker::UpdateChecker(QObject *parent):QObject(parent), m_nam(new QNetworkAccessManager(this)){
    m_current = QString::fromLatin1(app::kVersion);
    connect(m_nam, &QNetworkAccessManager::finished, this, &UpdateChecker::onFinished);
}
bool UpdateChecker::enabled(){ return QSettings().value("updates/check", true).toBool(); }
void UpdateChecker::setEnabled(bool on){ QSettings().setValue("updates/check", on); }
void UpdateChecker::checkForUpdates(){
    if(!enabled()) return;
    QUrl url(QStringLiteral("https://api.github.com/repos/DjagbleyEmmanuel/everyonepiano-linux/releases/latest"));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("EveryonePianoLinux/%1").arg(m_current));
    QNetworkReply *r = m_nam->get(req);
    r->setProperty("isUpdateCheck", true);
}
void UpdateChecker::onFinished(){
    auto *reply = qobject_cast<QNetworkReply*>(sender());
    if(!reply) return;
    QByteArray data = reply->readAll();
    reply->deleteLater();
    if(reply->error()!=QNetworkReply::NoError) return;
    auto doc = QJsonDocument::fromJson(data);
    QString tag = doc.object().value("tag_name").toString();
    QString url = doc.object().value("html_url").toString();
    if(tag.isEmpty()) return;
    QString ver = tag.startsWith('v')? tag.mid(1): tag;
    if(ver != m_current && QVersionNumber::fromString(ver) > QVersionNumber::fromString(m_current))
        emit updateAvailable(ver, url);
    else emit upToDate();
}
