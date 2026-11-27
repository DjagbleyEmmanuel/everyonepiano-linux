// SPDX-License-Identifier: MIT
#pragma once

#include "eop.h"
#include "settingsdialog.h"

#include <QElapsedTimer>
#include <QHash>
#include <QMainWindow>
#include <QSet>
#include <QStringList>

#include <cstdint>
#include <vector>

class QAction;
class QActionGroup;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QMenu;
class QPushButton;
class QSlider;
class QTimer;

class ControlPanel;
class WindowGlow;
class PianoRollWidget;
class PracticeManager;
class MidiLearn;
class SoundFontLoader;
class Vst3Host;
class UpdateChecker;
class QComboBox;
class QLineEdit;
class KeyboardMapWidget;
class MidiInput;
class PianoKeyboardWidget;
class StaffWidget;
class WaterfallWidget;
class SongPlayer;

namespace audio {
class AudioEngine;
}

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    bool openFile(const QString &path);
    void openStartupScore();
    void setTheme(const QString &name) { applyTheme(name); }

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void openFileDialog();
    void exportMidi();
    void exportWave();
    void toggleRecord();
    void saveRecording();
    void onPositionChanged(double ms);
    void onPlayingChanged(bool playing);
    void onActiveChanged();
    void restartAudio();
    void showShortcuts();
    void showAbout();
    void openSettings();
    void toggleMetronome();
    void openPluginsFolder();
    void chooseProgram();
    void deactivateInstrument();
    void updateInstrumentAction();
    void showTonePanel();
    void installPluginArchive();
    void toggleLoop();
    void openPractice();
    void togglePractice(bool on);
    void openAiPanel();
    void openPianoRoll();
    void openMidiLearn();
    void openLatency();
    void cycleLatencyProfile();
    void applyLatencyProfile(int index);
    void applyGlowSettings();
    void openGlowSettings();
    void exportTheme();
    void importTheme();
    void openRecentWithFavorites();
    void loadSoundFont();
    void checkUpdates();
    void toggleOverdub();
    void toggleFingering();
    void onMasterOctaveChanged(int oct);
    void onScaleChanged(const QString &name);
    void requestAbSetA(double ms); void requestAbSetB(double ms);
    void panic();

private:
    void buildUi();
    void buildMenus();
    void buildShortcuts();
    void connectSignals();
    void loadSettings();
    void saveSettings();
    void applyOptions();
    void applyCustomKeyMapping();
    void openMidiPort();
    void onMidiNotePressed(int note, int velocity);
    void onMidiNoteReleased(int note);
    void onMidiController(int controller, int value);
    void applyTheme(const QString &name);
    void addRecentFile(const QString &path);
    void rebuildRecentMenu();
    void rebuildPluginsMenu();
    void updateSongInfo();
    void refreshHighlights();
    void rebuildPianoLabels();
    void syncTransposeVisuals();
    void addPerformanceActions(QMenu &menu);
    void showKeyContextMenu(const QPoint &globalPos, uint8_t scanCode,
                            const std::vector<int> &notes);
    void showPianoContextMenu(const QPoint &globalPos, int midiNote);
    void setSpaceSustain(bool on);
    void playUserNote(int note, int velocity, uint8_t scanCode);
    void releaseUserNote(int note);
    void releaseAllUserNotes();
    void recordEvent(double timeMs, uint8_t status, int note, int velocity,
                     uint8_t scanCode);
    void setStatus(const QString &message);
    void updateDeviceLabel();
    static QString formatTime(double ms);

    audio::AudioEngine *m_audio = nullptr;
    SongPlayer *m_player = nullptr;
    MidiInput *m_midi = nullptr;
    PianoKeyboardWidget *m_piano = nullptr;
    KeyboardMapWidget *m_keymap = nullptr;
    WaterfallWidget *m_waterfall = nullptr;
    StaffWidget *m_staff = nullptr;
    ControlPanel *m_controls = nullptr;

    QPushButton *m_playButton = nullptr;
    QPushButton *m_recButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QPushButton *m_practiceToggle = nullptr;
    QAction *m_practiceAction = nullptr;
    QAction *m_aiAction = nullptr;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_authorLabel = nullptr;
    QLabel *m_metaLabel = nullptr;
    QLabel *m_timeLabel = nullptr;
    QLabel *m_deviceLabel = nullptr;
    QSlider *m_progress = nullptr;
    QSlider *m_volume = nullptr;
    QLabel *m_volumeValueLabel = nullptr;

    QMenu *m_recentMenu = nullptr;
    QMenu *m_pluginsMenu = nullptr;
    QMenu *m_themeMenu = nullptr;
    QAction *m_exportMidiAction = nullptr;
    QAction *m_exportWaveAction = nullptr;
    QAction *m_saveRecordingAction = nullptr;
    QAction *m_showNoteNamesAction = nullptr;
    QAction *m_showDegreesAction = nullptr;
    QAction *m_scoreMappingAction = nullptr;
    QAction *m_showWaterfallAction = nullptr;
    QAction *m_leftHandAction = nullptr;
    QAction *m_rightHandAction = nullptr;
    QAction *m_sustainLeftAction = nullptr;
    QAction *m_sustainRightAction = nullptr;
    QAction *m_metronomeAction = nullptr;
    QAction *m_instrumentAction = nullptr;
    QAction *m_deactivateInstrumentAction = nullptr;
    QAction *m_loopAction = nullptr;
    QAction *m_breathingAction = nullptr;
    QActionGroup *m_latencyGroup = nullptr;
    QAction *m_glowToggle = nullptr;
    QActionGroup *m_glowGroup = nullptr;
    QAction *m_deviceInfoAction = nullptr;
    QActionGroup *m_themeGroup = nullptr;

    eop::Song m_song;
    SettingsDialog::Settings m_options;
    QHash<uint8_t, int> m_customMapping;
    QString m_currentPath;
    QString m_themeName = QStringLiteral("dark");
    QStringList m_recentFiles;

    bool m_seeking = false;
    bool m_scoreMapping = true;
    bool m_showDegrees = false;
    bool m_showNoteNames = true;
    bool m_showWaterfall = true;
    bool m_spaceSustain = false;
    bool m_sustainLeftBeforeSpace = false;
    bool m_sustainRightBeforeSpace = false;
    bool m_metronomeEnabled = false;
    int m_metronomeBpm = 96;
    bool m_loopEnabled = false;

    QSet<int> m_userNotes;
    QHash<int, uint8_t> m_userScanCodes;
    QHash<int, int> m_userPlayedNotes;  // original note -> pitch actually sent to synth
    QHash<int, int> m_pressedKeyNotes;  // Qt::Key -> MIDI note it started
    QHash<int, uint8_t> m_pressedKeyScanCodes; // Qt::Key -> scan code it started

    bool m_recording = false;
    QElapsedTimer m_recordClock;
    std::vector<eop::NoteEvent> m_recordedEvents;

    QElapsedTimer m_uiClock;
    PianoRollWidget *m_roll = nullptr;
    PracticeManager *m_practice = nullptr;
    MidiLearn *m_learn = nullptr;
    SoundFontLoader *m_sf = nullptr;
    Vst3Host *m_vst3 = nullptr;
    UpdateChecker *m_update = nullptr;
    WindowGlow *m_glow = nullptr;
    QLabel *m_chordLabel = nullptr;
    QLabel *m_practiceLabel = nullptr;
    QComboBox *m_scaleBox = nullptr;
    int m_masterOctave = 0;
    bool m_overdub = false;
    bool m_showFingering = false;
    QString m_scaleId;
    QSet<int> m_activeNotesCopy;
    double m_abA = -1, m_abB = -1;
};
