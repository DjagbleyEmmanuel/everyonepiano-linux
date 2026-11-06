// SPDX-License-Identifier: MIT
// Development helper: exercise the live audio path for a few seconds.
#include "audioengine.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTimer>

#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    audio::AudioEngine engine;
    const bool started = engine.start();
    std::printf("started=%d device=\"%s\" error=\"%s\"\n",
                started ? 1 : 0,
                engine.deviceName().toUtf8().constData(),
                engine.lastError().toUtf8().constData());
    if (!started)
        return 1;

    // A simple C-major arpeggio and chord, repeated for ~8 seconds.
    const int notes[] = {60, 64, 67, 72, 67, 64};
    QElapsedTimer clock;
    clock.start();
    int step = 0;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
        const qint64 elapsed = clock.elapsed();
        if (elapsed > 8000) {
            engine.allNotesOff();
            QTimer::singleShot(800, &app, &QCoreApplication::quit);
            return;
        }
        const int note = notes[step % 6];
        engine.noteOn(note, 100);
        QTimer::singleShot(320, [&engine, note] { engine.noteOff(note); });
        if (step % 6 == 0) {
            engine.noteOn(48, 90);
            QTimer::singleShot(900, [&engine] { engine.noteOff(48); });
        }
        ++step;
        std::printf("t=%lldms note=%d voices=%d\n",
                    static_cast<long long>(elapsed), note,
                    engine.activeVoiceCount());
        std::fflush(stdout);
    });
    timer.start(380);
    return app.exec();
}
