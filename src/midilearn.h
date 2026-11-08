// SPDX-License-Identifier: MIT
#pragma once
#include <QObject>
#include <QMap>
#include <QString>

class MidiLearn : public QObject {
    Q_OBJECT
public:
    explicit MidiLearn(QObject *parent=nullptr);
    // control id -> CC number
    void setMapping(const QString &controlId, int cc);
    int mapping(const QString &controlId) const;
    QMap<QString,int> mappings() const;
    void load(); void save();
    bool isLearning() const { return !m_learning.isEmpty(); }
    void beginLearn(const QString &controlId);
    void cancelLearn();
    bool feedController(int cc, int value, QString *outControl=nullptr, int *outValue=nullptr);
signals:
    void learned(const QString &controlId, int cc);
private:
    QMap<QString,int> m_map;
    QString m_learning;
public:
    static QStringList controlIds();
    static QString controlLabel(const QString &id);
};
