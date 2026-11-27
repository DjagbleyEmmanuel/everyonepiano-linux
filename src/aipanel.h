// SPDX-License-Identifier: MIT
#pragma once
#include "eop.h"
#include <QDialog>

class KnobWidget;
class AiPanel : public QDialog {
    Q_OBJECT
public:
    explicit AiPanel(QWidget *parent = nullptr);
    void setContext(const QString &instrument, double tuningHz, const QString &scaleName, int tempoBpm);
signals:
    void playRequested(const eop::Song &song);
    void saveRequested(const eop::Song &song);
private slots:
    void onGenerate();
    void onRegenerate();
    void onPlay();
    void onSave();
    void onDemo();
private:
    void applyPreset(int index);
    void updateDurationLabel();
    QString normalizedEndpoint(const QString &raw) const;
    void saveConnectionSettings();
    void loadConnectionSettings();
    class LlmClient *m_client = nullptr;
    eop::Song m_song;
    QString m_rawJson;
    int m_regenCount = 0;

    class QComboBox *m_preset = nullptr;
    class QLineEdit *m_endpoint = nullptr;
    class QLineEdit *m_model = nullptr;
    class QLineEdit *m_apiKey = nullptr;
    class QCheckBox *m_showKey = nullptr;
    class QSlider *m_temp = nullptr;
    class QLabel *m_tempLabel = nullptr;
    class QTextEdit *m_prompt = nullptr;
    class QTextEdit *m_preview = nullptr;
    class QLabel *m_status = nullptr;
    class QLabel *m_ctxLabel = nullptr;
    class KnobWidget *m_duration = nullptr;
    class KnobWidget *m_tempo = nullptr;
    class QSpinBox *m_customLen = nullptr;
    class QSpinBox *m_maxTokens = nullptr;
    class QLabel *m_durationHint = nullptr;
    class QPushButton *m_genBtn = nullptr;
    class QPushButton *m_regenBtn = nullptr;
    class QPushButton *m_playBtn = nullptr;
    class QPushButton *m_saveBtn = nullptr;
    class QPushButton *m_testBtn = nullptr;
    class QLabel *m_dot = nullptr;
    QString m_instrument, m_scaleName; double m_tuning=440; int m_tempoBpm=120;
};
