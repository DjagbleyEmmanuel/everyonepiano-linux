// SPDX-License-Identifier: MIT
// LLM score generation for EveryonePiano Linux.
// Any OpenAI-compatible endpoint works: LM Studio, llama.cpp server, Ollama,
// Groq, OpenAI, etc. The system prompt is locked so the model always knows it
// is writing a playable 88-key EveryonePiano .eop score and cannot deviate.
#pragma once

#include "eop.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

class QNetworkReply;

// Context the app injects so the AI knows the program it serves.
struct AiContext {
    QString instrumentName = QStringLiteral("Concert Grand (built-in piano)");
    int program = -1;
    int preset = 0;
    double tuningHz = 440.0;
    QString scaleId;
    QString scaleName;
    int tempoBpm = 96;
    double durationSec = 20.0;
};

class LlmClient : public QObject {
    Q_OBJECT
public:
    explicit LlmClient(QObject *parent = nullptr);

    void setEndpoint(const QString &url);
    void setModel(const QString &model);
    void setApiKey(const QString &key);
    void setTemperature(double t);
    void setMaxTokens(int n);

    QString endpoint() const { return m_endpoint; }
    QString model() const { return m_model; }
    QString apiKey() const { return m_apiKey; }

    // Non-blocking: emits generatedSong or error.
    void generate(const QString &userPrompt, const AiContext &ctx);

    // One-click health check: GET /v1/models on the same host as the chat endpoint.
    // Emits connectionResult(true/false, detail).
    void testConnection();

    // Derive the /v1/models URL from any chat-completions endpoint
    // (LM Studio, llama.cpp, Ollama, OpenAI all expose /v1/models).
    static QString modelsUrlFor(const QString &chatEndpoint);

    // Offline fallback when no LLM is connected — a pleasant, scale-aware
    // progression that always produces a playable song.
    static eop::Song demoSong(const QString &userPrompt, const AiContext &ctx);

signals:
    void busyChanged(bool busy);
    void progress(const QString &text);
    void generatedSong(const eop::Song &song, const QString &rawJson);
    void error(const QString &message);
    void connectionResult(bool ok, const QString &detail);

private slots:
    void onFinished(QNetworkReply *reply);
    void onStreamReady();
    void onIdleTimeout();
    void onTestFinished();

private:
    QString buildSystemPrompt(const AiContext &ctx) const;
    void postChat(const QString &system, const QString &user);
    QNetworkReply *m_testReply = nullptr;
    QByteArray m_streamBuffer;
    QString m_streamText;
    class QTimer *m_idleTimer = nullptr;
    class QTimer *m_chatTimer = nullptr;
    class QTimer *m_testTimer = nullptr;
    bool m_timedOut = false;
    bool m_truncated = false;
    QString m_timeoutReason;

    QNetworkAccessManager *m_nam = nullptr;
    QNetworkReply *m_reply = nullptr;
    QString m_endpoint;
    QString m_model;
    QString m_apiKey;
    double m_temperature = 0.7;
    int m_maxTokens = 4096;
    AiContext m_ctx;
    QString m_userPrompt;
    bool m_busy = false;
};

// Parse the strict JSON the model must return. Returns ok=false + error.
bool parseAiJson(const QString &text, eop::Song *out, QString *error = nullptr);

// Load/save connection settings (endpoint/model/key/temperature).
void saveAiSettings(const QString &endpoint, const QString &model,
                    const QString &apiKey, double temperature);
void loadAiSettings(QString *endpoint, QString *model, QString *apiKey, double *temperature);
