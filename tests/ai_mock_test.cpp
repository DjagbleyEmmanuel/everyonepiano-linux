// SPDX-License-Identifier: MIT
// Mock HTTP server + LlmClient regression test.
//
// Serves a tiny OpenAI-compatible API on localhost:
//   GET  /v1/models             -> {"data":[{"id":"mock-llm",...}]}
//   POST /v1/chat/completions   -> canned score JSON
//
// Then drives LlmClient through testConnection() and generate() and verifies
// the parsed eop::Song. No real LLM needed — run with:
//   cmake … -DEOP_BUILD_DEV_TOOLS=ON && cmake --build build && ./build/ai_mock_test
#include "ai.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTcpServer>
#include <QTimer>
#include <QTcpSocket>

#include <cstdio>

static bool waitFor(const std::function<bool()> &pred, int timeoutMs)
{
    QEventLoop loop;
    QTimer timer;
    bool ok = false;
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
        if (pred()) { ok = true; loop.quit(); }
    });
    timer.start(50);
    QTimer::singleShot(timeoutMs, &loop, [&loop]{ loop.quit(); });
    loop.exec();
    return ok;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // --- mock server -------------------------------------------------------
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        std::printf("FAIL: cannot listen: %s\n", server.errorString().toUtf8().constData());
        return 1;
    }
    const quint16 port = server.serverPort();
    std::printf("[mock] listening on 127.0.0.1:%u\n", port);

    QObject::connect(&server, &QTcpServer::newConnection, [&server] {
        QTcpSocket *sock = server.nextPendingConnection();
        QObject::connect(sock, &QTcpSocket::readyRead, [sock] {
            QByteArray req = sock->readAll();
            QString line = QString::fromUtf8(req).split('\n').first();
            QByteArray body;
            if (line.contains("/v1/models")) {
                body = R"({"data":[{"id":"mock-llm"}]})";
            } else if (line.contains("/v1/chat/completions")) {
                body = R"({"choices":[{"message":{"content":"{\"title\":\"Mock Blues\",\"tempo_bpm\":120,\"key\":\"C\",\"notes\":[{\"t\":0.0,\"pitch\":60,\"vel\":100,\"dur\":0.5},{\"t\":0.5,\"pitch\":64,\"vel\":96,\"dur\":0.5},{\"t\":1.0,\"pitch\":67,\"vel\":96,\"dur\":0.5}]}"}}]})";
            } else {
                sock->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n");
                sock->flush();
                return;
            }
            QString resp = QStringLiteral(
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: application/json\r\n"
                "Content-Length: %1\r\n\r\n").arg(body.size()) + QString::fromUtf8(body);
            sock->write(resp.toUtf8());
            sock->flush();
            sock->disconnectFromHost();
            // debug: keep alive briefly
        });
    });

    const QString endpoint = QStringLiteral("http://127.0.0.1:%1/v1/chat/completions").arg(port);

    LlmClient client;
    client.setEndpoint(endpoint);
    client.setModel(QStringLiteral("mock-llm"));

    // --- testConnection() --------------------------------------------------
    bool connOk = false;
    QString connDetail;
    QObject::connect(&client, &LlmClient::connectionResult, [&](bool ok, const QString &detail) {
        connOk = ok; connDetail = detail;
    });
    client.testConnection();
    bool gotConn = waitFor([&] { return connOk || !connDetail.isEmpty(); }, 8000);
    std::printf("[test 1] testConnection: ok=%d detail=%s\n", (int)connOk, connDetail.toUtf8().constData());
    if (!gotConn || !connOk) {
        std::printf("FAIL: testConnection against mock /v1/models\n");
        return 1;
    }

    // modelsUrlFor derivation
    QString derived = LlmClient::modelsUrlFor(endpoint);
    if (derived != QStringLiteral("http://127.0.0.1:%1/v1/models").arg(port)) {
        std::printf("FAIL: modelsUrlFor derivation: %s\n", derived.toUtf8().constData());
        return 1;
    }
    if (!LlmClient::modelsUrlFor(QStringLiteral("offline")).isEmpty()) {
        std::printf("FAIL: modelsUrlFor(offline) should be empty\n");
        return 1;
    }
    std::printf("[test 2] modelsUrlFor derivation: %s\n", derived.toUtf8().constData());

    // --- generate() --------------------------------------------------------
    bool done = false;
    eop::Song song;
    QString raw, genErr;
    QObject::connect(&client, &LlmClient::generatedSong, [&](const eop::Song &s, const QString &r) {
        song = s; raw = r; done = true;
    });
    QObject::connect(&client, &LlmClient::error, [&](const QString &e) { genErr = e; done = true; });

    AiContext ctx;
    ctx.instrumentName = QStringLiteral("Concert Grand");
    ctx.tempoBpm = 120;
    ctx.durationSec = 20.0;
    client.generate(QStringLiteral("A mock blues for testing"), ctx);

    bool gotGen = waitFor([&] { return done; }, 8000);
    if (!gotGen || !genErr.isEmpty() || song.events.empty()) {
        std::printf("FAIL: generate against mock: err=%s events=%zu\n",
                    genErr.toUtf8().constData(), song.events.size());
        return 1;
    }
    std::printf("[test 3] generate: events=%zu title=%s\n",
                song.events.size(), song.header.title.toUtf8().constData());
    // 3 mock notes -> 6 events (on/off pairs)
    if (song.events.size() != 6) {
        std::printf("FAIL: expected 6 events (3 notes on/off), got %zu\n", song.events.size());
        return 1;
    }

    // --- envelope variants (reasoning_content, array content, prose wrap) --
    {
        eop::Song s; QString e;
        // prose-wrapped JSON
        QString prose = QStringLiteral("Sure! Here is your score: {\"title\":\"Prose\",\"tempo_bpm\":100,\"key\":\"C\",\"notes\":[{\"t\":0,\"pitch\":60,\"vel\":90,\"dur\":0.4}]} Enjoy!");
        if (!parseAiJson(prose, &s, &e)) { std::printf("FAIL: prose-wrapped JSON: %s\n", e.toUtf8().constData()); return 1; }
        // alias fields
        QString alias = QStringLiteral("{\"title\":\"Alias\",\"tempo_bpm\":90,\"key\":\"G\",\"notes\":[{\"start\":0,\"midi\":62,\"velocity\":88,\"duration\":0.5}]}");
        if (!parseAiJson(alias, &s, &e)) { std::printf("FAIL: alias fields: %s\n", e.toUtf8().constData()); return 1; }
        std::printf("[test 6] prose + alias parsing: ok\n");
    }

    // --- reasoning model: thinking + schema example + real score at end ------
    {
        eop::Song s; QString e;
        QString reasoning =
            "Thinking Process:\n1. Analyze... Schema: ```json\n"
            "{\"title\": \"...\", \"tempo_bpm\": number, \"key\": \"C\", \"notes\": [{ \"t\": 0.0, \"pitch\": 60, \"velocity\": 100, \"duration\": 0.5 }]}\n```\n"
            "Standard piano k...\nHere is the score:\n"
            "{\"title\":\"Reasoned Blues\",\"tempo_bpm\":120,\"key\":\"C\",\"notes\":[{\"t\":0,\"pitch\":60,\"vel\":100,\"dur\":0.5},{\"t\":0.5,\"pitch\":64,\"vel\":96,\"dur\":0.5}]}";
        if (!parseAiJson(reasoning, &s, &e)) { std::printf("FAIL: reasoning+score parse: %s\n", e.toUtf8().constData()); return 1; }
        if (s.header.title != QStringLiteral("Reasoned Blues") || s.events.size() != 4) {
            std::printf("FAIL: reasoning picked wrong JSON (title=%s events=%zu)\n", s.header.title.toUtf8().constData(), s.events.size());
            return 1;
        }
        std::printf("[test 7] reasoning+real-score extraction: ok\n");
    }

    // --- escaped JSON (LM Studio double-encoded quotes) ---------------------
    {
        eop::Song s; QString e;
        // User paste: { "title\\\": \\"Blue\\", ... }  (backslash before quotes)
        // Built from char codes to avoid C++ literal escaping hell:
        //   Q = '"' (34), B = '\\' (92)
        QString esc; esc += QChar(34); esc += QStringLiteral("title"); esc += QChar(92); esc += QChar(34); esc += QChar(58); esc += QChar(32); esc += QChar(92); esc += QChar(34); esc += QStringLiteral("Blue"); esc += QChar(92); esc += QChar(34);
        QString rawText = QChar(123) + esc + QStringLiteral(", \"tempo_bpm\": 120, \"key\": \"C\", \"notes\": [{\"t\": 0.0, \"pitch\": 69, \"vel\": 85, \"dur\": 0.3}]}");
        // rawText is now: {"title\"\": \"Blue\", "tempo_bpm": ...} — same shape as user paste
        if (!parseAiJson(rawText, &s, &e)) { std::printf("FAIL: escaped JSON: %s\n", e.toUtf8().constData()); return 1; }
        if (s.header.title != QStringLiteral("Blue")) { std::printf("FAIL: escaped title=%s\n", s.header.title.toUtf8().constData()); return 1; }
        std::printf("[test 8] escaped JSON (LM Studio shape): ok\n");
    }

    // --- broken envelope (notes outside the object) -------------------------
    {
        eop::Song s; QString e;
        QString broken = QStringLiteral(
            "{\"title\":\"Happy Blues\",\"tempo_bpm\":120,\"key\":\"C\",\"notes\":[],\"duration\":18},"
            "{\"t\":0.0436,\"pitch\":69,\"vel\":112,\"dur\":0.075},"
            "{\"t\":0.0763,\"pitch\":79,\"vel\":98,\"dur\":0.075},"
            "{\"t\":0.111,\"pitch\":90,\"vel\":120,\"dur\":0.075}]}");
        if (!parseAiJson(broken, &s, &e)) { std::printf("FAIL: broken-envelope salvage: %s\n", e.toUtf8().constData()); return 1; }
        if (s.events.size() != 6 || s.header.title != QStringLiteral("Happy Blues")) {
            std::printf("FAIL: salvage count/title events=%zu title=%s\n", s.events.size(), s.header.title.toUtf8().constData());
            return 1;
        }
        std::printf("[test 9] broken-envelope salvage (Happy Blues): ok\n");
    }

    // --- long-hold clamp (60s request, model uses 25s/20s holds) --------------
    {
        eop::Song s; QString e;
        QString longHold = QStringLiteral(
            "{\"title\":\"Upbeat 12-Bar Blues\",\"tempo_bpm\":120,\"key\":\"C\",\"notes\": ["
            "{\"t\": 0.0, \"pitch\": 64, \"vel\": 80, \"dur\": 25.0},"
            "{\"t\": 0.75, \"pitch\": 69, \"vel\": 110, \"dur\": 20.0},"
            "{\"t\": 1.2, \"pitch\": 62, \"vel\": 98, \"duration\": null, \"type\": \"chord\"},"
            "{\"t\": 2.5, \"pitch\": 49, \"velocity\": null, \"duration\": null},"
            "{\"t\": 3.0, \"pitch\": 63, \"vel\": 100, \"dur\": 10.0}],"
            "\"segments\": [{\"start\": 0, \"end\": 25}]}");
        if (!parseAiJson(longHold, &s, &e)) { std::printf("FAIL: long-hold parse: %s\n", e.toUtf8().constData()); return 1; }
        // 5 notes -> 10 events; durations clamped so duration stays sane (<= ~4.5s worth of 1.5s clamps)
        if (s.events.size() != 10) { std::printf("FAIL: long-hold events=%zu\n", s.events.size()); return 1; }
        if (s.durationMs > 6000.0) { std::printf("FAIL: durations not clamped, durationMs=%.0f\n", s.durationMs); return 1; }
        std::printf("[test 10] long-hold clamp (25s->1.5s, nulls->defaults): ok duration=%.0fms\n", s.durationMs);
    }

    // --- messy JSON (missing quotes/commas, spaces, escaped) -----------------
    {
        eop::Song s; QString e;
        // Your exact messy paste shape: { \"t\": 0.0, \"pitch\": 67, ... },
        // { \"t\": 0.8,        pitch:74, "vel":   142,    dur: 0.2 },
        // { \" t\": 2.0 ,    pitch:78 , vel:130,dur:0.9 },
        // { \"t\":   6.2       pitch:66 ,vel:118,dur:0.3 }  (missing comma)
        QString messy = "{\"title\": \"Upbeat Blue\",\"tempo_bpm\": 120,\"key\": \"C\",\"notes\": ["
                         "{ \\\"t\\\": 0.0, \\\"pitch\\\": 67, \\\"vel\\\": 124, \\\"dur\\\": 0.3 },"
                         "{ \\\"t\\\": 0.8,        pitch:74, \"vel\":   142,    dur: 0.2 },"
                         "{ \\\" t\\\": 2.0 ,    pitch:78 , vel:130,dur:0.9 },"
                         "{ \\\"t\\\":   6.2       pitch:66 ,vel:118,dur:0.3 }]}";
        if (!parseAiJson(messy, &s, &e)) { std::printf("FAIL: messy JSON: %s\n", e.toUtf8().constData()); return 1; }
        if (s.events.size() < 6) { std::printf("FAIL: messy events=%zu\n", s.events.size()); return 1; }
        std::printf("[test 11] messy JSON regex salvage: ok events=%zu\n", s.events.size());
    }

    // --- parser edge cases -------------------------------------------------
    eop::Song bad;
    QString pErr;
    if (parseAiJson(QStringLiteral("not json"), &bad, &pErr)) {
        std::printf("FAIL: parser accepted non-JSON\n");
        return 1;
    }
    if (parseAiJson(QStringLiteral("```json\n{\"title\":\"Fenced\",\"tempo_bpm\":90,\"key\":\"C\",\"notes\":[{\"t\":0,\"pitch\":60,\"vel\":90,\"dur\":0.4}]}\n```"), &bad, &pErr) != true) {
        std::printf("FAIL: parser rejected fenced JSON: %s\n", pErr.toUtf8().constData());
        return 1;
    }
    std::printf("[test 4] parser fenced JSON: ok\n");

    // --- offline demo generator -------------------------------------------
    eop::Song demo = LlmClient::demoSong(QStringLiteral("test"), ctx);
    if (demo.events.empty() || demo.durationMs <= 0) {
        std::printf("FAIL: demo generator produced nothing\n");
        return 1;
    }
    std::printf("[test 5] demoSong: events=%zu duration=%.0f ms\n", demo.events.size(), demo.durationMs);

    server.close();
    std::printf("PASS: ai_mock_test\n");
    return 0;
}
