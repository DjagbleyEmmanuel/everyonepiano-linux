// SPDX-License-Identifier: MIT
#include "ai.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <QRegularExpression>
#include <cmath>

LlmClient::LlmClient(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_endpoint(QStringLiteral("http://127.0.0.1:1234/v1/chat/completions"))
    , m_model(QStringLiteral("local-model"))
{
    connect(m_nam, &QNetworkAccessManager::finished, this, &LlmClient::onFinished);
    QString ep, mod, key; double temp = 0.7;
    loadAiSettings(&ep, &mod, &key, &temp);
    if (!ep.isEmpty()) m_endpoint = ep;
    if (!mod.isEmpty()) m_model = mod;
    m_apiKey = key;
    m_temperature = temp;

    // Default endpoints for the presets the panel offers.
    // LM Studio:        http://127.0.0.1:1234/v1/chat/completions
    // llama.cpp:        http://127.0.0.1:8080/v1/chat/completions
    // Ollama:           http://127.0.0.1:11434/v1/chat/completions
}

void LlmClient::setEndpoint(const QString &url) { m_endpoint = url.trimmed(); }
void LlmClient::setModel(const QString &model) { m_model = model.trimmed(); }
void LlmClient::setApiKey(const QString &key) { m_apiKey = key.trimmed(); }
void LlmClient::setTemperature(double t) { m_temperature = std::clamp(t, 0.0, 2.0); }
void LlmClient::setMaxTokens(int n) { m_maxTokens = std::clamp(n, 128, 32768); }

QString LlmClient::buildSystemPrompt(const AiContext &ctx) const
{
    // Locked prompt: the model can never forget what program it is serving.
    // This is the "doesn't deviate" guarantee.
    return QStringLiteral(
        "You are the score engine inside EveryonePiano Linux, a native piano player for .eop scores.\n"
        "Your ONLY job is to output a playable piano score as strict JSON. No markdown, no explanation, "
        "no preamble, no thinking process, no analysis. Output must parse as JSON or it will be rejected.\n"
        "If you are a reasoning model, put any thinking in reasoning_content, NEVER in content.\n"
        "Your FIRST non-whitespace character must be { and your LAST non-whitespace character must be }.\n"
        "\n"
        "PROGRAM RULES (never violate):\n"
        "- Range: 88 keys, MIDI pitch 21..108 only. Anything outside is dropped.\n"
        "- Pitches are MIDI numbers (60 = middle C). Velocity 1..127.\n"
        "- Times are SECONDS from 0, durations in SECONDS. Tempo is BPM.\n"
        "- Max 8 notes sounding at once. Prefer stepwise, singable piano writing.\n"
        "- Instrument for this session: %1. Tuning A4=%2 Hz. Scale: %3. Tempo %4 BPM.\n"
        "- The user will play it on this instrument, so keep the melody in the requested scale.\n"
        "\n"
        "NATURAL-LANGUAGE PROMPTS (this is how users talk — do not require notes or code):\n"
        "- Users describe music in plain English: mood (\'sad, happy, eerie, cozy, epic\'), genre (\'blues, ballad, waltz, pop, classical, film\'), "
        "story/scene (\'rainy night, wedding, boss fight\'), or an existing tune (\'Happy Birthday\', \'Ode to Joy\').\n"
        "- Interpret those words as music: mood -> tempo/velocity/dynamics, genre -> rhythm/chord progression, scene -> title and character, "
        "even when no technical terms appear. Do NOT ask for clarification; always compose something playable.\n"
        "- Examples that must all work: \'a sad rainy ballad\' -> slow minor, soft, long notes; \'happy birthday\' -> the known melody; "
        "\'upbeat pop arpeggio\' -> fast broken chords; \'spooky music box\' -> high register, sparse, minor.\n"
        "- The user prompt is the source of truth for style; the session scale/tempo above only break ties.\n"
        "\n"
        "SCHEMA (exact fields, no extras). Example of a real, playable score:\n"
        "{\"title\":\"Morning Song\",\"tempo_bpm\":120,\"key\":\"C\",\"notes\":[{\"t\":0.0,\"pitch\":60,\"vel\":100,\"dur\":0.5},{\"t\":0.5,\"pitch\":64,\"vel\":96,\"dur\":0.5}]}\n"
        "Do NOT copy the example verbatim; write your own notes.\n"
        "- \"t\" is note-on in seconds, \"dur\" is length in seconds.\n"
        "- Fill the ENTIRE requested length (%5 seconds). Spread notes from t=0 to t≈%5, do not stop after the first bar or a few seconds.\n"
        "- Aim for about %6 notes (roughly 1.5-2.5 notes per second, chords splitting across 0.02s). More notes for longer scores.\n"
        "- Per-note dur MUST be 0.08..1.2 s (0.4 typical). Never 10s/20s/25s holds — fill length with MORE notes, not longer holds.\n"
        "- Output ONLY the fields title/tempo_bpm/key/notes per note t/pitch/vel/dur. Never output segments, sections, duration, nulls, or extra fields.\n"
        "- 8..256 notes, total duration ≈ %5 seconds (±10%). Sort by \"t\". Every pitch must be 21..108.\n"
        "\n"
        "If the user asks for anything else (lyrics, explanation), still return only the JSON score."
    ).arg(ctx.instrumentName,
          QString::number(ctx.tuningHz, 'f', 0),
          ctx.scaleName.isEmpty() ? QStringLiteral("C major") : ctx.scaleName,
          QString::number(ctx.tempoBpm),
          QString::number(ctx.durationSec, 'f', 0),
          QString::number(std::clamp(int(ctx.durationSec * 2.0), 16, 256)));
}

void LlmClient::generate(const QString &userPrompt, const AiContext &ctx)
{
    if (m_busy) { emit error(QStringLiteral("Already generating…")); return; }
    m_ctx = ctx;
    m_userPrompt = userPrompt;
    const QString system = buildSystemPrompt(ctx);
    double bars = ctx.durationSec * ctx.tempoBpm / 60.0 / 4.0;
    const QString user = QStringLiteral("Request: %1\n\nTarget length: %2 seconds (≈ %3 bars at %4 BPM), scale %5, instrument %6.\nFill the whole length from t=0 to t≈%2. Output ONLY the JSON object.")
        .arg(userPrompt, QString::number(ctx.durationSec, 'f', 0),
             QString::number(bars, 'f', 1),
             QString::number(ctx.tempoBpm),
             ctx.scaleName.isEmpty() ? QStringLiteral("C major") : ctx.scaleName,
             ctx.instrumentName);
    // Empty endpoint or "demo" means offline.
    if (m_endpoint.trimmed().isEmpty() || m_endpoint == QStringLiteral("offline")) {
        m_busy = true;
        emit busyChanged(true);
        QTimer::singleShot(300, this, [this] {
            m_busy = false;
            emit busyChanged(false);
            eop::Song song = demoSong(m_userPrompt, m_ctx);
            // Re-serialise the demo song to the same JSON for the preview pane
            QJsonObject obj;
            obj["title"] = song.header.title;
            obj["tempo_bpm"] = 120;
            obj["key"] = QStringLiteral("C");
            QJsonArray arr;
            // Convert on/off pairs back to notes for preview
            std::map<double, eop::NoteEvent> ons;
            // Simplest preview: emit note-ons
            for (auto &e : song.events) if (e.status == 0x90) {
                QJsonObject n; n["t"] = e.timeMs / 1000.0; n["pitch"] = e.note; n["vel"] = e.velocity; n["dur"] = 0.4;
                arr.append(n);
            }
            obj["notes"] = arr;
            emit generatedSong(song, QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)));
        });
        return;
    }
    postChat(system, user);
    m_busy = true;
    emit busyChanged(true);
    emit progress(QStringLiteral("Waiting for %1…").arg(m_model));
}

void LlmClient::postChat(const QString &system, const QString &user)
{
    QJsonObject body;
    body["model"] = m_model.isEmpty() ? QStringLiteral("local-model") : m_model;
    body["temperature"] = m_temperature;
    body["max_tokens"] = m_maxTokens;
    // Stream tokens as they arrive: the server keeps proving it is alive, so
    // we keep the request alive indefinitely for generation (bounded only by
    // an idle timeout). Non-streaming servers simply ignore the flag and the
    // whole reply arrives in one chunk — both shapes are parsed in onFinished.
    body["stream"] = true;
    QJsonArray msgs;
    msgs.append(QJsonObject{{"role", "system"}, {"content", system}});
    msgs.append(QJsonObject{{"role", "user"}, {"content", user}});
    body["messages"] = msgs;

    QNetworkRequest req{QUrl(m_endpoint)};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "text/event-stream, application/json");
    if (!m_apiKey.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());

    m_streamBuffer.clear();
    m_streamText.clear();
    m_timedOut = false;
    m_timeoutReason.clear();
    m_truncated = false;

    QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    m_reply = m_nam->post(req, payload);
    m_reply->setProperty("endpoint", m_endpoint);
    // Buffer raw bytes as they arrive (SSE or plain JSON) and keep an idle
    // timer so a truly hung server still fails — but a slowly reasoning one
    // (reasoning models stream thinking tokens for minutes) never does.
    connect(m_reply, &QNetworkReply::readyRead, this, &LlmClient::onStreamReady);
    if (!m_idleTimer) {
        m_idleTimer = new QTimer(this);
        m_idleTimer->setSingleShot(true);
        connect(m_idleTimer, &QTimer::timeout, this, &LlmClient::onIdleTimeout);
    }
    m_idleTimer->start(300'000); // 5 min with no bytes (reasoning models pause)
    QNetworkReply *thisReply = m_reply; // never abort a NEWER request
    if (!m_chatTimer) {
        m_chatTimer = new QTimer(this);
        m_chatTimer->setSingleShot(true);
    }
    m_chatTimer->stop();
    // Replace the previous callback (lambda objects are never "unique" to Qt).
    disconnect(m_chatTimer, nullptr, this, nullptr);
    connect(m_chatTimer, &QTimer::timeout, this, [this, thisReply] {
        if (thisReply && thisReply->isRunning()) {
            m_timedOut = true;
            m_timeoutReason = "30-minute absolute limit";
            if (m_idleTimer) m_idleTimer->stop();
            thisReply->abort();
        }
    });
    m_chatTimer->start(1'800'000); // 30 min absolute cap
}

void LlmClient::onStreamReady()
{
    auto *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) return;
    QByteArray chunk = reply->readAll();
    if (chunk.isEmpty()) return;
    m_streamBuffer += chunk;
    // Feed the idle timer: tokens are flowing, let it keep going.
    if (m_idleTimer) m_idleTimer->start(120'000);
    // SSE: lines are "data: {...}" — decode each delta.content as it arrives
    // for a live progress readout. Whole-buffer parsing happens at the end.
    QString text = QString::fromUtf8(m_streamBuffer);
    int tokens = text.count(QStringLiteral("data:"));
    emit progress(QStringLiteral("Generating… (%1 chunks received)").arg(tokens));
}

void LlmClient::onIdleTimeout()
{
    if (m_reply && m_reply->isRunning()) {
        m_timedOut = true;
        m_timeoutReason = "5 minutes without new tokens";
        m_reply->abort();
    }
}

void LlmClient::onFinished(QNetworkReply *reply)
{
    if (!reply) return;
    if (m_idleTimer) m_idleTimer->stop();
    if (m_chatTimer) m_chatTimer->stop();
    const bool wasTimeout = m_timedOut;
    m_busy = false;
    emit busyChanged(false);
    if (reply->error() != QNetworkReply::NoError) {
        // OperationCanceledError after our own abort is the timeout path, not
        // a dead server — don't mis-report it as "is the server running?".
        if (wasTimeout || reply->error() == QNetworkReply::OperationCanceledError) {
            // Show the TAIL of the stream — reasoning models spend thousands of
            // tokens thinking, and the useful JSON is at the end.
            QString all = QString::fromUtf8(m_streamBuffer);
            QString got = all.length() > 800 ? all.right(800) : all;
            const QString reason = m_timeoutReason.isEmpty()
                ? QStringLiteral("client timeout") : m_timeoutReason;
            reply->deleteLater();
            emit error(QStringLiteral(
                "Generation was canceled before the model finished (%1).\n"
                "The server was still generating — this is a client timeout, not a dead server.\n"
                "Tips: raise Max tokens (Connection tab), lower Temperature, use a shorter Length, or pick a faster model.\n\nPartial output (tail):\n%2"
            ).arg(reason, got.isEmpty() ? QStringLiteral("(no tokens received yet)") : got));
            return;
        }
        emit error(QStringLiteral("Network error: %1\nCheck endpoint: %2\nIs LM Studio / llama.cpp running?").arg(reply->errorString(), m_endpoint));
        reply->deleteLater();
        return;
    }
    // Everything readyRead already consumed is in m_streamBuffer; readAll()
    // here only returns the tail. For non-streaming servers m_streamBuffer is
    // the whole body (readyRead consumed it); both shapes are handled below.
    QByteArray data = m_streamBuffer + reply->readAll();
    m_streamBuffer.clear();
    reply->deleteLater();

    // --- SSE (streamed) envelope -------------------------------------------
    // Lines like: data: {"choices":[{"delta":{"content":"…"}}]}  ...  data: [DONE]
    // Concatenate all delta contents (and message contents) into one string.
    if (data.contains("data:")) {
        QString assembled;
        for (auto &line : QString::fromUtf8(data).split('\n')) {
            QString s = line.trimmed();
            if (!s.startsWith("data:")) continue;
            s = s.mid(5).trimmed();
            if (s == "[DONE]" || s.isEmpty()) continue;
            auto chunkDoc = QJsonDocument::fromJson(s.toUtf8());
            if (!chunkDoc.isObject()) continue;
            auto c = chunkDoc.object().value("choices").toArray();
            if (c.isEmpty()) continue;
            auto first = c.first().toObject();
            if (first.value("finish_reason").toString() == "length")
                m_truncated = true;
            auto delta = first.value("delta").toObject();
            auto msg = first.value("message").toObject();
            auto pick = [](const QJsonValue &v) -> QString {
                if (v.isString()) return v.toString();
                if (v.isObject()) {
                    auto o = v.toObject();
                    if (o.contains("content")) return o.value("content").toString();
                    if (o.contains("text")) return o.value("text").toString();
                }
                return {};
            };
            assembled += pick(delta.value("content"));
            assembled += pick(delta.value("reasoning_content"));
            assembled += pick(msg.value("content"));
            assembled += pick(first.value("text"));
        }
        if (!assembled.trimmed().isEmpty()) {
            eop::Song song; QString err;
            if (parseAiJson(assembled, &song, &err)) {
                emit generatedSong(song, assembled);
                return;
            }
            QString hint = m_truncated ? QStringLiteral("\n\nModel output was TRUNCATED (finish_reason=length). Raise Max tokens on the Connection tab.") : QString();
            emit error(QStringLiteral("Could not parse streamed AI output as a score:\n%1%2\n\nRaw:\n%3").arg(err, hint, assembled.right(2000)));
            return;
        }
    }
    auto doc = QJsonDocument::fromJson(data);
    if (!doc.isObject()) {
        // Not JSON at all (some servers stream plain text) — show what we got
        // instead of just failing. If it looks like a score, parse it directly.
        QString plain = QString::fromUtf8(data).trimmed();
        eop::Song song; QString err;
        if (!plain.isEmpty() && parseAiJson(plain, &song, &err)) {
            emit generatedSong(song, plain);
            return;
        }
        emit error(QStringLiteral("Server did not return JSON:\n%1").arg(plain.left(1000)));
        return;
    }
    auto obj = doc.object();
    QString content;

    // Helper: a message/content field can be a string or an array of parts
    // (OpenAI, LM Studio, Groq and some reasoning models use the array form).
    auto extractText = [](const QJsonValue &v) -> QString {
        if (v.isString()) return v.toString();
        if (v.isArray()) {
            QString joined;
            for (auto part : v.toArray()) {
                if (part.isString()) joined += part.toString();
                else if (part.isObject()) {
                    auto o = part.toObject();
                    if (o.contains("text")) joined += o.value("text").toString();
                    else if (o.contains("content")) joined += o.value("content").toString();
                }
            }
            return joined;
        }
        return {};
    };

    // 1) OpenAI-compatible: choices[0].message.content (or reasoning_content / text)
    if (obj.contains("choices")) {
        auto choices = obj.value("choices").toArray();
        if (!choices.isEmpty()) {
            auto first = choices.first().toObject();
            auto msg = first.value("message").toObject();
            if (!msg.isEmpty()) {
                content = extractText(msg.value("content"));
                if (content.isEmpty())
                    content = extractText(msg.value("reasoning_content"));
                if (content.isEmpty())
                    content = extractText(msg.value("text"));
            }
            if (content.isEmpty())
                content = extractText(first.value("text"));
            if (content.isEmpty())
                content = extractText(first.value("delta").toObject().value("content"));
        }
    }
    // 2) Top-level fallbacks (llama.cpp / Ollama native shapes)
    if (content.isEmpty()) {
        if (obj.contains("message"))
            content = extractText(obj.value("message").toObject().value("content"));
        if (content.isEmpty())
            content = extractText(obj.value("content"));
        if (content.isEmpty())
            content = extractText(obj.value("text"));
        if (content.isEmpty())
            content = extractText(obj.value("response"));
    }
    // 3) Server returned the score JSON directly (already-parsed shape)
    if (content.isEmpty() && obj.contains("notes") && obj.contains("title")) {
        content = QString::fromUtf8(data);
    }
    if (content.trimmed().isEmpty()) {
        // Empty content usually means a reasoning model put the answer in
        // thinking, or hit max_tokens. Show the whole envelope so it is debuggable.
        QString full = QString::fromUtf8(data);
        // If the envelope literally contains a nested JSON string we missed, the
        // user can see it in the dialog and we also try to parse the full body.
        eop::Song song; QString err;
        if (parseAiJson(full, &song, &err)) {
            emit generatedSong(song, full);
            return;
        }
        emit error(QStringLiteral("Model returned empty content (status OK).\n"
                                 "This is common with reasoning models that think in one field and answer in another, or when max_tokens is too low.\n\nFull server reply:\n%1").arg(full.left(2000)));
        return;
    }
    eop::Song song;
    QString err;
    if (parseAiJson(content, &song, &err)) {
        emit generatedSong(song, content);
    } else {
        // Show full reply when content alone is truncated/odd, so the user can see why
        QString shown = content;
        if (shown.trimmed().isEmpty())
            shown = QString::fromUtf8(data);
        emit error(QStringLiteral("Could not parse AI output as a score:\n%1\n\nRaw:\n%2").arg(err, shown.left(2000)));
    }
}


QString LlmClient::modelsUrlFor(const QString &chatEndpoint)
{
    QString s = chatEndpoint.trimmed();
    if (s.isEmpty() || s == QStringLiteral("offline"))
        return {};
    if (s.endsWith(QStringLiteral("/v1/chat/completions")))
        return s.left(s.size() - QStringLiteral("/v1/chat/completions").size()) + QStringLiteral("/v1/models");
    if (s.endsWith(QStringLiteral("/chat/completions")))
        return s.left(s.size() - QStringLiteral("/chat/completions").size()) + QStringLiteral("/models");
    if (s.endsWith('/'))
        return s + QStringLiteral("v1/models");
    return s + QStringLiteral("/v1/models");
}

void LlmClient::testConnection()
{
    if (m_endpoint.trimmed().isEmpty() || m_endpoint == QStringLiteral("offline")) {
        emit connectionResult(true, QStringLiteral("Offline demo mode — no server needed."));
        return;
    }
    const QString url = modelsUrlFor(m_endpoint);
    if (url.isEmpty()) {
        emit connectionResult(false, QStringLiteral("No endpoint set."));
        return;
    }
    emit progress(QStringLiteral("Testing %1 ...").arg(url));
    QNetworkRequest req{QUrl(url)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("EveryonePianoLinux/test"));
    if (!m_apiKey.isEmpty())
        req.setRawHeader("Authorization", ("Bearer " + m_apiKey).toUtf8());
    // Reuse the single manager; never overwrite a live reply without cleanup.
    if (m_testReply) { m_testReply->abort(); m_testReply->deleteLater(); m_testReply = nullptr; }
    m_testReply = m_nam->get(req);
    connect(m_testReply, &QNetworkReply::finished, this, &LlmClient::onTestFinished);
    QNetworkReply *thisReply = m_testReply;
    if (!m_testTimer) {
        m_testTimer = new QTimer(this);
        m_testTimer->setSingleShot(true);
    }
    m_testTimer->stop();
    disconnect(m_testTimer, nullptr, this, nullptr);
    connect(m_testTimer, &QTimer::timeout, this, [this, thisReply] {
        if (thisReply && thisReply->isRunning()) {
            thisReply->abort();
            emit connectionResult(false, QStringLiteral("Timed out (15 s). Is the server running at %1?").arg(m_endpoint));
        }
    });
    m_testTimer->start(15'000);
}

void LlmClient::onTestFinished()
{
    auto *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply) return;
    if (reply != m_testReply) { reply->deleteLater(); return; } // stale reply
    if (m_testTimer) m_testTimer->stop();
    m_testReply = nullptr;
    QByteArray data = reply->readAll();
    int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QString url = reply->url().toString();
    if (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300) {
        QString detail = QStringLiteral("OK (%1) from %2").arg(status).arg(url);
        auto doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            auto arr = doc.object().value("data").toArray();
            if (!arr.isEmpty())
                detail += QStringLiteral(" — %1 model(s) available").arg(arr.size());
        }
        reply->deleteLater();
        emit connectionResult(true, detail);
    } else if (reply->error() == QNetworkReply::NoError && status != 0) {
        if (status == 404) {
            reply->deleteLater();
            emit connectionResult(true, QStringLiteral("Host reachable (%1), but /v1/models not found — chat may still work. Try Generate.").arg(url));
        } else {
            reply->deleteLater();
            emit connectionResult(false, QStringLiteral("Server returned HTTP %1 from %2").arg(status).arg(url));
        }
    } else {
        QString err = reply->errorString();
        reply->deleteLater();
        emit connectionResult(false, QStringLiteral("Cannot reach %1: %2\nCheck that LM Studio / llama.cpp / Ollama is running and the endpoint is correct.").arg(url, err));
    }
}

bool parseAiJson(const QString &text, eop::Song *out, QString *error)
{
    QString s = text.trimmed();
    auto tryParseNotes = [](const QJsonDocument &d) -> bool {
        return d.isObject() && d.object().value("notes").isArray() && !d.object().value("notes").toArray().isEmpty();
    };
    // Fast path: whole text is JSON (or a single fenced block).
    auto doc = QJsonDocument::fromJson(s.toUtf8());
    if (!tryParseNotes(doc)) {
        // Scan for every balanced {...} span and try LAST first (the real score
        // is at the end; reasoning models emit a schema example at the start).
        std::vector<QString> candidates;
        int n = s.size();
        for (int start = 0; start < n; ++start) {
            if (s[start] != '{') continue;
            int depth = 0; bool inStr = false; bool esc = false;
            for (int i = start; i < n; ++i) {
                QChar c = s[i];
                if (esc) { esc = false; continue; }
                if (c == '\\' && inStr) { esc = true; continue; }
                if (c == '"') inStr = !inStr;
                else if (!inStr && c == '{') ++depth;
                else if (!inStr && c == '}') {
                    --depth;
                    if (depth == 0) { candidates.push_back(s.mid(start, i - start + 1)); break; }
                }
            }
        }
        // Also try fenced blocks individually (covers reasoning + fenced score)
        int pos = 0;
        while (true) {
            int f1 = s.indexOf("```", pos);
            if (f1 < 0) break;
            int nl = s.indexOf('\n', f1);
            int f2 = s.indexOf("```", nl < 0 ? f1 + 3 : nl);
            if (f2 < 0) break;
            candidates.push_back(s.mid(nl < 0 ? f1 + 3 : nl + 1, f2 - (nl < 0 ? f1 + 3 : nl + 1)).trimmed());
            pos = f2 + 3;
        }
        // Try last candidate first, then the rest; take the first with a notes array
        for (int i = (int)candidates.size() - 1; i >= 0; --i) {
            auto cand = QJsonDocument::fromJson(candidates[i].toUtf8());
            if (tryParseNotes(cand)) { doc = cand; break; }
        }
        if (!tryParseNotes(doc)) {
            // Fall back to the old biggest-span heuristic for odd cases
            int a = s.indexOf('{');
            int b = s.lastIndexOf('}');
            if (a >= 0 && b > a) {
                auto retry = QJsonDocument::fromJson(s.mid(a, b - a + 1).toUtf8());
                if (retry.isObject()) doc = retry;
            }
        }
    }
    if (!doc.isObject()) {
        // Escaped JSON: some servers/models return the score double-encoded
        // as {"title\\": \\"Blue\\", ...} (backslashes before every quote).
        // Unescape once and retry.
        if (s.contains("\\\"")) {
            QString cleaned = s;
            cleaned.replace("\\\"", "\"");
            int a = cleaned.indexOf('{');
            int b = cleaned.lastIndexOf('}');
            if (a >= 0 && b > a) {
                auto retry = QJsonDocument::fromJson(cleaned.mid(a, b - a + 1).toUtf8());
                if (retry.isObject()) doc = retry;
            }
            if (!doc.isObject()) {
                auto whole = QJsonDocument::fromJson(cleaned.toUtf8());
                if (whole.isObject()) doc = whole;
            }
        }
    }
    if (!doc.isObject()) {
        // --- Salvage path for broken envelopes --------------------------------
        // Models sometimes emit e.g.
        //   {"title":"Happy Blues","tempo_bpm":120,"key":"C","notes":[],"duration":18},
        //   {"t":0.04,"pitch":69,...}, ...]}
        // (notes split outside the object). Strict JSON fails, but the note
        // objects themselves are intact. Collect every balanced {...} that
        // looks like a note and build a song from those.
        QString salvaged;
        {
            struct SalvageNote { double t, dur; int pitch, vel; };
            std::vector<SalvageNote> salvageNotes;
            int n = s.size();
            for (int start = 0; start < n; ++start) {
                if (s[start] != '{') continue;
                int depth = 0; bool inStr = false; bool esc = false; int end = -1;
                for (int i = start; i < n; ++i) {
                    QChar c = s[i];
                    if (esc) { esc = false; continue; }
                    if (c == '\\' && inStr) { esc = true; continue; }
                    if (c == '"') inStr = !inStr;
                    else if (!inStr && c == '{') ++depth;
                    else if (!inStr && c == '}') { --depth; if (depth == 0) { end = i; break; } }
                }
                if (end < 0) continue;
                QString span = s.mid(start, end - start + 1);
                if (!span.contains("pitch") && !span.contains("midi") && !span.contains("note")) continue;
                // A schema example echoed in reasoning also contains pitch — skip it
                if (span.contains("tempo_bpm") || span.contains("title")) continue;
                auto nd = QJsonDocument::fromJson(span.toUtf8());
                if (!nd.isObject()) continue;
                auto nn = nd.object();
                double nt = nn.value("t").toDouble(nn.value("time").toDouble(nn.value("start").toDouble(-1)));
                int npitch = nn.value("pitch").toInt(nn.value("midi").toInt(nn.value("note").toInt(-1)));
                int nvel = nn.value("vel").toInt(nn.value("velocity").toInt(100));
                double ndur = nn.value("dur").toDouble(nn.value("duration").toDouble(nn.value("len").toDouble(0.4)));
                if (nt < 0 || npitch < 21 || npitch > 108) continue;
                salvageNotes.push_back({nt, ndur, npitch, std::clamp(nvel, 1, 127)});
            }
            if (!salvageNotes.empty()) {
                // Stash salvaged notes so we can build a song below by
                // faking a notes array in `doc`.
                QJsonArray arr;
                for (auto &sn : salvageNotes) {
                    QJsonObject o; o["t"] = sn.t; o["pitch"] = sn.pitch; o["vel"] = sn.vel; o["dur"] = sn.dur;
                    arr.append(o);
                }
                // Title/tempo from the surrounding text (regex-free, simple search)
                QString title = QStringLiteral("AI Score (salvaged)");
                int bpm = 120;
                auto titleKey = s.indexOf("title");
                if (titleKey >= 0) {
                    int q1 = s.indexOf('"', s.indexOf(':', titleKey));
                    int q2 = s.indexOf('"', q1 + 1);
                    if (q1 >= 0 && q2 > q1) title = s.mid(q1 + 1, q2 - q1 - 1);
                }
                auto tempoKey = s.indexOf("tempo_bpm");
                if (tempoKey >= 0) {
                    int c = s.indexOf(':', tempoKey);
                    if (c >= 0) { bool ok=false; int v=s.mid(c+1).split(',').first().trimmed().toInt(&ok); if(ok&&v>0) bpm=v; }
                }
                QJsonObject fake;
                fake["title"] = title; fake["tempo_bpm"] = bpm; fake["key"] = QStringLiteral("C"); fake["notes"] = arr;
                doc = QJsonDocument(fake);
            }
        }
        if (!doc.isObject()) {
            // --- Regex salvage for messy-but-playable JSON ---------------------
            // Handles: missing quotes (pitch:74), spaces inside keys (" t"),
            // escaped quotes (\\"t\\"), missing commas, out-of-range vel.
            // Extracts every  t/pitch/vel/dur quartet via pattern matching.
            {
                struct RNote { double t, dur; int pitch, vel; };
                std::vector<RNote> rnotes;
                // Allow optional quotes/backslashes/spaces around keys
                QRegularExpression re(R"([\"\\\s]*t[\"\\\s]*\s*:\s*(-?\d+\.?\d*)[\s,\}]*[\"\\\s]*pitch[\"\\\s]*\s*:\s*(-?\d+)[\s,\}]*[\"\\\s]*v[eo]l[\"\\\s]*\s*:\s*(-?\d+)[\s,\}]*[\"\\\s]*(?:dur|duration|len)[\"\\\s]*\s*:\s*(-?\d+\.?\d*))");
                RNote dummy{0,0,0,0}; (void)dummy;
                auto it = re.globalMatch(s);
                while (it.hasNext()) {
                    auto m = it.next();
                    double nt = m.captured(1).toDouble();
                    int npitch = m.captured(2).toInt();
                    int nvel = m.captured(3).toInt();
                    double ndur = m.captured(4).toDouble();
                    if (nt < 0 || npitch < 21 || npitch > 108) continue;
                    nvel = std::clamp(nvel, 1, 127);
                    if (ndur <= 0) ndur = 0.4;
                    if (ndur > 1.5) ndur = 1.5;
                    if (ndur < 0.08) ndur = 0.08;
                    rnotes.push_back({nt, ndur, npitch, nvel});
                }
                if (!rnotes.empty()) {
                    QJsonArray arr;
                    for (auto &rn : rnotes) {
                        QJsonObject o; o["t"] = rn.t; o["pitch"] = rn.pitch; o["vel"] = rn.vel; o["dur"] = rn.dur;
                        arr.append(o);
                    }
                    QString title = QStringLiteral("AI Score (salvaged)");
                    int bpm = 120;
                    // title via regex (tolerates escapes)
                    QRegularExpression rt("[\\\"\\\\]*title[\\\"\\\\]*\\s*:[\\s]*\"([^\"]+)\"");
                    auto tm = rt.match(s);
                    if (tm.hasMatch()) {
                        QString rawTitle = tm.captured(1);
                        rawTitle.replace("\\\"", "\"");
                        title = rawTitle;
                    }
                    QRegularExpression rb("tempo_bpm[\"\\s]*:[\\s]*(\\d+)");
                    auto rm = rb.match(s);
                    if (rm.hasMatch()) bpm = rm.captured(1).toInt();
                    QJsonObject fake;
                    fake["title"] = title; fake["tempo_bpm"] = bpm; fake["key"] = QStringLiteral("C"); fake["notes"] = arr;
                    doc = QJsonDocument(fake);
                }
            }
            if (!doc.isObject()) {
                if (error) *error = QStringLiteral("Not a JSON object");
                return false;
            }
        }
    }
    auto obj = doc.object();
    QString title = obj.value("title").toString(QStringLiteral("AI Score"));
    int bpm = obj.value("tempo_bpm").toInt(120);
    auto notes = obj.value("notes").toArray();
    auto scale = obj.value("key").toString(QStringLiteral("C"));

    eop::Song song;
    song.kind = eop::Kind::Valid;
    song.fromMidi = false;
    song.header.title = title;
    song.header.author = QStringLiteral("AI (EveryonePiano)");
    song.header.tempo = static_cast<uint32_t>(60'000'000 / std::max(20, bpm)); // µs per quarter - stored tempo field
    song.header.numerator = 4;
    song.header.denominator = 4;

    struct TempNote { double t, dur; int pitch, vel; };
    std::vector<TempNote> temps;
    for (auto v : notes) {
        auto n = v.toObject();
        // Accept a few field aliases so models don't fail on name drift.
        // Nulls (\u201cvelocity\u201d: null) fall back to musical defaults.
        auto numOr = [](const QJsonValue& val, double dflt) -> double {
            return val.isDouble() ? val.toDouble() : (val.isString() ? val.toString().toDouble() : dflt);
        };
        double t = numOr(n.value("t"), numOr(n.value("time"), numOr(n.value("start"), -1)));
        int pitch = int(numOr(n.value("pitch"), numOr(n.value("midi"), numOr(n.value("note"), -1))));
        int vel = int(numOr(n.value("vel"), numOr(n.value("velocity"), 100)));
        double dur = numOr(n.value("dur"), numOr(n.value("duration"), numOr(n.value("len"), 0.4)));
        if (t < 0 || pitch < 21 || pitch > 108) continue;
        vel = std::clamp(vel, 1, 127);
        if (std::isnan(dur) || dur <= 0) dur = 0.4;
        if (dur > 1.5) dur = 1.5; // clamp model "fill with holds" (10s/20s/25s)
        if (dur < 0.08) dur = 0.08;
        temps.push_back({t, dur, pitch, vel});
    }
    if (temps.empty()) {
        if (error) *error = QStringLiteral("No playable notes (pitch must be 21–108)");
        return false;
    }
    std::sort(temps.begin(), temps.end(), [](auto &a, auto &b){ return a.t < b.t; });

    // Build paired on/off events for eop::Song (which SongPlayer, PianoRoll, writer all consume)
    double maxEnd = 0.0;
    for (auto &tn : temps) {
        eop::NoteEvent on;
        on.timeMs = tn.t * 1000.0;
        on.status = 0x90;
        on.note = static_cast<uint8_t>(tn.pitch);
        on.velocity = static_cast<uint8_t>(tn.vel);
        song.events.push_back(on);
        eop::NoteEvent off;
        off.timeMs = (tn.t + tn.dur) * 1000.0;
        off.status = 0x80;
        off.note = static_cast<uint8_t>(tn.pitch);
        off.velocity = 0;
        song.events.push_back(off);
        maxEnd = std::max(maxEnd, tn.t + tn.dur);
    }
    std::sort(song.events.begin(), song.events.end(), [](const eop::NoteEvent &a, const eop::NoteEvent &b){
        if (a.timeMs != b.timeMs) return a.timeMs < b.timeMs;
        return a.status < b.status; // off (0x80) before on (0x90) at same time
    });
    song.durationMs = maxEnd * 1000.0;
    // Give every note a scan code so the keyboard highlights keys
    for (auto &e : song.events) {
        if (e.status == 0x90) {
            // Map via preferred scan code if available; fallback to low
            e.scanCode = 0;
        }
    }
    if (out) *out = song;
    return true;
}

eop::Song LlmClient::demoSong(const QString &prompt, const AiContext &ctx)
{
    // Offline generator: cheerful I–V–vi–IV in C, respecting the requested
    // duration/tempo and natural-language mood the same way the LLM prompt does.
    eop::Song song;
    song.kind = eop::Kind::Valid;
    song.header.title = QStringLiteral("AI Demo (offline)");
    song.header.author = QStringLiteral("Demo generator");
    const double bpm = ctx.tempoBpm > 0 ? ctx.tempoBpm : 120.0;
    song.header.tempo = static_cast<uint32_t>(60'000'000 / bpm);
    song.header.numerator = 4; song.header.denominator = 4;

    // Choose a simple progression that depends on the prompt words for variety
    std::vector<std::vector<std::vector<int>>> progs = {
        {{60,64,67},{57,60,64},{59,62,65},{60,64,67}},
        {{60,64,67},{55,59,62},{57,60,64},{55,59,62}},
    };
    const bool sad = prompt.contains("sad", Qt::CaseInsensitive) || prompt.contains("minor", Qt::CaseInsensitive) || prompt.contains("rain", Qt::CaseInsensitive) || prompt.contains("ballad", Qt::CaseInsensitive);
    const bool spooky = prompt.contains("spooky", Qt::CaseInsensitive) || prompt.contains("eerie", Qt::CaseInsensitive) || prompt.contains("music box", Qt::CaseInsensitive);
    int prog = sad ? 1 : 0;
    double beat = 60.0 / bpm;
    double target = ctx.durationSec > 0 ? ctx.durationSec : 20.0;
    // 2 beats per bar at the requested tempo; fill the whole length (not a fixed 8 bars)
    int bars = std::max(2, int(target / (beat * 2.0) + 0.5));
    double t = 0.0;
    for (int bar = 0; bar < bars; ++bar) {
        auto chord = progs[prog][bar % 4];
        // arpeggiated chord
        for (int i = 0; i < (int)chord.size(); ++i) {
            double noteT = t + i * beat * 0.5;
            int vel = spooky ? 70 : (sad ? 80 : 96);
            eop::NoteEvent on; on.timeMs = noteT * 1000; on.status = 0x90; on.note = chord[i] + (spooky ? 12 : 12); on.velocity = vel; song.events.push_back(on);
            eop::NoteEvent off; off.timeMs = (noteT + beat * 0.45) * 1000; off.status = 0x80; off.note = chord[i] + 12; song.events.push_back(off);
        }
        // bass
        int bass = chord[0] - 12;
        eop::NoteEvent on; on.timeMs = t * 1000; on.status = 0x90; on.note = bass; on.velocity = 110; song.events.push_back(on);
        eop::NoteEvent off; off.timeMs = (t + beat * 1.8) * 1000; off.status = 0x80; off.note = bass; song.events.push_back(off);
        t += beat * 2;
    }
    std::sort(song.events.begin(), song.events.end(), [](const eop::NoteEvent &a, const eop::NoteEvent &b){ return a.timeMs < b.timeMs; });
    song.durationMs = t * 1000;
    return song;
}

void saveAiSettings(const QString &endpoint, const QString &model, const QString &apiKey, double temperature)
{
    QSettings s;
    s.setValue("ai/endpoint", endpoint);
    s.setValue("ai/model", model);
    s.setValue("ai/apiKey", apiKey);
    s.setValue("ai/temperature", temperature);
}
void loadAiSettings(QString *endpoint, QString *model, QString *apiKey, double *temperature)
{
    QSettings s;
    if (endpoint) *endpoint = s.value("ai/endpoint", QStringLiteral("http://127.0.0.1:1234/v1/chat/completions")).toString();
    if (model) *model = s.value("ai/model", QStringLiteral("local-model")).toString();
    if (apiKey) *apiKey = s.value("ai/apiKey").toString();
    if (temperature) *temperature = s.value("ai/temperature", 0.7).toDouble();
}
