// SPDX-License-Identifier: MIT
// Optional ALSA sequencer input for real MIDI keyboards.
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

class QSocketNotifier;

class MidiInput : public QObject {
    Q_OBJECT
public:
    struct PortInfo {
        int client = -1;
        int port = -1;
        QString name;
    };

    explicit MidiInput(QObject *parent = nullptr);
    ~MidiInput() override;

    static bool available();
    static QVector<PortInfo> availablePorts();

    // Opens and subscribes to the given port.  A PortInfo with client < 0
    // creates an unconnected virtual input port that other apps can target.
    bool open(const PortInfo &port);
    bool openDefault();
    void close();
    bool isOpen() const { return m_open; }
    PortInfo currentPort() const { return m_currentPort; }

    void setKeyOffset(int semitones) { m_keyOffset = semitones; }
    int keyOffset() const { return m_keyOffset; }

signals:
    void notePressed(int midiNote, int velocity);
    void noteReleased(int midiNote);
    void controllerChanged(int controller, int value);
    void pitchBendChanged(int bend);
    void channelPressureChanged(int pressure);
    void polyAftertouchChanged(int note, int pressure);
    void programChanged(int program);
    void bankChanged(int bank);
    void connectionChanged(bool open);
    void error(const QString &message);

private:
    void process();

    void *m_seq = nullptr;
    int m_port = -1;
    QSocketNotifier *m_notifier = nullptr;
    bool m_open = false;
    int m_keyOffset = 0;
    PortInfo m_currentPort;
};
