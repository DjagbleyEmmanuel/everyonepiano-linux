// SPDX-License-Identifier: MIT
#pragma once

#include "midiinput.h"
#include "pianosynth.h"

#include <QColor>
#include <QDialog>
#include <QString>
#include <QStringList>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSlider;
class QSpinBox;
class QStackedWidget;

// A tabbed options dialog modelled on the original Everyone Piano settings
// window, with native Linux equivalents for audio devices and MIDI input.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    struct KeyMapping {
        QString name;
        QString definition; // lines of "KEY=NOTE", e.g. "Q=C4"
    };

    struct Settings {
        // Audio
        QString deviceName;
        int bufferMs = 200;
        int volumePercent = 80;
        bool metronome = false;
        int metronomeBpm = 96;

        // Instrument
        int preset = 0;      // 0..3, or -1 when a GM program is selected
        int program = -1;    // General MIDI program, -1 for the preset
        double tuning = 440.0;
        audio::PianoSynth::Tone tone;

        // Interface
        QString theme = QStringLiteral("dark");
        bool showNoteNames = true;
        bool showDegrees = false;
        bool showWaterfall = true;
        bool scoreMapping = true;

        // Keypress effects and background
        bool effectsEnabled = true;
        bool fadeOut = true;
        bool outerGlow = true;
        QColor leftColor = QColor(74, 163, 255);
        QColor rightColor = QColor(232, 184, 75);
        bool backgroundEnabled = false;
        QString backgroundPath;
        bool backgroundStretch = true;
        int backgroundOpacity = 40;

        // MIDI
        QString midiPortName;
        int midiKeyOffset = 0;
        bool midiSustain = true;

        // Gaming mode
        bool backgroundMode = false;
        bool transferKeys = false;
        bool keyMappingEnabled = false;
        int activeKeyMapping = 0;
        QVector<KeyMapping> keyMappings;

        // Extra directories kept for reference / future SoundFont support.
        QStringList pluginDirectories;

        // Playback
        bool loop = false;
    };

    explicit SettingsDialog(const Settings &settings, QWidget *parent = nullptr);

    Settings settings() const { return m_settings; }

private:
    void buildSectionList();
    void buildAudioPage();
    void buildInterfacePage();
    void buildInstrumentPage();
    void buildEffectsPage();
    void buildPluginPage();
    void buildMidiPage();
    void buildGamingPage();

    void refreshMidiPorts();
    void chooseBackground();
    void chooseColor(bool left);
    void setColorButton(QPushButton *button, const QColor &color);
    void addMapping();
    void editMapping();
    void deleteMapping();
    void refreshMappingList();
    void acceptSettings();

    Settings m_settings;
    QVector<MidiInput::PortInfo> m_ports;
    QVector<int> m_midiPortIndices;

    QStackedWidget *m_pages = nullptr;

    // Audio
    QListWidget *m_deviceList = nullptr;
    QSlider *m_delay = nullptr;
    QLabel *m_delayValue = nullptr;
    QSlider *m_volume = nullptr;
    QLabel *m_volumeValue = nullptr;
    QCheckBox *m_metronome = nullptr;
    QSpinBox *m_bpm = nullptr;

    // Interface
    QComboBox *m_theme = nullptr;
    QCheckBox *m_noteNames = nullptr;
    QCheckBox *m_degrees = nullptr;
    QCheckBox *m_waterfall = nullptr;
    QCheckBox *m_scoreMapping = nullptr;

    // Instrument
    QComboBox *m_preset = nullptr;
    QDoubleSpinBox *m_tuning = nullptr;

    // Effects
    QCheckBox *m_effectsEnabled = nullptr;
    QCheckBox *m_fadeOut = nullptr;
    QCheckBox *m_outerGlow = nullptr;
    QPushButton *m_leftColor = nullptr;
    QPushButton *m_rightColor = nullptr;
    QRadioButton *m_noBackground = nullptr;
    QRadioButton *m_customBackground = nullptr;
    QLineEdit *m_backgroundPath = nullptr;
    QPushButton *m_browseBackground = nullptr;
    QRadioButton *m_stretch = nullptr;
    QRadioButton *m_crop = nullptr;
    QSlider *m_opacity = nullptr;
    QLabel *m_opacityValue = nullptr;

    // Plugins
    QListWidget *m_pluginDirs = nullptr;

    // MIDI
    QComboBox *m_midiPorts = nullptr;
    QLabel *m_midiStatus = nullptr;
    QCheckBox *m_midiSync = nullptr;
    QSpinBox *m_midiOffset = nullptr;

    // Gaming
    QCheckBox *m_backgroundMode = nullptr;
    QCheckBox *m_transferKeys = nullptr;
    QCheckBox *m_keyMapping = nullptr;
    QListWidget *m_mappingList = nullptr;
};
