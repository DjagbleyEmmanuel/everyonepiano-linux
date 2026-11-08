// SPDX-License-Identifier: MIT
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QString>

class UpdateChecker : public QObject {
    Q_OBJECT
public:
    explicit UpdateChecker(QObject *parent=nullptr);
    static bool enabled();
    static void setEnabled(bool on);
    void checkForUpdates();
signals:
    void updateAvailable(const QString &version, const QString &url);
    void upToDate();
private slots:
    void onFinished();
private:
    QNetworkAccessManager *m_nam=nullptr;
    QString m_current;
};
