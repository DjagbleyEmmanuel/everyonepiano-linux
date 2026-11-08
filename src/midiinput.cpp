// SPDX-License-Identifier: MIT
#include "midiinput.h"

#include <QSocketNotifier>

#ifdef EOP_HAVE_ALSA
#include <alsa/asoundlib.h>
#include <poll.h>
#endif

MidiInput::MidiInput(QObject *parent)
    : QObject(parent)
{
}

MidiInput::~MidiInput()
{
    close();
}

bool MidiInput::available()
{
#ifdef EOP_HAVE_ALSA
    return true;
#else
    return false;
#endif
}

QVector<MidiInput::PortInfo> MidiInput::availablePorts()
{
    QVector<PortInfo> result;
#ifdef EOP_HAVE_ALSA
    snd_seq_t *seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0)
        return result;
    snd_seq_set_client_name(seq, "EveryonePiano Linux probe");
    const int ownClient = snd_seq_client_id(seq);

    snd_seq_client_info_t *clientInfo = nullptr;
    snd_seq_client_info_alloca(&clientInfo);
    snd_seq_client_info_set_client(clientInfo, -1);
    while (snd_seq_query_next_client(seq, clientInfo) >= 0) {
        const int client = snd_seq_client_info_get_client(clientInfo);
        if (client == ownClient)
            continue;

        snd_seq_port_info_t *portInfo = nullptr;
        snd_seq_port_info_alloca(&portInfo);
        snd_seq_port_info_set_client(portInfo, client);
        snd_seq_port_info_set_port(portInfo, -1);
        while (snd_seq_query_next_port(seq, portInfo) >= 0) {
            const unsigned int capability = snd_seq_port_info_get_capability(portInfo);
            const unsigned int type = snd_seq_port_info_get_type(portInfo);
            const unsigned int required = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ;
            if ((capability & required) != required)
                continue;
            if (!(type & SND_SEQ_PORT_TYPE_MIDI_GENERIC))
                continue;

            PortInfo info;
            info.client = client;
            info.port = snd_seq_port_info_get_port(portInfo);
            info.name = QStringLiteral("%1 · %2")
                            .arg(QString::fromUtf8(snd_seq_client_info_get_name(clientInfo)),
                                 QString::fromUtf8(snd_seq_port_info_get_name(portInfo)));
            result.append(info);
        }
    }
    snd_seq_close(seq);
#endif
    return result;
}

bool MidiInput::open(const PortInfo &port)
{
    close();
#ifdef EOP_HAVE_ALSA
    snd_seq_t *seq = nullptr;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, SND_SEQ_NONBLOCK) < 0) {
        emit error(QStringLiteral("Cannot open the ALSA sequencer"));
        return false;
    }
    snd_seq_set_client_name(seq, "EveryonePiano Linux");

    const int created = snd_seq_create_simple_port(
        seq, "midi in",
        SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
        SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
    if (created < 0) {
        snd_seq_close(seq);
        emit error(QStringLiteral("Cannot create a MIDI input port"));
        return false;
    }

    if (port.client >= 0) {
        if (snd_seq_connect_from(seq, created, port.client, port.port) < 0) {
            snd_seq_close(seq);
            emit error(QStringLiteral("Cannot connect to the selected MIDI port"));
            return false;
        }
    }

    struct pollfd descriptors[1];
    const int descriptorCount = snd_seq_poll_descriptors(seq, descriptors, 1, POLLIN);

    m_seq = seq;
    m_port = created;
    m_currentPort = port;
    m_open = true;

    if (descriptorCount > 0) {
        m_notifier = new QSocketNotifier(descriptors[0].fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this] { process(); });
    }

    emit connectionChanged(true);
    return true;
#else
    Q_UNUSED(port)
    emit error(QStringLiteral("MIDI support was not built in"));
    return false;
#endif
}

bool MidiInput::openDefault()
{
    const QVector<PortInfo> ports = availablePorts();
    if (!ports.isEmpty())
        return open(ports.first());
    PortInfo virtualPort;
    virtualPort.name = QStringLiteral("EveryonePiano Linux virtual input");
    return open(virtualPort);
}

void MidiInput::close()
{
    const bool wasOpen = m_open;
    m_open = false;

    if (m_notifier) {
        m_notifier->setEnabled(false);
        delete m_notifier;
        m_notifier = nullptr;
    }
#ifdef EOP_HAVE_ALSA
    if (m_seq) {
        snd_seq_close(static_cast<snd_seq_t *>(m_seq));
        m_seq = nullptr;
    }
#endif
    m_port = -1;
    m_currentPort = PortInfo{};
    if (wasOpen)
        emit connectionChanged(false);
}

void MidiInput::process()
{
#ifdef EOP_HAVE_ALSA
    snd_seq_t *seq = static_cast<snd_seq_t *>(m_seq);
    if (!seq)
        return;

    snd_seq_event_t *event = nullptr;
    while (snd_seq_event_input_pending(seq, 1) > 0) {
        if (snd_seq_event_input(seq, &event) < 0 || !event)
            break;

        switch (event->type) {
        case SND_SEQ_EVENT_NOTEON: {
            const int note = event->data.note.note + m_keyOffset;
            const int velocity = event->data.note.velocity;
            if (note >= 0 && note <= 127) {
                if (velocity > 0)
                    emit notePressed(note, velocity);
                else
                    emit noteReleased(note);
            }
            break;
        }
        case SND_SEQ_EVENT_NOTEOFF: {
            const int note = event->data.note.note + m_keyOffset;
            if (note >= 0 && note <= 127)
                emit noteReleased(note);
            break;
        }
        case SND_SEQ_EVENT_CONTROLLER:
            emit controllerChanged(event->data.control.param, event->data.control.value);
            break;
#ifdef SND_SEQ_EVENT_PITCHBEND
        case SND_SEQ_EVENT_PITCHBEND:
            emit pitchBendChanged(event->data.control.value);
            break;
#endif
#ifdef SND_SEQ_EVENT_CHANPRESS
        case SND_SEQ_EVENT_CHANPRESS:
            emit channelPressureChanged(event->data.control.value);
            break;
#endif
#ifdef SND_SEQ_EVENT_KEYPRESS
        case SND_SEQ_EVENT_KEYPRESS:
            emit polyAftertouchChanged(event->data.note.note, event->data.note.velocity);
            break;
#endif
#ifdef SND_SEQ_EVENT_PGMCHANGE
        case SND_SEQ_EVENT_PGMCHANGE:
            emit programChanged(event->data.control.value);
            break;
#endif
        default:
            break;
        }
        snd_seq_free_event(event);
    }
#endif
}
