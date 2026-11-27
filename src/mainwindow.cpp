// SPDX-License-Identifier: MIT
#include "mainwindow.h"

#include "audioengine.h"
#include "controlpanel.h"
#include "eopwriter.h"
#include "keyboardmapwidget.h"
#include "instruments.h"
#include "instrumentdialog.h"
#include "tonepanel.h"
#include "keymap.h"
#include "midiexport.h"
#include "midiimport.h"
#include "plugindialog.h"
#include "pluginmanager.h"
#include "midiinput.h"
#include "pianokeyboardwidget.h"
#include "songplayer.h"
#include "staffwidget.h"
#include "theme.h"
#include "version.h"
#include "waterfallwidget.h"
#include "waveexport.h"
#include "chord.h"
#include "pianoroll.h"
#include "practice.h"
#include "midilearn.h"
#include "soundfont.h"
#include "vst3host.h"
#include "latencydialog.h"
#include "updatechecker.h"
#include "windowglow.h"
#include "aipanel.h"
#include "ai.h"
#include "eopwriter.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QProcess>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QScrollArea>
#include <QFrame>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <QListWidget>
#include <QLineEdit>

#include <algorithm>
#include <cmath>

namespace {

uint8_t scanCodeForNote(int note)
{
    const uint8_t preferred = keys::preferredScanCodeForNote(note);
    if (preferred != 0)
        return preferred;
    return static_cast<uint8_t>(0x80 + (note & 0x7f));
}

QString defaultDirectory()
{
    const QString stored = QSettings().value(QStringLiteral("last/directory")).toString();
    if (!stored.isEmpty() && QDir(stored).exists())
        return stored;
    const QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (!music.isEmpty() && QDir(music).exists())
        return music;
    return QDir::homePath();
}

void repolish(QWidget *widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("%1").arg(QString::fromLatin1(app::kName)));
    setWindowIcon(QIcon(QStringLiteral(":/icons/everyonepiano.svg")));
    setAcceptDrops(true);
    setMinimumSize(860, 540);

    m_audio = new audio::AudioEngine(this);
    m_player = new SongPlayer(m_audio, this);
    m_midi = new MidiInput(this);
    m_practice = new PracticeManager(this);
    m_learn = new MidiLearn(this);
    m_sf = new SoundFontLoader(this);
    m_vst3 = new Vst3Host(this);
    m_audio->setVst3Host(m_vst3);
    m_update = new UpdateChecker(this);

    buildUi();
    m_glow = new WindowGlow(this, m_audio, this);
    buildMenus();
    buildShortcuts();
    connectSignals();

    resize(1240, 860);
    loadSettings();
    m_uiClock.start();

    if (m_audio->start())
        setStatus(QStringLiteral("Ready"));
    else
        setStatus(QStringLiteral("Audio unavailable: %1").arg(m_audio->lastError()));
    updateDeviceLabel();
}

MainWindow::~MainWindow()
{
    if (m_midi)
        m_midi->close();
    if (m_player)
        m_player->stop();
    if (m_audio)
        m_audio->stop();
}

void MainWindow::buildUi()
{
    auto *central = new QWidget;
    central->setObjectName(QStringLiteral("Central"));
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- Top: computer keyboard map and transport -------------------------
    auto *top = new QWidget;
    top->setObjectName(QStringLiteral("TopPanel"));
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(8, 8, 8, 4);
    topLayout->setSpacing(8);

    m_keymap = new KeyboardMapWidget;
    m_keymap->setMinimumHeight(90);
    topLayout->addWidget(m_keymap, 1);

    auto *transport = new QWidget;
    auto *transportLayout = new QVBoxLayout(transport);
    transportLayout->setContentsMargins(0, 0, 0, 0);
    transportLayout->setSpacing(4);

    m_playButton = new QPushButton(QStringLiteral("\u25B6  Play"));
    m_playButton->setObjectName(QStringLiteral("PlayButton"));
    m_playButton->setToolTip(QStringLiteral("Play or pause (F5)"));
    m_playButton->setFocusPolicy(Qt::NoFocus);
    m_playButton->setMinimumWidth(112);
    m_scaleBox = new QComboBox; m_scaleBox->setFocusPolicy(Qt::NoFocus); m_scaleBox->setToolTip("Scale highlight (keys still play piano)"); m_scaleBox->addItems({"No scale","C major","A minor","C pentatonic","C blues","D dorian","G mixolydian","F lydian"}); transportLayout->addWidget(m_scaleBox);

    m_recButton = new QPushButton(QStringLiteral("\u25CF  Record"));
    m_recButton->setObjectName(QStringLiteral("RecButton"));
    m_recButton->setToolTip(QStringLiteral("Record your performance (F7)"));
    m_recButton->setFocusPolicy(Qt::NoFocus);
    m_recButton->setMinimumWidth(112);

    m_stopButton = new QPushButton(QStringLiteral("\u25A0  Stop"));
    m_stopButton->setObjectName(QStringLiteral("StopButton"));
    m_stopButton->setToolTip(QStringLiteral("Stop and return to the start (F6)"));
    m_stopButton->setFocusPolicy(Qt::NoFocus);
    m_stopButton->setMinimumWidth(112);

    m_practiceToggle = new QPushButton(QStringLiteral("Practice OFF"));
    m_practiceToggle->setObjectName(QStringLiteral("PracticeToggle"));
    m_practiceToggle->setToolTip(QStringLiteral("Toggle practice mode (Ctrl+P) — wait-for-key, accuracy tracking"));
    m_practiceToggle->setCheckable(true);
    m_practiceToggle->setFocusPolicy(Qt::NoFocus);
    m_practiceToggle->setMinimumWidth(112);
    auto *aiButton = new QPushButton(QStringLiteral("AI Score…"));
    connect(aiButton, &QPushButton::clicked, this, &MainWindow::openAiPanel);
    aiButton->setObjectName(QStringLiteral("AiButton"));
    aiButton->setToolTip(QStringLiteral("Ask an LLM for a score (LM Studio / llama.cpp / cloud)"));
    aiButton->setFocusPolicy(Qt::NoFocus);
    aiButton->setMinimumWidth(112);
    transportLayout->addWidget(m_playButton);
    transportLayout->addWidget(m_recButton);
    transportLayout->addWidget(m_stopButton);
    transportLayout->addWidget(m_practiceToggle);
    transportLayout->addWidget(aiButton);
    transportLayout->addStretch(1);
    transport->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    transport->setMinimumHeight(0);
    topLayout->addWidget(transport, 0);

    root->addWidget(top, 0);

    // ---- Falling notes -----------------------------------------------------
    m_waterfall = new WaterfallWidget;
    m_waterfall->setMinimumHeight(70);
    root->addWidget(m_waterfall, 2);

    // ---- Piano keyboard ----------------------------------------------------
    m_piano = new PianoKeyboardWidget;
    m_piano->setMinimumHeight(100);
    m_piano->setMaximumHeight(172);
    m_piano->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    root->addWidget(m_piano, 0);

    // ---- Bottom: staff, controls and song information ----------------------
    // In a scroll area so short windows scroll instead of overlapping the piano.
    auto *bottomScroll = new QScrollArea;
    bottomScroll->setWidgetResizable(true);
    bottomScroll->setFrameShape(QFrame::NoFrame);
    bottomScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    bottomScroll->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    root->addWidget(bottomScroll, 1);
    auto *bottom = new QWidget;
    bottom->setObjectName(QStringLiteral("BottomPanel"));
    bottomScroll->setWidget(bottom);
    auto *bottomLayout = new QHBoxLayout(bottom);
    bottomLayout->setContentsMargins(8, 6, 8, 8);
    bottomLayout->setSpacing(8);

    m_staff = new StaffWidget;
    m_staff->setMinimumWidth(200);
    m_staff->setMinimumHeight(120);
    bottomLayout->addWidget(m_staff, 5); // in bottomScroll

    m_controls = new ControlPanel;
    m_controls->setMinimumWidth(330);
    bottomLayout->addWidget(m_controls, 4);

    auto *info = new QWidget;
    info->setObjectName(QStringLiteral("InfoPanel"));
    info->setMinimumWidth(210);
    auto *infoLayout = new QVBoxLayout(info);
    infoLayout->setContentsMargins(16, 12, 16, 12);
    infoLayout->setSpacing(5);

    m_titleLabel = new QLabel(QStringLiteral("No score loaded"));
    m_titleLabel->setObjectName(QStringLiteral("SongTitle"));
    m_titleLabel->setWordWrap(false);
    m_authorLabel = new QLabel;
    m_authorLabel->setObjectName(QStringLiteral("SongAuthor"));
    m_metaLabel = new QLabel;
    m_metaLabel->setObjectName(QStringLiteral("SongMeta"));

    infoLayout->addWidget(m_titleLabel);
    infoLayout->addWidget(m_authorLabel);
    infoLayout->addWidget(m_metaLabel);
    infoLayout->addStretch(1);

    m_progress = new QSlider(Qt::Horizontal);
    m_progress->setObjectName(QStringLiteral("ProgressSlider"));
    m_progress->setRange(0, 1000);
    m_progress->setValue(0);
    m_progress->setFocusPolicy(Qt::NoFocus);
    infoLayout->addWidget(m_progress);

    m_timeLabel = new QLabel(QStringLiteral("0:00 / 0:00"));
    m_timeLabel->setObjectName(QStringLiteral("TimeLabel"));
    m_timeLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    infoLayout->addWidget(m_timeLabel);

    auto *volumeRow = new QHBoxLayout;
    volumeRow->setSpacing(8);
    auto *volumeLabel = new QLabel(QStringLiteral("Vol"));
    volumeLabel->setObjectName(QStringLiteral("PanelLabel"));
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setObjectName(QStringLiteral("VolumeSlider"));
    m_volume->setRange(0, 200);
    m_volume->setValue(100);
    m_volume->setFocusPolicy(Qt::NoFocus);
    m_volumeValueLabel = new QLabel(QStringLiteral("%1%").arg(m_volume->value()));
    m_volumeValueLabel->setObjectName(QStringLiteral("TimeLabel"));
    m_volumeValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_volumeValueLabel->setFixedWidth(48);
    volumeRow->addWidget(volumeLabel);
    volumeRow->addWidget(m_volume, 1);
    volumeRow->addWidget(m_volumeValueLabel);
    infoLayout->addLayout(volumeRow);

    bottomLayout->addWidget(info, 3);
    // root->addWidget(bottom, 1);

    setCentralWidget(central);

    // Show the computer keys on the piano keys.
    rebuildPianoLabels();

    auto *status = new QStatusBar;
    setStatusBar(status);
    auto *versionLabel = new QLabel(QStringLiteral("%1 %2")
                                        .arg(QString::fromLatin1(app::kName),
                                             QString::fromLatin1(app::kVersion)));
    versionLabel->setObjectName(QStringLiteral("PanelLabel"));
    status->addPermanentWidget(versionLabel);
    m_deviceLabel = new QLabel;
    m_deviceLabel->setObjectName(QStringLiteral("PanelLabel"));
    status->addPermanentWidget(m_deviceLabel);
    m_chordLabel = new QLabel("—"); m_chordLabel->setObjectName(QStringLiteral("PanelLabel")); status->addPermanentWidget(m_chordLabel);
    m_practiceLabel = new QLabel(""); status->addPermanentWidget(m_practiceLabel);
    status->showMessage(QStringLiteral("Ready"));
}

void MainWindow::buildMenus()
{
    // File ------------------------------------------------------------------
    QMenu *fileMenu = menuBar()->addMenu(QStringLiteral("File"));
    auto *openAction = fileMenu->addAction(QStringLiteral("&Open Score..."));
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &MainWindow::openFileDialog);
    auto *demoAction = fileMenu->addAction(QStringLiteral("Open &Demo Score"));
    demoAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    connect(demoAction, &QAction::triggered, this, [this] {
        if (openFile(QStringLiteral(":/demo/ode_to_joy.eop")))
            setStatus(QStringLiteral("Loaded bundled demo — Ode to Joy"));
    });

    fileMenu->addAction("Open Recent with favorites…", this, &MainWindow::openRecentWithFavorites);
    m_recentMenu = fileMenu->addMenu(QStringLiteral("Open &Recent"));
    rebuildRecentMenu();

    fileMenu->addSeparator();
    m_exportMidiAction = fileMenu->addAction(QStringLiteral("Export &MIDI..."));
    m_exportMidiAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    m_exportMidiAction->setEnabled(false);
    connect(m_exportMidiAction, &QAction::triggered, this, &MainWindow::exportMidi);

    m_exportWaveAction = fileMenu->addAction(QStringLiteral("Export &WAV..."));
    m_exportWaveAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    m_exportWaveAction->setEnabled(false);
    connect(m_exportWaveAction, &QAction::triggered, this, &MainWindow::exportWave);

    m_saveRecordingAction = fileMenu->addAction(QStringLiteral("&Save Recording..."));
    m_saveRecordingAction->setEnabled(false);
    connect(m_saveRecordingAction, &QAction::triggered, this, &MainWindow::saveRecording);

    fileMenu->addSeparator();
    auto *quitAction = fileMenu->addAction(QStringLiteral("&Quit"));
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

    // Audio -----------------------------------------------------------------
    QMenu *audioMenu = menuBar()->addMenu(QStringLiteral("Audio"));
    auto *restartAction = audioMenu->addAction(QStringLiteral("&Restart Audio"));
    connect(restartAction, &QAction::triggered, this, &MainWindow::restartAudio);
    m_loopAction = audioMenu->addAction(QStringLiteral("&Loop playback"));
    m_loopAction->setCheckable(true);
    m_loopAction->setShortcut(QKeySequence(Qt::Key_F8));
    connect(m_loopAction, &QAction::toggled, this, &MainWindow::toggleLoop);
    auto *panicAction = audioMenu->addAction(QStringLiteral("All notes off (panic)"));
    panicAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    connect(panicAction, &QAction::triggered, this, &MainWindow::panic);
    auto *toneAction = audioMenu->addAction(QStringLiteral("Tone shaping…"));
    toneAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+T")));
    connect(toneAction, &QAction::triggered, this, &MainWindow::showTonePanel);

    m_instrumentAction = audioMenu->addAction(QStringLiteral("Instrument…"));
    m_instrumentAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
    connect(m_instrumentAction, &QAction::triggered, this, &MainWindow::chooseProgram);
    m_deactivateInstrumentAction = audioMenu->addAction(QStringLiteral("Deactivate instrument (off)"));
    m_deactivateInstrumentAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+I")));
    m_deactivateInstrumentAction->setToolTip(QStringLiteral("Turn off the built-in instrument so external VSTi/plugins aren't doubled"));
    connect(m_deactivateInstrumentAction, &QAction::triggered, this, &MainWindow::deactivateInstrument);

    audioMenu->addAction("Tone presets…")->setShortcut(QKeySequence("Ctrl+Shift+T"));
    // wire presets to TonePanel via tone action already; presets are in TonePanel
    audioMenu->addAction("Load SoundFont / SFZ…", this, &MainWindow::loadSoundFont);
    auto *responseMenu = audioMenu->addMenu(QStringLiteral("Response (latency)"));
    responseMenu->setToolTip(QStringLiteral("Instant gives the fastest keyboard response; Stable avoids glitches while resizing"));
    m_latencyGroup = new QActionGroup(responseMenu);
    m_latencyGroup->setExclusive(true);
    for (int i = 0; i < 3; ++i) {
        auto *act = responseMenu->addAction(audio::AudioEngine::latencyProfileName(
            static_cast<audio::AudioEngine::LatencyProfile>(i)));
        act->setCheckable(true);
        act->setData(i);
        m_latencyGroup->addAction(act);
    }
    connect(m_latencyGroup, &QActionGroup::triggered, this, [this](QAction *act) {
        applyLatencyProfile(act->data().toInt());
    });
    auto *cycleAct = audioMenu->addAction(QStringLiteral("Cycle response (Ctrl+Shift+L)"));
    cycleAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")));
    connect(cycleAct, &QAction::triggered, this, &MainWindow::cycleLatencyProfile);
    audioMenu->addAction("Latency calibration…", this, &MainWindow::openLatency);
    audioMenu->addAction("MIDI Learn…", this, &MainWindow::openMidiLearn);
    audioMenu->addSeparator();
    m_metronomeAction = audioMenu->addAction(QStringLiteral("Metronome"));
    m_metronomeAction->setCheckable(true);
    m_metronomeAction->setShortcut(QKeySequence(Qt::Key_F9));
    connect(m_metronomeAction, &QAction::toggled, this, [this](bool on) {
        if (m_metronomeEnabled == on)
            return;
        toggleMetronome();
    });
    audioMenu->addSeparator();
    m_deviceInfoAction = audioMenu->addAction(QStringLiteral("Output: system default"));
    m_deviceInfoAction->setEnabled(false);

    // Keyboard --------------------------------------------------------------
    QMenu *keyboardMenu = menuBar()->addMenu(QStringLiteral("Keyboard"));
    m_showNoteNamesAction = keyboardMenu->addAction(QStringLiteral("Show &note names"));
    m_showNoteNamesAction->setCheckable(true);
    m_showNoteNamesAction->setChecked(true);
    connect(m_showNoteNamesAction, &QAction::toggled, this, [this](bool on) {
        m_showNoteNames = on;
        m_options.showNoteNames = on;
        m_piano->setShowNoteNames(on);
        m_keymap->setShowNoteLabels(on);
    });

    m_showDegreesAction = keyboardMenu->addAction(QStringLiteral("Show &degree names"));
    m_showDegreesAction->setCheckable(true);
    connect(m_showDegreesAction, &QAction::toggled, this, [this](bool on) {
        m_showDegrees = on;
        m_options.showDegrees = on;
        m_keymap->setShowDegrees(on);
    });

    m_scoreMappingAction = keyboardMenu->addAction(QStringLiteral("Use score &key mapping"));
    m_scoreMappingAction->setCheckable(true);
    m_scoreMappingAction->setChecked(true);
    connect(m_scoreMappingAction, &QAction::toggled, this, [this](bool on) {
        m_scoreMapping = on;
        m_options.scoreMapping = on;
        m_keymap->setUseDefaultLayout(!on || m_song.mappings.empty());
        rebuildPianoLabels();
    });

    keyboardMenu->addSeparator();
    m_leftHandAction = keyboardMenu->addAction(QStringLiteral("&Left hand"));
    m_leftHandAction->setCheckable(true);
    m_leftHandAction->setChecked(true);
    m_rightHandAction = keyboardMenu->addAction(QStringLiteral("&Right hand"));
    m_rightHandAction->setCheckable(true);
    m_rightHandAction->setChecked(true);

    auto applyHands = [this] {
        const bool left = m_leftHandAction->isChecked();
        const bool right = m_rightHandAction->isChecked();
        m_controls->setHands(left, right);
        m_player->setHands(left, right);
    };
    connect(m_leftHandAction, &QAction::toggled, this, [applyHands](bool) { applyHands(); });
    connect(m_rightHandAction, &QAction::toggled, this, [applyHands](bool) { applyHands(); });

    keyboardMenu->addSeparator();
    m_sustainLeftAction = keyboardMenu->addAction(QStringLiteral("Sustain left hand"));
    m_sustainLeftAction->setCheckable(true);
    m_sustainRightAction = keyboardMenu->addAction(QStringLiteral("Sustain right hand"));
    m_sustainRightAction->setCheckable(true);
    auto applySustain = [this] {
        const bool left = m_sustainLeftAction->isChecked();
        const bool right = m_sustainRightAction->isChecked();
        m_controls->setSustain(left, right);
        m_player->setSustain(left, right);
    };
    connect(m_sustainLeftAction, &QAction::toggled, this, [applySustain](bool) { applySustain(); });
    connect(m_sustainRightAction, &QAction::toggled, this, [applySustain](bool) { applySustain(); });

    // Settings --------------------------------------------------------------
    QMenu *settingsMenu = menuBar()->addMenu(QStringLiteral("Settings"));
    QMenu *themeMenu = settingsMenu->addMenu(QStringLiteral("Theme"));
    m_themeGroup = new QActionGroup(this);
    m_themeGroup->setExclusive(true);
    for (const QString &name : theme::names()) {
        auto *action = themeMenu->addAction(theme::displayName(name));
        action->setCheckable(true);
        action->setData(name);
        m_themeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, name] { applyTheme(name); });
    }

    settingsMenu->addSeparator();
    // Practice / View extras
    auto *viewMenu = menuBar()->addMenu("View");
    viewMenu->addAction("Piano Roll…", this, &MainWindow::openPianoRoll);
    m_aiAction = viewMenu->addAction("AI Score generator…", this, &MainWindow::openAiPanel);
    m_aiAction->setShortcut(QKeySequence("Ctrl+Shift+A"));
    m_practiceAction = viewMenu->addAction("Practice mode (Ctrl+P)");
    m_practiceAction->setCheckable(true);
    m_practiceAction->setShortcut(QKeySequence("Ctrl+P"));
    connect(m_practiceAction, &QAction::toggled, this, [this](bool on){ m_practiceToggle->setChecked(on); });
    viewMenu->addAction("Practice options…", this, &MainWindow::openPractice);
    viewMenu->addAction("Toggle fingering hints", this, &MainWindow::toggleFingering);
    auto *breathSub = viewMenu->addMenu("Breathing light");
    auto *breathToggle = breathSub->addAction("Breathing light");
    breathToggle->setCheckable(true);
    breathToggle->setShortcut(QKeySequence("Ctrl+Shift+B"));
    breathToggle->setToolTip("RGB breathing glow behind the piano keys");
    connect(breathToggle, &QAction::toggled, this, [this](bool on) {
        m_piano->setBreathingEnabled(on);
        QSettings().setValue("keyboard/breathingEnabled", on);
        setStatus(on ? QStringLiteral("Breathing light ON") : QStringLiteral("Breathing light OFF"));
    });
    auto *themeGroup = new QActionGroup(breathSub);
    themeGroup->setExclusive(true);
    for (int i = 0; i < PianoKeyboardWidget::breathingThemes().size(); ++i) {
        auto *act = breathSub->addAction(PianoKeyboardWidget::breathingThemes()[i]);
        act->setCheckable(true);
        act->setData(i);
        themeGroup->addAction(act);
    }
    connect(themeGroup, &QActionGroup::triggered, this, [this](QAction* act) {
        int idx = act->data().toInt();
        m_piano->setBreathingTheme(idx);
        QSettings().setValue("keyboard/breathingTheme", idx);
    });
    // Restore + group check + shortcut sync happens in loadSettings via applyOptions
    m_breathingAction = breathToggle;

    // ---- Window frame glow ------------------------------------------------
    auto *glowMenu = viewMenu->addMenu("Window glow");
    m_glowToggle = glowMenu->addAction("Window frame glow");
    m_glowToggle->setCheckable(true);
    m_glowToggle->setShortcut(QKeySequence("Ctrl+Shift+G"));
    m_glowToggle->setToolTip("Animated RGB glow around the app window, synced to the sound");
    m_glowGroup = new QActionGroup(glowMenu);
    m_glowGroup->setExclusive(true);
    const QStringList glowModes = WindowGlow::modeNames();
    for (int i = 0; i < glowModes.size(); ++i) {
        auto *act = glowMenu->addAction(glowModes[i]);
        act->setCheckable(true);
        act->setData(i);
        m_glowGroup->addAction(act);
    }
    connect(m_glowGroup, &QActionGroup::triggered, this, [this](QAction *act) {
        QSettings().setValue("glow/mode", act->data().toInt());
        applyGlowSettings();
    });
    connect(m_glowToggle, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("glow/enabled", on);
        applyGlowSettings();
    });
    glowMenu->addAction("Glow settings…", this, &MainWindow::openGlowSettings);
    viewMenu->addAction("Toggle overdub", this, &MainWindow::toggleOverdub);
    auto *scaleMenu = viewMenu->addMenu("Scale highlight");
    scaleMenu->addAction("No scale", this, [this]{ onScaleChanged(""); });
    scaleMenu->addAction("C major", this, [this]{ onScaleChanged("c_major"); });
    scaleMenu->addAction("A minor", this, [this]{ onScaleChanged("a_minor"); });
    scaleMenu->addAction("C pentatonic", this, [this]{ onScaleChanged("pent"); });
    scaleMenu->addAction("C blues", this, [this]{ onScaleChanged("blues"); });
    viewMenu->addSeparator();
    viewMenu->addAction("Export theme…", this, &MainWindow::exportTheme);
    viewMenu->addAction("Import theme…", this, &MainWindow::importTheme);
    // Help extras
    m_showWaterfallAction = settingsMenu->addAction(QStringLiteral("Show &falling notes"));
    m_showWaterfallAction->setCheckable(true);
    m_showWaterfallAction->setChecked(true);
    connect(m_showWaterfallAction, &QAction::toggled, this, [this](bool on) {
        m_showWaterfall = on;
        m_options.showWaterfall = on;
        m_waterfall->setVisible(on);
    });

    settingsMenu->addSeparator();
    auto *optionsAction = settingsMenu->addAction(QStringLiteral("&Options..."));
    optionsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(optionsAction, &QAction::triggered, this, &MainWindow::openSettings);
    settingsMenu->addSeparator();
    auto *resetAction = settingsMenu->addAction(QStringLiteral("&Reset all settings"));
    connect(resetAction, &QAction::triggered, this, [this] {
        if (QMessageBox::question(this, QStringLiteral("Reset settings"),
                                  QStringLiteral("Reset every saved preference?"))
            == QMessageBox::Yes) {
            QSettings().clear();
            QMessageBox::information(this, QStringLiteral("Reset settings"),
                                     QStringLiteral("Settings cleared. Restart the application to "
                                                    "return to the defaults."));
        }
    });

    rebuildPluginsMenu();

    // Help ------------------------------------------------------------------
    QMenu *helpMenu = menuBar()->addMenu(QStringLiteral("Help"));
    auto *shortcutsAction = helpMenu->addAction(QStringLiteral("&Keyboard shortcuts"));
    connect(shortcutsAction, &QAction::triggered, this, &MainWindow::showShortcuts);
    auto *checkUpd = helpMenu->addAction("Check for updates…"); connect(checkUpd,&QAction::triggered,this,&MainWindow::checkUpdates);
    auto *aboutAction = helpMenu->addAction(QStringLiteral("&About EveryonePiano Linux"));
    connect(aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::buildShortcuts()
{
    auto addShortcut = [this](const QKeySequence &sequence, auto slot) {
        auto *action = new QAction(this);
        action->setShortcut(sequence);
        action->setShortcutContext(Qt::WindowShortcut);
        connect(action, &QAction::triggered, this, slot);
        addAction(action);
    };
    addShortcut(QKeySequence(Qt::Key_F5), [this] { m_player->toggle(); });
    addShortcut(QKeySequence(Qt::Key_F6), [this] {
        m_player->stop();
        releaseAllUserNotes();
    });
    addShortcut(QKeySequence(Qt::Key_F7), [this] { toggleRecord(); });
    addShortcut(QKeySequence(Qt::Key_Space), [this] { m_player->toggle(); });
    addShortcut(QKeySequence(Qt::Key_Home), [this] {
        m_player->seek(0.0);
        m_staff->setPosition(0.0);
        m_waterfall->setPosition(0.0);
    });
}

void MainWindow::connectSignals()
{
    connect(m_player, &SongPlayer::positionChanged, this, &MainWindow::onPositionChanged);
    connect(m_player, &SongPlayer::playingChanged, this, &MainWindow::onPlayingChanged);
    connect(m_player, &SongPlayer::activeChanged, this, &MainWindow::onActiveChanged);
    connect(m_player, &SongPlayer::positionChanged, this, [this](double ms){ if(m_practice && m_practice->active()) m_practice->onPosition(ms); if(m_roll) m_roll->setPosition(ms); });
    connect(m_player, &SongPlayer::finished, this, [this] {
        setStatus(QStringLiteral("Playback finished"));
    });

    connect(m_piano, &PianoKeyboardWidget::notePressed, this,
            [this](int note, int velocity) {
                playUserNote(note, velocity, scanCodeForNote(note));
            });
    connect(m_piano, &PianoKeyboardWidget::noteReleased, this, &MainWindow::releaseUserNote);
    connect(m_keymap, &KeyboardMapWidget::notePressed, this,
            [this](int note, int velocity, uint8_t scanCode) {
                playUserNote(note, velocity, scanCode);
            });
    connect(m_keymap, &KeyboardMapWidget::noteReleased, this, &MainWindow::releaseUserNote);
    connect(m_keymap, &KeyboardMapWidget::contextMenuRequested,
            this, &MainWindow::showKeyContextMenu);
    connect(m_piano, &PianoKeyboardWidget::contextMenuRequested,
            this, &MainWindow::showPianoContextMenu);

    connect(m_playButton, &QPushButton::clicked, this, [this] { m_player->toggle(); });
    connect(m_stopButton, &QPushButton::clicked, this, [this] {
        m_player->stop();
        releaseAllUserNotes();
    });
    connect(m_recButton, &QPushButton::clicked, this, &MainWindow::toggleRecord);

    connect(m_progress, &QSlider::sliderPressed, this, [this] { m_seeking = true; });
    connect(m_progress, &QSlider::sliderReleased, this, [this] {
        m_seeking = false;
        if (m_song.ok())
            m_player->seek(m_song.durationMs * m_progress->value() / 1000.0);
    });
    connect(m_progress, &QSlider::valueChanged, this, [this](int value) {
        if (!m_seeking || !m_song.ok())
            return;
        const double position = m_song.durationMs * value / 1000.0;
        m_timeLabel->setText(QStringLiteral("%1 / %2")
                                 .arg(formatTime(position), formatTime(m_song.durationMs)));
    });

    connect(m_volume, &QSlider::valueChanged, this, [this](int value) {
        m_audio->setVolume(static_cast<float>(value) / 100.0f * 0.85f);
        m_options.volumePercent = value;
        if (m_volumeValueLabel)
            m_volumeValueLabel->setText(QStringLiteral("%1%").arg(value));
    });

    connect(m_midi, &MidiInput::notePressed, this, &MainWindow::onMidiNotePressed);
    connect(m_midi, &MidiInput::noteReleased, this, &MainWindow::onMidiNoteReleased);
    connect(m_midi, &MidiInput::controllerChanged, this, &MainWindow::onMidiController);
    connect(m_midi, &MidiInput::pitchBendChanged, this, [this](int v){ m_audio->setPitchBend(v); });
    connect(m_midi, &MidiInput::channelPressureChanged, this, [this](int v){ m_audio->setChannelPressure(v); });
    connect(m_midi, &MidiInput::polyAftertouchChanged, this, [this](int n,int v){ m_audio->setPolyAftertouch(n,v); });
    connect(m_midi, &MidiInput::programChanged, this, [this](int prog){ m_audio->setProgram(prog); });
    connect(m_midi, &MidiInput::bankChanged, this, [this](int){ /* bank not used for synth */ });
    connect(m_controls, &ControlPanel::masterOctaveChanged, this, &MainWindow::onMasterOctaveChanged);
    connect(m_controls, &ControlPanel::abSetA, this, [this](double){ requestAbSetA(m_player->positionMs()); });
    connect(m_controls, &ControlPanel::abSetB, this, [this](double){ requestAbSetB(m_player->positionMs()); });
    connect(m_controls, &ControlPanel::abClear, this, [this]{ m_abA=m_abB=-1; m_player->clearAbLoop(); m_controls->setAbLoop(-1,-1); });
    if(m_scaleBox){
        connect(m_scaleBox, &QComboBox::textActivated, this, [this](const QString& txt){ onScaleChanged(txt); setFocus(Qt::OtherFocusReason); });
        connect(m_scaleBox, &QComboBox::activated, this, [this](int){ setFocus(Qt::OtherFocusReason); });
    }
    connect(m_practiceToggle, &QPushButton::toggled, this, &MainWindow::togglePractice);
    connect(m_practice, &PracticeManager::statusChanged, this, [this](const QString& s){ if(m_practiceLabel) m_practiceLabel->setText(s); });
    connect(m_practice, &PracticeManager::expectedNotes, this, [this](const QSet<int>& n){
        QSet<int> transposed;
        for(int note: n){
            int tn = std::clamp(note + m_player->transpose() + (note < 60 ? m_player->leftOctave() : m_player->rightOctave()) * 12, 21, 108);
            transposed.insert(tn);
        }
        m_piano->setScaleHighlight(transposed);
    });
    connect(m_update, &UpdateChecker::updateAvailable, this, [this](const QString& v, const QString& url){ QMessageBox::information(this,"Update available", QString("Version %1 is available.\n%2").arg(v,url)); });
    connect(m_update, &UpdateChecker::upToDate, this, [this]{ setStatus("You are up to date"); });
    connect(m_midi, &MidiInput::error, this, [this](const QString &message) {
        setStatus(message);
    });
    connect(m_midi, &MidiInput::connectionChanged, this, [this](bool open) {
        if (open && !m_midi->currentPort().name.isEmpty())
            setStatus(QStringLiteral("MIDI connected: %1").arg(m_midi->currentPort().name));
    });

    connect(m_controls, &ControlPanel::transposeChanged, this,
            [this](int value) { m_player->setTranspose(value); syncTransposeVisuals(); });
    connect(m_controls, &ControlPanel::leftOctaveChanged, this,
            [this](int value) { m_player->setLeftOctave(value); syncTransposeVisuals(); });
    connect(m_controls, &ControlPanel::rightOctaveChanged, this,
            [this](int value) { m_player->setRightOctave(value); syncTransposeVisuals(); });
    connect(m_controls, &ControlPanel::leftDynamicsChanged, this,
            [this](int value) { m_player->setLeftDynamics(value); });
    connect(m_controls, &ControlPanel::rightDynamicsChanged, this,
            [this](int value) { m_player->setRightDynamics(value); });
    connect(m_controls, &ControlPanel::speedChanged, this,
            [this](int percent) { m_player->setSpeed(percent / 100.0); });
    connect(m_controls, &ControlPanel::sustainChanged, this,
            [this](bool left, bool right) {
                m_player->setSustain(left, right);
                QSignalBlocker blockLeft(m_sustainLeftAction);
                QSignalBlocker blockRight(m_sustainRightAction);
                m_sustainLeftAction->setChecked(left);
                m_sustainRightAction->setChecked(right);
            });
    connect(m_controls, &ControlPanel::handsChanged, this,
            [this](bool left, bool right) {
                m_player->setHands(left, right);
                QSignalBlocker blockLeft(m_leftHandAction);
                QSignalBlocker blockRight(m_rightHandAction);
                m_leftHandAction->setChecked(left);
                m_rightHandAction->setChecked(right);
            });
    connect(m_controls, &ControlPanel::metronomeChanged, this,
            [this](bool on, int bpm) {
                m_metronomeEnabled = on;
                m_metronomeBpm = bpm;
                m_options.metronome = on;
                m_options.metronomeBpm = bpm;
                m_audio->setMetronomeBpm(bpm);
                m_audio->setMetronomeEnabled(on);
                if (m_metronomeAction) {
                    QSignalBlocker blocker(m_metronomeAction);
                    m_metronomeAction->setChecked(on);
                }
                setStatus(on ? QStringLiteral("Metronome on · %1 BPM").arg(bpm)
                             : QStringLiteral("Metronome off"));
            });
}

void MainWindow::openFileDialog()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open Everyone Piano score"), defaultDirectory(),
        QStringLiteral("Everyone Piano scores (*.eop);;All files (*)"));
    if (!path.isEmpty())
        openFile(path);
}

bool MainWindow::openFile(const QString &path)
{
    // Own the path: addRecentFile() rewrites m_recentFiles below, which
    // reallocates the list and would otherwise leave `path` (a reference
    // into that storage) dangling -> use-after-free crash when the file
    // name is read again afterwards.
    const QString filePath = path;
    m_player->stop();
    releaseAllUserNotes();

    const bool isMidi = filePath.endsWith(QStringLiteral(".mid"), Qt::CaseInsensitive)
                        || filePath.endsWith(QStringLiteral(".midi"), Qt::CaseInsensitive);
    eop::Song song;
    if (isMidi) {
        QString importError;
        if (!midi::parseFile(filePath, song, &importError)) {
            QMessageBox::warning(this, QStringLiteral("Cannot open MIDI file"),
                                 QStringLiteral("%1\n\n%2")
                                     .arg(QFileInfo(filePath).fileName(), importError));
            return false;
        }
    } else {
        song = eop::parseFile(filePath, false);
        if (!song.ok())
            song = eop::parseFile(filePath, true);
    }
    if (!song.ok()) {
        QMessageBox::warning(this, QStringLiteral("Cannot open score"),
                             QStringLiteral("%1\n\n%2\n%3")
                                 .arg(QFileInfo(filePath).fileName(),
                                      eop::kindName(song.kind), song.error));
        return false;
    }

    m_song = song;
    m_currentPath = filePath;
    const bool embedded = filePath.startsWith(QLatin1Char(':'));
    if (!embedded) {
        QSettings().setValue(QStringLiteral("last/directory"),
                             QFileInfo(filePath).absolutePath());
    }

    m_player->setSong(m_song);
    m_staff->setSong(m_song);
    syncTransposeVisuals();
    m_waterfall->setSong(m_song);
    syncTransposeVisuals();
    m_waterfall->setPosition(0.0);
    m_waterfall->setVisible(m_showWaterfall);
    m_staff->setPosition(0.0);
    m_keymap->setSongMappings(m_song.mappings);
    m_keymap->setUseDefaultLayout(!m_scoreMapping || m_song.mappings.empty());
    m_keymap->setShowDegrees(m_showDegrees);

    // Adopt the score's tempo for the metronome unless the user overrode it.
    if (m_song.header.tempo > 0) {
        m_metronomeBpm = std::clamp(static_cast<int>(std::lround(m_song.header.tempo)), 40, 240);
        m_options.metronomeBpm = m_metronomeBpm;
        m_controls->setMetronome(m_metronomeEnabled, m_metronomeBpm);
        m_audio->setMetronomeBpm(m_metronomeBpm);
        m_audio->setMetronomeBeatsPerBar(
            std::clamp(static_cast<int>(m_song.header.numerator), 1, 16));
    }

    updateSongInfo();
    rebuildPianoLabels();
    if (!embedded)
        addRecentFile(filePath);

    int noteCount = 0;
    for (const auto &event : m_song.events)
        noteCount += event.isNoteOn() ? 1 : 0;

    const QString kindText = m_song.fromMidi
        ? QStringLiteral("MIDI")
        : QStringLiteral("EOP v%1").arg(m_song.header.version);
    QString message = QStringLiteral("Loaded %1 · %2 · %3 notes · %4")
                          .arg(QFileInfo(filePath).fileName())
                          .arg(kindText)
                          .arg(noteCount)
                          .arg(formatTime(m_song.durationMs));
    if (!m_song.warnings.empty()) {
        int skipped = 0;
        for (const auto &warning : m_song.warnings)
            skipped += warning.count;
        message += QStringLiteral(" · %1 unmapped key events skipped").arg(skipped);
    }
    setStatus(message);
    return true;
}

void MainWindow::openStartupScore()
{
    // Always start with a clean, empty session.  Settings, the theme and the
    // recent-files list are restored, but no score is opened automatically -
    // reopening whatever was last playing was surprising and slowed start-up.
    m_player->stop();
    m_song = eop::Song{};
    m_currentPath.clear();
    m_player->setSong(m_song);
    m_staff->clearSong();
    m_waterfall->clearSong();
    m_staff->setPosition(0.0);
    m_waterfall->setPosition(0.0);
    updateSongInfo();
    setStatus(QStringLiteral("Ready — open a score or pick one from File → Open Recent"));
}

void MainWindow::updateSongInfo()
{
    if (!m_song.ok()) {
        m_titleLabel->setText(QStringLiteral("No score loaded"));
        m_authorLabel->clear();
        m_metaLabel->clear();
        m_timeLabel->setText(QStringLiteral("0:00 / 0:00"));
        m_progress->setValue(0);
        m_exportMidiAction->setEnabled(false);
        m_exportWaveAction->setEnabled(false);
        setWindowTitle(QString::fromLatin1(app::kName));
        return;
    }

    QString title = m_song.header.title.trimmed();
    if (title.isEmpty())
        title = QFileInfo(m_currentPath).completeBaseName();
    const QString elided = m_titleLabel->fontMetrics().elidedText(
        title, Qt::ElideRight, 300);
    m_titleLabel->setText(elided);
    m_titleLabel->setToolTip(title);

    m_authorLabel->setText(m_song.header.author.trimmed().isEmpty()
                               ? QStringLiteral("Unknown artist")
                               : m_song.header.author.trimmed());

    int noteCount = 0;
    for (const auto &event : m_song.events)
        noteCount += event.isNoteOn() ? 1 : 0;
    const QString kindText = m_song.fromMidi
        ? QStringLiteral("MIDI")
        : QStringLiteral("EOP v%1").arg(m_song.header.version);
    m_metaLabel->setText(QStringLiteral("%1 · %2 notes · %3")
                             .arg(kindText)
                             .arg(noteCount)
                             .arg(formatTime(m_song.durationMs)));
    m_timeLabel->setText(QStringLiteral("0:00 / %1").arg(formatTime(m_song.durationMs)));
    m_progress->setValue(0);
    m_exportMidiAction->setEnabled(true);
    m_exportWaveAction->setEnabled(true);
    setWindowTitle(QStringLiteral("%1 — %2").arg(title, QString::fromLatin1(app::kName)));
}

void MainWindow::onPositionChanged(double ms)
{
    if (!m_song.ok())
        return;

    if (!m_seeking) {
        const int value = m_song.durationMs > 0.0
                              ? static_cast<int>(std::clamp(ms / m_song.durationMs, 0.0, 1.0) * 1000.0)
                              : 0;
        QSignalBlocker blocker(m_progress);
        m_progress->setValue(value);
    }
    m_timeLabel->setText(QStringLiteral("%1 / %2")
                             .arg(formatTime(ms), formatTime(m_song.durationMs)));

    if (m_uiClock.elapsed() >= 32 || !m_player->isPlaying()) {
        m_uiClock.restart();
        m_staff->setPosition(ms);
        m_waterfall->setPosition(ms);
        m_staff->setActiveNotes(m_player->activeNotes());
    }
}

void MainWindow::onPlayingChanged(bool playing)
{
    m_playButton->setText(playing ? QStringLiteral("\u23F8  Pause")
                                  : QStringLiteral("\u25B6  Play"));
    m_waterfall->setPlaying(playing);
    m_staff->setPlaying(playing);
    if (playing)
        m_audio->resetMetronome();
    setStatus(playing ? QStringLiteral("Playing") : QStringLiteral("Paused"));
}

void MainWindow::onActiveChanged()
{
    QSet<int> all = m_userNotes;
    for(int n: m_player->activeNotes()) all.insert(n);
    QString ch = music::chordName(all);
    if(m_chordLabel && !ch.isEmpty()) m_chordLabel->setText(ch);
    refreshHighlights();
}

void MainWindow::refreshHighlights()
{
    const QSet<int> playback = m_player->activeNotes();
    m_piano->setUserNotes(m_userNotes);
    m_piano->setPlaybackNotes(playback);

    QSet<uint8_t> scanCodes = m_player->activeScanCodes();
    for (const uint8_t scanCode : m_userScanCodes)
        scanCodes.insert(scanCode);
    m_keymap->setActiveScanCodes(scanCodes);
    m_staff->setActiveNotes(playback);
}

void MainWindow::syncTransposeVisuals()
{
    if (m_waterfall) m_waterfall->setTranspose(m_player->transpose(), m_player->leftOctave(), m_player->rightOctave());
    if (m_staff) m_staff->setTranspose(m_player->transpose(), m_player->leftOctave(), m_player->rightOctave());
}

void MainWindow::rebuildPianoLabels()
{
    QMap<int, QString> labels;
    if (!m_customMapping.isEmpty()) {
        for (auto it = m_customMapping.constBegin(); it != m_customMapping.constEnd(); ++it)
            labels.insert(it.value(), keys::scanCodeLabel(it.key()));
    } else if (m_scoreMapping && m_song.ok() && !m_song.mappings.empty()) {
        QMap<int, uint8_t> noteToScan;
        for (const auto &[scanCode, notes] : m_song.mappings) {
            const bool upper = scanCode >= 0x02 && scanCode <= 0x1B;
            for (const uint8_t note : notes) {
                auto it = noteToScan.find(note);
                if (it == noteToScan.end()) {
                    noteToScan.insert(note, scanCode);
                    continue;
                }
                const bool existingUpper = it.value() >= 0x02 && it.value() <= 0x1B;
                if ((note >= 60 && upper && !existingUpper)
                    || (note < 60 && !upper && existingUpper)) {
                    it.value() = scanCode;
                }
            }
        }
        for (auto it = noteToScan.constBegin(); it != noteToScan.constEnd(); ++it)
            labels.insert(it.key(), keys::scanCodeLabel(it.value()));
    } else {
        for (auto it = keys::defaultLayout().constBegin();
             it != keys::defaultLayout().constEnd(); ++it) {
            if (labels.contains(it.value()))
                continue;
            const uint8_t scanCode = keys::preferredScanCodeForNote(it.value());
            if (scanCode != 0)
                labels.insert(it.value(), keys::scanCodeLabel(scanCode));
        }
    }
    m_piano->setNoteLabels(labels);
}

void MainWindow::playUserNote(int note, int velocity, uint8_t scanCode)
{
    if (note < 0 || note > 127)
        return;
    if (m_userNotes.contains(note)) {
        m_audio->noteOff(m_userPlayedNotes.value(note, note));
        m_userPlayedNotes.remove(note);
    }

    m_userNotes.insert(note);
    m_userScanCodes.insert(note, scanCode);
    int playNote = std::clamp(note + m_masterOctave*12, 0, 127);
    m_userPlayedNotes.insert(note, playNote);
    m_audio->noteOn(playNote, std::clamp(velocity, 1, 127));
    if(m_practice && m_practice->active()) m_practice->onUserNoteOn(note, velocity);

    if (m_recording)
        recordEvent(m_recordClock.elapsed(), 0x90, note,
                    std::clamp(velocity, 1, 127), scanCode);
    refreshHighlights();
}

void MainWindow::releaseUserNote(int note)
{
    if (!m_userNotes.contains(note))
        return;
    const int playNote = m_userPlayedNotes.take(note); // use pitch actually played
    m_userNotes.remove(note);
    const uint8_t scanCode = m_userScanCodes.take(note);
    m_audio->noteOff(playNote);
    if (m_recording)
        recordEvent(m_recordClock.elapsed(), 0x80, note, 0, scanCode);
    refreshHighlights();
}

void MainWindow::releaseAllUserNotes()
{
    const QSet<int> notes = m_userNotes;
    for (const int note : notes)
        releaseUserNote(note);
}

void MainWindow::recordEvent(double timeMs, uint8_t status, int note, int velocity,
                             uint8_t scanCode)
{
    if (!m_recording)
        return;
    eop::NoteEvent event;
    event.timeMs = timeMs;
    event.status = status;
    event.note = static_cast<uint8_t>(note);
    event.velocity = static_cast<uint8_t>(velocity);
    event.channel = 0;
    event.scanCode = scanCode;
    m_recordedEvents.push_back(event);
}

void MainWindow::toggleRecord()
{
    if (m_recording) {
        m_recording = false;
        m_recButton->setProperty("recording", false);
        repolish(m_recButton);
        m_recButton->setText(QStringLiteral("\u25CF  Record"));
        if (m_recordedEvents.empty()) {
            setStatus(QStringLiteral("Recording stopped — nothing captured"));
            return;
        }
        m_saveRecordingAction->setEnabled(true);
        setStatus(QStringLiteral("Recording stopped — %1 events")
                      .arg(m_recordedEvents.size()));
        saveRecording();
        return;
    }

    m_player->stop();
    releaseAllUserNotes();
    m_recordedEvents.clear();
    if(m_overdub && m_song.ok()) m_recordedEvents = m_song.events;
    m_recordClock.start();
    m_recording = true;
    m_recButton->setProperty("recording", true);
    repolish(m_recButton);
    m_recButton->setText(QStringLiteral("\u25A0  Stop Rec"));
    setStatus(QStringLiteral("Recording… play the computer keyboard or click the piano"));
}

void MainWindow::saveRecording()
{
    if (m_recordedEvents.empty())
        return;

    const QString suggested = defaultDirectory() + QStringLiteral("/recording.eop");
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Save recording"), suggested,
        QStringLiteral("Scores (*.eop *.mid *.midi);;MIDI files (*.mid *.midi);;Everyone Piano scores (*.eop)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".eop"), Qt::CaseInsensitive))
        path += QStringLiteral(".eop");

    eop::WriteOptions options;
    options.version = 301;
    options.tempo = m_song.ok() && m_song.header.tempo > 0 ? m_song.header.tempo : 96;
    options.numerator = m_song.ok() && m_song.header.numerator > 0 ? m_song.header.numerator : 4;
    options.denominator = m_song.ok() && m_song.header.denominator > 0 ? m_song.header.denominator : 4;
    options.title = QFileInfo(path).completeBaseName();
    options.author = QString::fromLatin1(app::kName);

    QString error;
    if (!eop::writeFile(path, options, m_recordedEvents, &error)) {
        QMessageBox::warning(this, QStringLiteral("Cannot save recording"), error);
        return;
    }
    QSettings().setValue(QStringLiteral("last/directory"), QFileInfo(path).absolutePath());
    setStatus(QStringLiteral("Saved recording to %1").arg(path));
}

void MainWindow::exportMidi()
{
    if (!m_song.ok())
        return;
    const QString base = m_currentPath.isEmpty()
                             ? defaultDirectory() + QStringLiteral("/score")
                             : QFileInfo(m_currentPath).absolutePath() + QLatin1Char('/')
                                   + QFileInfo(m_currentPath).completeBaseName();
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export MIDI"), base + QStringLiteral(".mid"),
        QStringLiteral("MIDI files (*.mid *.midi)"));
    if (path.isEmpty())
        return;
    if (!path.contains(QLatin1Char('.')))
        path += QStringLiteral(".mid");

    QString error;
    if (!midi::writeFile(path, m_song, &error)) {
        QMessageBox::warning(this, QStringLiteral("Cannot export MIDI"), error);
        return;
    }
    setStatus(QStringLiteral("Exported MIDI to %1").arg(path));
}

void MainWindow::exportWave()
{
    if (!m_song.ok())
        return;
    const QString base = m_currentPath.isEmpty()
                             ? defaultDirectory() + QStringLiteral("/score")
                             : QFileInfo(m_currentPath).absolutePath() + QLatin1Char('/')
                                   + QFileInfo(m_currentPath).completeBaseName();
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export WAV"), base + QStringLiteral(".wav"),
        QStringLiteral("Wave audio (*.wav)"));
    if (path.isEmpty())
        return;
    if (!path.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive))
        path += QStringLiteral(".wav");

    QApplication::setOverrideCursor(Qt::WaitCursor);
    setStatus(QStringLiteral("Rendering audio…"));
    QApplication::processEvents();

    wave::Options exportOptions;
    exportOptions.volume = m_audio->volume();
    exportOptions.preset = m_audio->preset();
    exportOptions.tuning = m_audio->tuning();
    exportOptions.transpose = m_player->transpose();
    exportOptions.leftOctave = m_player->leftOctave();
    exportOptions.rightOctave = m_player->rightOctave();
    exportOptions.leftDynamics = m_player->leftDynamics();
    exportOptions.rightDynamics = m_player->rightDynamics();
    exportOptions.leftHandEnabled = m_player->leftHandEnabled();
    exportOptions.rightHandEnabled = m_player->rightHandEnabled();
    exportOptions.speed = m_player->speed();
    QString error;
    const bool ok = wave::writeFile(path, m_song, exportOptions, &error);
    QApplication::restoreOverrideCursor();

    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Cannot export WAV"), error);
        setStatus(QStringLiteral("WAV export failed"));
        return;
    }
    setStatus(QStringLiteral("Exported WAV to %1 (with current preset/transpose/speed/hands)").arg(path));
    QMessageBox::information(this, QStringLiteral("Export complete"),
                             QStringLiteral("Audio written to:\n%1").arg(path));
}

void MainWindow::restartAudio()
{
    m_audio->stop();
    if (m_audio->start())
        setStatus(QStringLiteral("Audio restarted (%1 ms)").arg(m_audio->bufferDuration()));
    else
        setStatus(QStringLiteral("Audio error: %1 — raise Delay(ms) or pick another output")
                      .arg(m_audio->lastError()));
    updateDeviceLabel();
}

void MainWindow::toggleMetronome()
{
    m_metronomeEnabled = !m_metronomeEnabled;
    m_options.metronome = m_metronomeEnabled;
    m_options.metronomeBpm = m_metronomeBpm;
    m_controls->setMetronome(m_metronomeEnabled, m_metronomeBpm);
    m_audio->setMetronomeBpm(m_metronomeBpm);
    m_audio->setMetronomeEnabled(m_metronomeEnabled);
    if (m_metronomeAction) {
        QSignalBlocker blocker(m_metronomeAction);
        m_metronomeAction->setChecked(m_metronomeEnabled);
    }
    setStatus(m_metronomeEnabled
                  ? QStringLiteral("Metronome on · %1 BPM").arg(m_metronomeBpm)
                  : QStringLiteral("Metronome off"));
}

void MainWindow::toggleLoop()
{
    m_loopEnabled = !m_loopEnabled;
    m_options.loop = m_loopEnabled;
    m_player->setLoop(m_loopEnabled);
    if (m_loopAction) {
        QSignalBlocker blocker(m_loopAction);
        m_loopAction->setChecked(m_loopEnabled);
    }
    setStatus(m_loopEnabled ? QStringLiteral("Loop on") : QStringLiteral("Loop off"));
}

void MainWindow::panic()
{
    releaseAllUserNotes();
    m_audio->allNotesOff();
    m_audio->panic();
    setStatus(QStringLiteral("All notes off"));
}

void MainWindow::addPerformanceActions(QMenu &menu)
{
    QMenu *transpose = menu.addMenu(QStringLiteral("Transpose"));
    transpose->addAction(QStringLiteral("Up one semitone"), this, [this] {
        m_controls->setTranspose(std::min(12, m_player->transpose() + 1));
    });
    transpose->addAction(QStringLiteral("Down one semitone"), this, [this] {
        m_controls->setTranspose(std::max(-12, m_player->transpose() - 1));
    });
    transpose->addAction(QStringLiteral("Reset to concert pitch"), this, [this] {
        m_controls->setTranspose(0);
    });

    QMenu *octave = menu.addMenu(QStringLiteral("Octave"));
    octave->addAction(QStringLiteral("Left hand up"), this, [this] {
        m_controls->setLeftOctave(std::min(2, m_player->leftOctave() + 1));
    });
    octave->addAction(QStringLiteral("Left hand down"), this, [this] {
        m_controls->setLeftOctave(std::max(-2, m_player->leftOctave() - 1));
    });
    octave->addAction(QStringLiteral("Right hand up"), this, [this] {
        m_controls->setRightOctave(std::min(2, m_player->rightOctave() + 1));
    });
    octave->addAction(QStringLiteral("Right hand down"), this, [this] {
        m_controls->setRightOctave(std::max(-2, m_player->rightOctave() - 1));
    });
    octave->addSeparator();
    octave->addAction(QStringLiteral("Reset both hands"), this, [this] {
        m_controls->setLeftOctave(0);
        m_controls->setRightOctave(0);
    });

    QMenu *dynamics = menu.addMenu(QStringLiteral("Dynamics"));
    dynamics->addAction(QStringLiteral("Left hand louder"), this, [this] {
        m_controls->setLeftDynamics(std::min(127, m_player->leftDynamics() + 10));
    });
    dynamics->addAction(QStringLiteral("Left hand softer"), this, [this] {
        m_controls->setLeftDynamics(std::max(0, m_player->leftDynamics() - 10));
    });
    dynamics->addAction(QStringLiteral("Right hand louder"), this, [this] {
        m_controls->setRightDynamics(std::min(127, m_player->rightDynamics() + 10));
    });
    dynamics->addAction(QStringLiteral("Right hand softer"), this, [this] {
        m_controls->setRightDynamics(std::max(0, m_player->rightDynamics() - 10));
    });
    dynamics->addSeparator();
    dynamics->addAction(QStringLiteral("Reset both hands"), this, [this] {
        m_controls->setLeftDynamics(70);
        m_controls->setRightDynamics(100);
    });

    QMenu *sustain = menu.addMenu(QStringLiteral("Sustain"));
    auto *leftSustain = sustain->addAction(QStringLiteral("Left hand"));
    leftSustain->setCheckable(true);
    leftSustain->setChecked(m_player->sustainLeft());
    connect(leftSustain, &QAction::triggered, this, [this](bool on) {
        const bool right = m_player->sustainRight();
        m_player->setSustain(on, right);
        m_controls->setSustain(on, right);
        QSignalBlocker blocker(m_sustainLeftAction);
        m_sustainLeftAction->setChecked(on);
    });
    auto *rightSustain = sustain->addAction(QStringLiteral("Right hand"));
    rightSustain->setCheckable(true);
    rightSustain->setChecked(m_player->sustainRight());
    connect(rightSustain, &QAction::triggered, this, [this](bool on) {
        const bool left = m_player->sustainLeft();
        m_player->setSustain(left, on);
        m_controls->setSustain(left, on);
        QSignalBlocker blocker(m_sustainRightAction);
        m_sustainRightAction->setChecked(on);
    });
    sustain->addSeparator();
    sustain->addAction(QStringLiteral("Release all"), this, [this] {
        m_player->setSustain(false, false);
        m_controls->setSustain(false, false);
        QSignalBlocker leftBlocker(m_sustainLeftAction);
        QSignalBlocker rightBlocker(m_sustainRightAction);
        m_sustainLeftAction->setChecked(false);
        m_sustainRightAction->setChecked(false);
    });

    QMenu *hands = menu.addMenu(QStringLiteral("Hands"));
    auto *leftHand = hands->addAction(QStringLiteral("Play left hand"));
    leftHand->setCheckable(true);
    leftHand->setChecked(m_player->leftHandEnabled());
    connect(leftHand, &QAction::triggered, this, [this](bool on) {
        const bool right = m_player->rightHandEnabled();
        m_player->setHands(on, right);
        m_controls->setHands(on, right);
        QSignalBlocker blocker(m_leftHandAction);
        m_leftHandAction->setChecked(on);
    });
    auto *rightHand = hands->addAction(QStringLiteral("Play right hand"));
    rightHand->setCheckable(true);
    rightHand->setChecked(m_player->rightHandEnabled());
    connect(rightHand, &QAction::triggered, this, [this](bool on) {
        const bool left = m_player->leftHandEnabled();
        m_player->setHands(left, on);
        m_controls->setHands(left, on);
        QSignalBlocker blocker(m_rightHandAction);
        m_rightHandAction->setChecked(on);
    });

    menu.addSeparator();
    menu.addAction(QStringLiteral("Play / Pause"), this, [this] { m_player->toggle(); });
    menu.addAction(QStringLiteral("Stop"), this, [this] {
        m_player->stop();
        releaseAllUserNotes();
    });
    menu.addAction(QStringLiteral("Record"), this, &MainWindow::toggleRecord);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Reset keyboard settings"), this, [this] {
        m_controls->setTranspose(0);
        m_controls->setLeftOctave(0);
        m_controls->setRightOctave(0);
        m_controls->setLeftDynamics(70);
        m_controls->setRightDynamics(100);
        m_controls->setSustain(false, false);
        m_player->setSustain(false, false);
        m_controls->setHands(true, true);
        m_player->setHands(true, true);
        setStatus(QStringLiteral("Keyboard settings reset"));
    });
    menu.addAction(QStringLiteral("Options..."), this, &MainWindow::openSettings);
}

void MainWindow::showKeyContextMenu(const QPoint &globalPos, uint8_t scanCode,
                                    const std::vector<int> &notes)
{
    QMenu menu(this);
    QString title = keys::scanCodeLabel(scanCode);
    if (!notes.empty()) {
        QStringList parts;
        for (const int note : notes)
            parts << keys::noteName(note);
        title += QStringLiteral("  →  %1").arg(parts.join(QStringLiteral(" / ")));
    }
    auto *header = menu.addAction(title);
    header->setEnabled(false);

    if (!notes.empty()) {
        menu.addAction(QStringLiteral("Play this note"), this, [this, notes] {
            for (const int note : notes)
                playUserNote(note, 100, scanCodeForNote(note));
            QTimer::singleShot(500, this, [this, notes] {
                for (const int note : notes)
                    releaseUserNote(note);
            });
        });
    }
    menu.addSeparator();
    addPerformanceActions(menu);
    menu.addSeparator();
    menu.addAction(m_showNoteNamesAction);
    menu.addAction(m_showDegreesAction);
    menu.addAction(m_scoreMappingAction);

    menu.exec(globalPos);
}

void MainWindow::showPianoContextMenu(const QPoint &globalPos, int midiNote)
{
    QMenu menu(this);
    auto *header = menu.addAction(QStringLiteral("%1  ·  %2")
                                      .arg(keys::noteName(midiNote),
                                           keys::degreeName(midiNote)));
    header->setEnabled(false);
    menu.addAction(QStringLiteral("Play this note"), this, [this, midiNote] {
        playUserNote(midiNote, 100, scanCodeForNote(midiNote));
        QTimer::singleShot(500, this, [this, midiNote] {
            releaseUserNote(midiNote);
        });
    });
    menu.addSeparator();
    addPerformanceActions(menu);
    menu.exec(globalPos);
}

void MainWindow::setSpaceSustain(bool on)
{
    if (m_spaceSustain == on)
        return;
    m_spaceSustain = on;
    if (on) {
        m_sustainLeftBeforeSpace = m_player->sustainLeft();
        m_sustainRightBeforeSpace = m_player->sustainRight();
        m_player->setSustain(true, true);
        m_controls->setSustain(true, true);
    } else {
        m_player->setSustain(m_sustainLeftBeforeSpace, m_sustainRightBeforeSpace);
        m_controls->setSustain(m_sustainLeftBeforeSpace, m_sustainRightBeforeSpace);
    }
}

void MainWindow::openSettings()
{
    SettingsDialog dialog(m_options, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_options = dialog.settings();
    applyOptions();
    saveSettings();
    setStatus(QStringLiteral("Settings applied"));
}

void MainWindow::applyOptions()
{
    // ---- Audio ------------------------------------------------------------
    // Restart the device at most once: stopping first stops both setters
    // from auto-restarting, so a device+buffer change does not gap the audio.
    const bool wasRunning = m_audio->isRunning();
    const bool audioChanged = m_audio->requestedDeviceName() != m_options.deviceName
                              || m_audio->bufferDuration() != m_options.bufferMs;
    if (wasRunning && audioChanged)
        m_audio->stop();
    m_audio->setDeviceName(m_options.deviceName);
    m_audio->setBufferDuration(std::clamp(m_options.bufferMs, 30, 500));
    {
        const int savedProfile = QSettings().value("options/latencyProfile", 1).toInt();
        applyLatencyProfile(std::clamp(savedProfile, 0, 2));
    }
    if (!m_audio->isRunning()) {
        if (!m_audio->start()) {
            setStatus(QStringLiteral("Audio unavailable: %1 — try Audio > Restart Audio or a higher Delay(ms)")
                          .arg(m_audio->lastError()));
        }
    }

    if (m_volume->value() != m_options.volumePercent) {
        QSignalBlocker blocker(m_volume);
        m_volume->setValue(std::clamp(m_options.volumePercent, 0, 200));
    }
    m_audio->setVolume(m_options.volumePercent / 100.0f * 0.85f);
    if (m_volumeValueLabel)
        m_volumeValueLabel->setText(QStringLiteral("%1%").arg(m_options.volumePercent));

    m_metronomeEnabled = m_options.metronome;
    m_metronomeBpm = std::clamp(m_options.metronomeBpm, 40, 240);
    m_controls->setMetronome(m_metronomeEnabled, m_metronomeBpm);
    m_audio->setMetronomeBpm(m_metronomeBpm);
    m_audio->setMetronomeEnabled(m_metronomeEnabled);
    if (m_metronomeAction) {
        QSignalBlocker blocker(m_metronomeAction);
        m_metronomeAction->setChecked(m_metronomeEnabled);
    }

    m_audio->setSynthEnabled(m_options.preset != -2);
    updateInstrumentAction();
    if (m_options.preset >= 0)
        m_audio->setPreset(m_options.preset);
    m_audio->setProgram(m_audio->program() >= 0 ? m_audio->program() : m_options.program);
    m_audio->setTuning(m_options.tuning);
    m_audio->setTone(m_options.tone);

    // ---- Interface --------------------------------------------------------
    applyTheme(m_options.theme);

    m_showNoteNames = m_options.showNoteNames;
    m_showDegrees = m_options.showDegrees;
    m_showWaterfall = m_options.showWaterfall;
    m_scoreMapping = m_options.scoreMapping;

    {
        QSignalBlocker blocker(m_showNoteNamesAction);
        m_showNoteNamesAction->setChecked(m_showNoteNames);
    }
    {
        QSignalBlocker blocker(m_showDegreesAction);
        m_showDegreesAction->setChecked(m_showDegrees);
    }
    {
        QSignalBlocker blocker(m_showWaterfallAction);
        m_showWaterfallAction->setChecked(m_showWaterfall);
    }
    {
        QSignalBlocker blocker(m_scoreMappingAction);
        m_scoreMappingAction->setChecked(m_scoreMapping);
    }
    m_piano->setShowNoteNames(m_showNoteNames);
    m_keymap->setShowNoteLabels(m_showNoteNames);
    m_keymap->setShowDegrees(m_showDegrees);
    m_keymap->setUseDefaultLayout(!m_scoreMapping || m_song.mappings.empty());
    m_waterfall->setVisible(m_showWaterfall);
    rebuildPianoLabels();

    // ---- Keypress effects -------------------------------------------------
    const QColor left = m_options.leftColor;
    const QColor right = m_options.rightColor;
    m_piano->setHandColors(left, right);
    m_keymap->setHandColors(left, right);
    m_waterfall->setHandColors(left, right);
    m_staff->setHandColors(left, right);
    // Breathing-light keyboard theme (persisted separately from app theme)
    {
        bool breathOn = QSettings().value("keyboard/breathingEnabled", false).toBool();
        int breathTheme = QSettings().value("keyboard/breathingTheme", 0).toInt();
        m_piano->setBreathingTheme(breathTheme);
        m_piano->setBreathingEnabled(breathOn);
        if (m_breathingAction) {
            QSignalBlocker blocker(m_breathingAction);
            m_breathingAction->setChecked(breathOn);
        }
        // Check the right theme radio in the View > Breathing light group
        if (auto *bar = menuBar()) {
            if (auto *vm = bar->findChild<QMenu*>(QStringLiteral("View"))) {
                // group lives under View > Breathing light; find its action group
                for (auto *act : vm->actions()) {
                    if (auto *sub = act->menu()) {
                        for (auto *ga : sub->actions()) {
                            // radio items are those with data int and checkable
                            if (ga->isCheckable() && ga->data().isValid() && ga->data().toInt() == breathTheme)
                                ga->setChecked(true);
                        }
                    }
                }
            }
        }
    }
    applyGlowSettings();
    m_piano->setEffectsEnabled(m_options.effectsEnabled);
    m_piano->setOuterGlow(m_options.outerGlow);
    m_piano->setFadeOut(m_options.fadeOut);
    m_waterfall->setEffectsEnabled(m_options.effectsEnabled);
    m_waterfall->setOuterGlow(m_options.outerGlow);
    m_waterfall->setFadeOut(m_options.fadeOut);

    m_waterfall->setBackgroundImage(
        m_options.backgroundEnabled ? m_options.backgroundPath : QString(),
        m_options.backgroundStretch, m_options.backgroundOpacity);

    // ---- Gaming mode ------------------------------------------------------
    const bool above = m_options.backgroundMode;
    const bool currentlyAbove = windowFlags().testFlag(Qt::WindowStaysOnTopHint);
    if (above != currentlyAbove) {
        Qt::WindowFlags flags = windowFlags();
        if (above)
            flags |= Qt::WindowStaysOnTopHint;
        else
            flags &= ~Qt::WindowStaysOnTopHint;
        setWindowFlags(flags);
        if (isVisible())
            show();
    }
    if (menuBar())
        menuBar()->setVisible(!above);

    applyCustomKeyMapping();

    // ---- MIDI input -------------------------------------------------------
    if (m_midi) {
        m_midi->setKeyOffset(m_options.midiKeyOffset);
        openMidiPort();
    }

    updateDeviceLabel();
}

void MainWindow::applyCustomKeyMapping()
{
    m_customMapping.clear();
    if (!m_options.keyMappingEnabled)
        return;

    const int index = std::clamp(m_options.activeKeyMapping, 0,
                                 m_options.keyMappings.empty()
                                     ? 0
                                     : static_cast<int>(m_options.keyMappings.size()) - 1);
    if (index >= m_options.keyMappings.size())
        return;

    const QString definition = m_options.keyMappings.at(index).definition;
    const QStringList lines = definition.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))
            || line.startsWith(QLatin1Char(';')))
            continue;
        const int separator = line.indexOf(QLatin1Char('='));
        if (separator <= 0)
            continue;
        const uint8_t scanCode = keys::scanCodeForLabel(line.left(separator));
        const int note = keys::noteFromName(line.mid(separator + 1));
        if (scanCode != 0 && note >= 0)
            m_customMapping.insert(scanCode, note);
    }
    if (m_keymap)
        m_keymap->setCustomMapping(m_customMapping);
    rebuildPianoLabels();
}

void MainWindow::openMidiPort()
{
    if (!m_midi)
        return;
    if (m_midi->isOpen()
        && m_midi->currentPort().name == m_options.midiPortName) {
        // Same port: keep the subscription (and any in-flight notes).
        return;
    }
    m_midi->close();
    if (m_options.midiPortName.isEmpty())
        return;

    if (m_options.midiPortName == QStringLiteral("Virtual input")) {
        MidiInput::PortInfo virtualPort;
        virtualPort.client = -1;
        virtualPort.port = -1;
        virtualPort.name = QStringLiteral("Virtual input");
        m_midi->open(virtualPort);
        return;
    }
    const QVector<MidiInput::PortInfo> ports = MidiInput::availablePorts();
    for (const MidiInput::PortInfo &port : ports) {
        if (port.name == m_options.midiPortName) {
            m_midi->open(port);
            return;
        }
    }
    setStatus(QStringLiteral("MIDI port \"%1\" is not connected").arg(m_options.midiPortName));
}

void MainWindow::onMidiNotePressed(int note, int velocity)
{
    playUserNote(note, velocity, scanCodeForNote(note));
}

void MainWindow::onMidiNoteReleased(int note)
{
    releaseUserNote(note);
}

void MainWindow::onMidiController(int controller, int value)
{
    // MIDI Learn capture
    if(m_learn && m_learn->isLearning()){
        QString out; int v;
        if(m_learn->feedController(controller,value,&out,&v)) {
            setStatus(QString("Learned %1 -> CC %2").arg(MidiLearn::controlLabel(out),controller));
        }
        // fall through to apply value as well
    }
    // Learned mappings
    if(m_learn){
        for(auto it=m_learn->mappings().begin(); it!=m_learn->mappings().end(); ++it){
            if(it.value()==controller){
                QString id=it.key();
                if(id=="volume") m_volume->setValue(value*200/127);
                else if(id=="decay"){ auto tn=m_audio->tone(); tn.decayScale=0.25+value/127.0*3.75; m_audio->setTone(tn); }
                else if(id=="release"){ auto tn=m_audio->tone(); tn.releaseMs=5+value/127.0*595; m_audio->setTone(tn); }
                else if(id=="brightness"){ auto tn=m_audio->tone(); tn.brightness=0.3+value/127.0*1.9; m_audio->setTone(tn); }
                else if(id=="reverb"){ auto tn=m_audio->tone(); tn.reverbMix=value/127.0; m_audio->setTone(tn); }
                else if(id=="echo"){ auto tn=m_audio->tone(); tn.echoMix=value/127.0; m_audio->setTone(tn); }
                else if(id=="sustain"){ auto tn=m_audio->tone(); tn.sustainLevel=value/127.0*0.95; m_audio->setTone(tn); }
                else if(id=="modwheel"){ m_audio->setVibrato(value/127.0); }
            }
        }
    }
    if (controller == 64 && m_options.midiSustain)
        m_audio->setSustain(value >= 64);
    else if (controller == 1) // mod wheel default
        m_audio->setVibrato(value/127.0);
    else if (controller == 120 || controller == 123)
        panic();
}
void MainWindow::updateDeviceLabel()
{
    const QString device = m_audio->deviceName();
    if (m_deviceLabel) {
        if (device.isEmpty() || !m_audio->isRunning()) {
            m_deviceLabel->setText(QStringLiteral("Audio: unavailable"));
            m_deviceLabel->setToolTip(m_audio->lastError().isEmpty()
                                          ? QStringLiteral("Audio is stopped")
                                          : m_audio->lastError());
        } else {
            m_deviceLabel->setToolTip(QString());
            m_deviceLabel->setText(QStringLiteral("Audio: %1").arg(device));
        }
    }
    if (m_deviceInfoAction) {
        m_deviceInfoAction->setText(device.isEmpty()
                                        ? QStringLiteral("Output: unavailable")
                                        : QStringLiteral("Output: %1").arg(device));
    }
}

void MainWindow::setStatus(const QString &message)
{
    statusBar()->showMessage(message, 8000);
}

void MainWindow::applyTheme(const QString &name)
{
    m_themeName = name;
    m_options.theme = name;
    qApp->setStyleSheet(theme::styleSheet(name));

    // Custom-painted views do not read the style sheet, so push the palette
    // into them explicitly - otherwise half the window keeps the old theme.
    const theme::WidgetColors colors = theme::widgetColors(name);
    if (m_piano)
        m_piano->setThemeColors(colors);
    if (m_keymap)
        m_keymap->setThemeColors(colors);
    if (m_waterfall)
        m_waterfall->setThemeColors(colors);
    if (m_staff)
        m_staff->setThemeColors(colors);
    if (m_themeGroup) {
        for (QAction *action : m_themeGroup->actions()) {
            if (action->data().toString() == name) {
                QSignalBlocker blocker(action);
                action->setChecked(true);
            }
        }
    }
}

void MainWindow::addRecentFile(const QString &path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    m_recentFiles.removeAll(absolute);
    m_recentFiles.prepend(absolute);
    while (m_recentFiles.size() > 10)
        m_recentFiles.removeLast();
    QSettings().setValue(QStringLiteral("recent/files"), m_recentFiles);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    if (m_recentFiles.isEmpty()) {
        auto *empty = m_recentMenu->addAction(QStringLiteral("(empty)"));
        empty->setEnabled(false);
        return;
    }
    for (const QString &file : m_recentFiles) {
        auto *action = m_recentMenu->addAction(QFileInfo(file).fileName());
        action->setToolTip(file);
        connect(action, &QAction::triggered, this, [this, file] { openFile(file); });
    }
    m_recentMenu->addSeparator();
    auto *clear = m_recentMenu->addAction(QStringLiteral("Clear recent"));
    connect(clear, &QAction::triggered, this, [this] {
        m_recentFiles.clear();
        QSettings().setValue(QStringLiteral("recent/files"), m_recentFiles);
        rebuildRecentMenu();
    });
}

void MainWindow::loadSettings()
{
    QSettings settings;

    // ---- Fill the canonical options struct ------------------------------
    SettingsDialog::Settings defaults;

    // Volume: migrate the legacy 0-100 slider to the new 0-200 one so the
    // loudness stays about the same (old gain v/100*1.2 == new v'/100*0.85).
    m_options = defaults;
    if (settings.contains(QStringLiteral("options/volumePercent")))
        m_options.volumePercent = settings.value(QStringLiteral("options/volumePercent")).toInt();
    else if (settings.contains(QStringLiteral("audio/volume"))) {
        const int legacy = settings.value(QStringLiteral("audio/volume")).toInt();
        m_options.volumePercent = static_cast<int>(std::lround(legacy * 1.2 / 0.85));
    }
    m_options.volumePercent = std::clamp(m_options.volumePercent, 0, 200);
    m_options.deviceName = settings.value(QStringLiteral("options/deviceName"),
                                          settings.value(QStringLiteral("audio/device")).toString()).toString();
    m_options.bufferMs = std::clamp(settings.value(QStringLiteral("options/bufferMs"),
                                                   settings.value(QStringLiteral("audio/bufferMs"), 200)).toInt(), 30, 500);
    m_options.metronome = settings.value(QStringLiteral("options/metronome"),
                                         settings.value(QStringLiteral("audio/metronome"), false)).toBool();
    m_options.metronomeBpm = std::clamp(settings.value(QStringLiteral("options/metronomeBpm"),
                                                        settings.value(QStringLiteral("audio/metronomeBpm"), 96)).toInt(), 40, 240);
    m_options.preset = std::clamp(settings.value(QStringLiteral("options/preset"), 0).toInt(), -2, 3);
    m_options.program = std::clamp(settings.value(QStringLiteral("options/program"), -1).toInt(), -1, 127);
    m_options.tuning = std::clamp(settings.value(QStringLiteral("options/tuning"), 440.0).toDouble(), 400.0, 480.0);
    m_options.theme = settings.value(QStringLiteral("options/theme"),
                                     settings.value(QStringLiteral("ui/theme"), theme::defaultName()).toString()).toString();
    if (m_options.theme.isEmpty())
        m_options.theme = theme::defaultName();
    m_options.showNoteNames = settings.value(QStringLiteral("options/showNoteNames"),
                                             settings.value(QStringLiteral("ui/showNoteNames"), true)).toBool();
    m_options.showDegrees = settings.value(QStringLiteral("options/showDegrees"),
                                           settings.value(QStringLiteral("ui/showDegrees"), false)).toBool();
    m_options.showWaterfall = settings.value(QStringLiteral("options/showWaterfall"),
                                             settings.value(QStringLiteral("ui/showWaterfall"), true)).toBool();
    m_options.scoreMapping = settings.value(QStringLiteral("options/scoreMapping"),
                                            settings.value(QStringLiteral("ui/scoreMapping"), true)).toBool();
    m_options.effectsEnabled = settings.value(QStringLiteral("options/effectsEnabled"), true).toBool();
    m_options.fadeOut = settings.value(QStringLiteral("options/fadeOut"), true).toBool();
    m_options.outerGlow = settings.value(QStringLiteral("options/outerGlow"), true).toBool();
    m_options.leftColor = settings.value(QStringLiteral("options/leftColor"), defaults.leftColor).value<QColor>();
    m_options.rightColor = settings.value(QStringLiteral("options/rightColor"), defaults.rightColor).value<QColor>();
    if (!m_options.leftColor.isValid())
        m_options.leftColor = defaults.leftColor;
    if (!m_options.rightColor.isValid())
        m_options.rightColor = defaults.rightColor;
    m_options.backgroundEnabled = settings.value(QStringLiteral("options/backgroundEnabled"), false).toBool();
    m_options.backgroundPath = settings.value(QStringLiteral("options/backgroundPath")).toString();
    m_options.backgroundStretch = settings.value(QStringLiteral("options/backgroundStretch"), true).toBool();
    m_options.backgroundOpacity = std::clamp(settings.value(QStringLiteral("options/backgroundOpacity"), 40).toInt(), 0, 100);
    m_options.midiPortName = settings.value(QStringLiteral("options/midiPortName")).toString();
    m_options.midiKeyOffset = std::clamp(settings.value(QStringLiteral("options/midiKeyOffset"), 0).toInt(), -24, 24);
    m_options.midiSustain = settings.value(QStringLiteral("options/midiSustain"), true).toBool();
    m_options.backgroundMode = settings.value(QStringLiteral("options/backgroundMode"), false).toBool();
    m_options.transferKeys = settings.value(QStringLiteral("options/transferKeys"), false).toBool();
    m_options.keyMappingEnabled = settings.value(QStringLiteral("options/keyMappingEnabled"), false).toBool();
    m_options.activeKeyMapping = std::clamp(settings.value(QStringLiteral("options/activeKeyMapping"), 0).toInt(), 0, 255);
    {
        const int count = settings.value(QStringLiteral("options/keyMappingCount"), 0).toInt();
        m_options.keyMappings.clear();
        for (int i = 0; i < count; ++i) {
            SettingsDialog::KeyMapping km;
            km.name = settings.value(QStringLiteral("options/keyMappingName%1").arg(i)).toString();
            km.definition = settings.value(QStringLiteral("options/keyMappingDef%1").arg(i)).toString();
            if (!km.name.isEmpty())
                m_options.keyMappings.append(km);
        }
        if (m_options.keyMappings.isEmpty())
            m_options.keyMappings.append({QStringLiteral("Default keyboard"), QString()});
    }
    m_options.pluginDirectories = settings.value(QStringLiteral("options/pluginDirectories")).toStringList();
    {
        audio::PianoSynth::Tone tone;
        tone.decayScale = settings.value(QStringLiteral("tone/decayScale"), tone.decayScale).toDouble();
        tone.releaseMs = settings.value(QStringLiteral("tone/releaseMs"), tone.releaseMs).toDouble();
        tone.sustainLevel = settings.value(QStringLiteral("tone/sustainLevel"), tone.sustainLevel).toDouble();
        tone.brightness = settings.value(QStringLiteral("tone/brightness"), tone.brightness).toDouble();
        tone.detuneCents = settings.value(QStringLiteral("tone/detuneCents"), tone.detuneCents).toDouble();
        tone.reverbMix = settings.value(QStringLiteral("tone/reverbMix"), tone.reverbMix).toDouble();
        tone.reverbSize = settings.value(QStringLiteral("tone/reverbSize"), tone.reverbSize).toDouble();
        tone.echoMix = settings.value(QStringLiteral("tone/echoMix"), tone.echoMix).toDouble();
        tone.echoMs = settings.value(QStringLiteral("tone/echoMs"), tone.echoMs).toDouble();
        tone.echoFeedback = settings.value(QStringLiteral("tone/echoFeedback"), tone.echoFeedback).toDouble();
        m_options.tone = tone;
    }
    m_options.loop = settings.value(QStringLiteral("options/loop"), false).toBool();

    // ---- Sync the legacy UI members ------------------------------------
    m_showNoteNames = m_options.showNoteNames;
    m_showDegrees = m_options.showDegrees;
    m_scoreMapping = m_options.scoreMapping;
    m_showWaterfall = m_options.showWaterfall;
    m_metronomeEnabled = m_options.metronome;
    m_metronomeBpm = m_options.metronomeBpm;
    m_loopEnabled = m_options.loop;

    // ---- Playback (separate from the options dialog) --------------------
    const int transpose = std::clamp(settings.value(QStringLiteral("playback/transpose"), 0).toInt(), -12, 12);
    m_controls->setTranspose(transpose);
    m_player->setTranspose(transpose);

    m_player->setLoop(m_loopEnabled);
    if (m_loopAction) {
        QSignalBlocker blocker(m_loopAction);
        m_loopAction->setChecked(m_loopEnabled);
    }

    const int leftOctave = std::clamp(settings.value(QStringLiteral("playback/leftOctave"), 0).toInt(), -2, 2);
    const int rightOctave = std::clamp(settings.value(QStringLiteral("playback/rightOctave"), 0).toInt(), -2, 2);
    m_controls->setLeftOctave(leftOctave);
    m_controls->setRightOctave(rightOctave);
    m_player->setLeftOctave(leftOctave);
    m_player->setRightOctave(rightOctave);
    syncTransposeVisuals();

    const int leftDynamics = std::clamp(settings.value(QStringLiteral("playback/leftDynamics"), 70).toInt(), 0, 127);
    const int rightDynamics = std::clamp(settings.value(QStringLiteral("playback/rightDynamics"), 100).toInt(), 0, 127);
    m_controls->setLeftDynamics(leftDynamics);
    m_controls->setRightDynamics(rightDynamics);
    m_player->setLeftDynamics(leftDynamics);
    m_player->setRightDynamics(rightDynamics);

    const int speed = std::clamp(settings.value(QStringLiteral("playback/speed"), 100).toInt(), 50, 200);
    m_controls->setSpeed(speed);
    m_player->setSpeed(speed / 100.0);

    const bool sustainLeft = settings.value(QStringLiteral("playback/sustainLeft"), false).toBool();
    const bool sustainRight = settings.value(QStringLiteral("playback/sustainRight"), false).toBool();
    m_controls->setSustain(sustainLeft, sustainRight);
    m_player->setSustain(sustainLeft, sustainRight);
    {
        QSignalBlocker blockLeft(m_sustainLeftAction);
        QSignalBlocker blockRight(m_sustainRightAction);
        m_sustainLeftAction->setChecked(sustainLeft);
        m_sustainRightAction->setChecked(sustainRight);
    }

    const bool leftHand = settings.value(QStringLiteral("playback/leftHand"), true).toBool();
    const bool rightHand = settings.value(QStringLiteral("playback/rightHand"), true).toBool();
    m_controls->setHands(leftHand, rightHand);
    m_player->setHands(leftHand, rightHand);
    {
        QSignalBlocker blockLeft(m_leftHandAction);
        QSignalBlocker blockRight(m_rightHandAction);
        m_leftHandAction->setChecked(leftHand);
        m_rightHandAction->setChecked(rightHand);
    }

    m_recentFiles = settings.value(QStringLiteral("recent/files")).toStringList();
    rebuildRecentMenu();

    // Apply audio / instrument / interface / effects / MIDI / gaming.
    // (Audio is not running yet; the constructor starts it right after.)
    applyOptions();

    const QByteArray geometry = settings.value(QStringLiteral("ui/windowGeometry")).toByteArray();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
}

void MainWindow::saveSettings()
{
    // Keep the canonical options in sync with what the menus/sliders last did.
    m_options.deviceName = m_audio->requestedDeviceName();
    m_options.bufferMs = m_audio->bufferDuration();
    m_options.volumePercent = m_volume->value();
    m_options.metronome = m_metronomeEnabled;
    m_options.metronomeBpm = m_metronomeBpm;
    m_options.theme = m_themeName;
    m_options.showNoteNames = m_showNoteNames;
    m_options.showDegrees = m_showDegrees;
    m_options.showWaterfall = m_showWaterfall;
    m_options.scoreMapping = m_scoreMapping;
    m_options.loop = m_loopEnabled;

    QSettings settings;
    settings.setValue(QStringLiteral("options/volumePercent"), m_options.volumePercent);
    settings.setValue(QStringLiteral("options/deviceName"), m_options.deviceName);
    settings.setValue(QStringLiteral("options/bufferMs"), m_options.bufferMs);
    settings.setValue(QStringLiteral("options/metronome"), m_options.metronome);
    settings.setValue(QStringLiteral("options/metronomeBpm"), m_options.metronomeBpm);
    settings.setValue(QStringLiteral("options/preset"), m_options.preset);
    settings.setValue(QStringLiteral("options/program"), m_audio ? m_audio->program() : -1);
    settings.setValue(QStringLiteral("options/tuning"), m_options.tuning);
    settings.setValue(QStringLiteral("options/theme"), m_options.theme);
    settings.setValue(QStringLiteral("options/showNoteNames"), m_options.showNoteNames);
    settings.setValue(QStringLiteral("options/showDegrees"), m_options.showDegrees);
    settings.setValue(QStringLiteral("options/showWaterfall"), m_options.showWaterfall);
    settings.setValue(QStringLiteral("options/scoreMapping"), m_options.scoreMapping);
    settings.setValue(QStringLiteral("options/effectsEnabled"), m_options.effectsEnabled);
    settings.setValue(QStringLiteral("options/fadeOut"), m_options.fadeOut);
    settings.setValue(QStringLiteral("options/outerGlow"), m_options.outerGlow);
    settings.setValue(QStringLiteral("options/leftColor"), m_options.leftColor);
    settings.setValue(QStringLiteral("options/rightColor"), m_options.rightColor);
    settings.setValue(QStringLiteral("options/backgroundEnabled"), m_options.backgroundEnabled);
    settings.setValue(QStringLiteral("options/backgroundPath"), m_options.backgroundPath);
    settings.setValue(QStringLiteral("options/backgroundStretch"), m_options.backgroundStretch);
    settings.setValue(QStringLiteral("options/backgroundOpacity"), m_options.backgroundOpacity);
    settings.setValue(QStringLiteral("options/midiPortName"), m_options.midiPortName);
    settings.setValue(QStringLiteral("options/midiKeyOffset"), m_options.midiKeyOffset);
    settings.setValue(QStringLiteral("options/midiSustain"), m_options.midiSustain);
    settings.setValue(QStringLiteral("options/backgroundMode"), m_options.backgroundMode);
    settings.setValue(QStringLiteral("options/transferKeys"), m_options.transferKeys);
    settings.setValue(QStringLiteral("options/keyMappingEnabled"), m_options.keyMappingEnabled);
    settings.setValue(QStringLiteral("options/activeKeyMapping"), m_options.activeKeyMapping);
    settings.setValue(QStringLiteral("options/keyMappingCount"), m_options.keyMappings.size());
    for (int i = 0; i < m_options.keyMappings.size(); ++i) {
        settings.setValue(QStringLiteral("options/keyMappingName%1").arg(i), m_options.keyMappings.at(i).name);
        settings.setValue(QStringLiteral("options/keyMappingDef%1").arg(i), m_options.keyMappings.at(i).definition);
    }
    settings.setValue(QStringLiteral("options/pluginDirectories"), m_options.pluginDirectories);
    const audio::PianoSynth::Tone tone = m_audio ? m_audio->tone() : m_options.tone;
    settings.setValue(QStringLiteral("tone/decayScale"), tone.decayScale);
    settings.setValue(QStringLiteral("tone/releaseMs"), tone.releaseMs);
    settings.setValue(QStringLiteral("tone/sustainLevel"), tone.sustainLevel);
    settings.setValue(QStringLiteral("tone/brightness"), tone.brightness);
    settings.setValue(QStringLiteral("tone/detuneCents"), tone.detuneCents);
    settings.setValue(QStringLiteral("tone/reverbMix"), tone.reverbMix);
    settings.setValue(QStringLiteral("tone/reverbSize"), tone.reverbSize);
    settings.setValue(QStringLiteral("tone/echoMix"), tone.echoMix);
    settings.setValue(QStringLiteral("tone/echoMs"), tone.echoMs);
    settings.setValue(QStringLiteral("tone/echoFeedback"), tone.echoFeedback);
    settings.setValue(QStringLiteral("options/loop"), m_options.loop);

    settings.setValue(QStringLiteral("playback/transpose"), m_player->transpose());
    settings.setValue(QStringLiteral("playback/leftOctave"), m_player->leftOctave());
    settings.setValue(QStringLiteral("playback/rightOctave"), m_player->rightOctave());
    settings.setValue(QStringLiteral("playback/leftDynamics"), m_player->leftDynamics());
    settings.setValue(QStringLiteral("playback/rightDynamics"), m_player->rightDynamics());
    settings.setValue(QStringLiteral("playback/speed"),
                      static_cast<int>(std::lround(m_player->speed() * 100.0)));
    settings.setValue(QStringLiteral("playback/sustainLeft"), m_player->sustainLeft());
    settings.setValue(QStringLiteral("playback/sustainRight"), m_player->sustainRight());
    settings.setValue(QStringLiteral("playback/leftHand"), m_player->leftHandEnabled());
    settings.setValue(QStringLiteral("playback/rightHand"), m_player->rightHandEnabled());
    settings.setValue(QStringLiteral("ui/windowGeometry"), saveGeometry());
    settings.setValue(QStringLiteral("recent/files"), m_recentFiles);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        event->accept();
        return;
    }

    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();

    // Ctrl+arrow is the performance override: transpose / fine seek.
    // Plain arrows keep their bigger jumps, Shift still plays notes.
    if (mods & Qt::ControlModifier) {
        if (key == Qt::Key_Left || key == Qt::Key_Right) {
            const double delta = (key == Qt::Key_Left) ? -1000.0 : 1000.0;
            m_player->seek(m_player->positionMs() + delta);
            event->accept();
            return;
        }
        if (key == Qt::Key_Up || key == Qt::Key_Down) {
            m_controls->setTranspose(std::clamp(m_player->transpose()
                                              + (key == Qt::Key_Up ? 1 : -1), -12, 12));
            event->accept();
            return;
        }
        QMainWindow::keyPressEvent(event);
        return;
    }
    if (mods & (Qt::AltModifier | Qt::MetaModifier)) {
        QMainWindow::keyPressEvent(event);
        return;
    }

    switch (key) {
    case Qt::Key_Left:
        m_player->seek(m_player->positionMs() - 5000.0);
        event->accept();
        return;
    case Qt::Key_Right:
        m_player->seek(m_player->positionMs() + 5000.0);
        event->accept();
        return;
    case Qt::Key_Up:
        m_volume->setValue(m_volume->value() + 5);
        event->accept();
        return;
    case Qt::Key_Down:
        m_volume->setValue(m_volume->value() - 5);
        event->accept();
        return;
    case Qt::Key_Escape:
        m_player->stop();
        releaseAllUserNotes();
        setStatus(QStringLiteral("Stopped"));
        event->accept();
        return;
    case Qt::Key_F11:
        if (isFullScreen())
            showNormal();
        else
            showFullScreen();
        event->accept();
        return;
    default:
        break;
    }

    if (m_pressedKeyNotes.contains(key)) {
        event->accept();
        return;
    }

    const uint8_t scanCode = keys::scanCodeForQtKey(static_cast<Qt::Key>(key));
    int note = -1;
    if (key == Qt::Key_Space) {
        // Space toggles play/pause (like the working build); never a note.
        event->accept();
        return;
    }
    if (scanCode != 0 && m_customMapping.contains(scanCode))
        note = m_customMapping.value(scanCode);
    else
        note = keys::noteForQtKey(static_cast<Qt::Key>(key), 3);

    if (note < 0) {
        QMainWindow::keyPressEvent(event);
        return;
    }

    m_pressedKeyNotes.insert(key, note);
    m_pressedKeyScanCodes.insert(key, scanCode);
    playUserNote(note, 100, scanCode);
    event->accept();
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        event->accept();
        return;
    }
    const int key = event->key();
    auto it = m_pressedKeyNotes.find(key);
    if (it == m_pressedKeyNotes.end()) {
        QMainWindow::keyReleaseEvent(event);
        return;
    }
    const int note = it.value();
    m_pressedKeyNotes.erase(it);
    m_pressedKeyScanCodes.remove(key);
    releaseUserNote(note);
    event->accept();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSettings();
    releaseAllUserNotes();
    m_player->stop();
    m_audio->stop();
    event->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!event->mimeData()->hasUrls()) {
        QMainWindow::dragEnterEvent(event);
        return;
    }
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile()
            && (url.toLocalFile().endsWith(QStringLiteral(".eop"), Qt::CaseInsensitive)
                || url.toLocalFile().endsWith(QStringLiteral(".mid"), Qt::CaseInsensitive)
                || url.toLocalFile().endsWith(QStringLiteral(".midi"), Qt::CaseInsensitive))) {
            event->acceptProposedAction();
            return;
        }
    }
    QMainWindow::dragEnterEvent(event);
}

void MainWindow::dropEvent(QDropEvent *event)
{
    for (const QUrl &url : event->mimeData()->urls()) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile();
        if (path.endsWith(QStringLiteral(".eop"), Qt::CaseInsensitive)
            || path.endsWith(QStringLiteral(".mid"), Qt::CaseInsensitive)
            || path.endsWith(QStringLiteral(".midi"), Qt::CaseInsensitive)) {
            openFile(path);
            event->acceptProposedAction();
            return;
        }
    }
    QMainWindow::dropEvent(event);
}

void MainWindow::deactivateInstrument()
{
    m_audio->setDrumKit(-1);
    m_audio->setProgram(-1);
    m_audio->setSynthEnabled(false);
    m_options.preset = -2;
    m_options.program = -1;
    updateInstrumentAction();
    saveSettings();
    setStatus(QStringLiteral("Built-in instrument deactivated — external plugins only"));
}

void MainWindow::updateInstrumentAction()
{
    if (!m_audio)
        return;
    if (!m_audio->synthEnabled()) {
        if (m_instrumentAction)
            m_instrumentAction->setText(QStringLiteral("Instrument: off (external only)…"));
        return;
    }
    if (m_audio->program() >= 0) {
        if (m_instrumentAction)
            m_instrumentAction->setText(QStringLiteral("Instrument: GM %1…").arg(m_audio->program()));
    } else if (m_instrumentAction) {
        m_instrumentAction->setText(QStringLiteral("Instrument…"));
    }
}

void MainWindow::chooseProgram()
{
    InstrumentDialog dialog(m_audio->program(),
                            m_audio->program() < 0 && m_options.preset < 0, this);
    connect(&dialog, &InstrumentDialog::previewRequested, this, [this](int program) {
        const int previous = m_audio->program();
        m_audio->setProgram(program);
        m_audio->noteOn(60, 100);
        m_audio->noteOn(64, 100);
        m_audio->noteOn(67, 100);
        QTimer::singleShot(700, this, [this, previous, program] {
            m_audio->noteOff(60);
            m_audio->noteOff(64);
            m_audio->noteOff(67);
            if(program<=-1000){ m_audio->setDrumKit(-1000-program); } else if (previous >= 0 && m_audio->program() != previous)
                m_audio->setProgram(previous);
        });
    });

    if (dialog.exec() != QDialog::Accepted)
        return;
    if (dialog.clearRequested()) {
        deactivateInstrument();
        return;
    }

    m_audio->setSynthEnabled(true); // selecting a sound re-enables the built-in synth
    m_options.preset = -1;          // GM program / drum kit selected
    m_options.program = -1;
    if(dialog.isDrumSelection()){
        int kit=dialog.selectedDrumKit();
        m_audio->setDrumKit(kit); m_audio->noteOn(36,110); m_audio->noteOn(38,110); m_audio->noteOn(42,100); QTimer::singleShot(500,this,[this]{ m_audio->noteOff(36); m_audio->noteOff(38); m_audio->noteOff(42); });
        updateInstrumentAction();
        setStatus(QString("Drum kit: "+dialog.selectedName())); return;
    }
    const int program = dialog.selectedProgram();
    if (program < 0) { setStatus("Select an instrument"); return; }
    m_audio->setDrumKit(-1);
    m_audio->setProgram(program);
    m_options.program = program;
    saveSettings();
    updateInstrumentAction();
    setStatus(QStringLiteral("Instrument: %1").arg(dialog.selectedName()));
}

void MainWindow::showTonePanel()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Tone shaping"));
    dialog.setMinimumWidth(460);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *panel = new TonePanel(m_audio, &dialog);
    layout->addWidget(panel);

    // Changes are applied live, so keep whatever the sliders ended on.
    dialog.exec();
    m_options.tone = panel->tone();
    saveSettings();
}

void MainWindow::rebuildPluginsMenu()
{
    plugins::ensurePluginDirectory();

    if (!m_pluginsMenu) {
        m_pluginsMenu = menuBar()->addMenu(QStringLiteral("Plugins"));
    }
    m_pluginsMenu->clear();

    // Explicit "off" for external plugins — same idea as Instrument > off.
    auto *noneAction = m_pluginsMenu->addAction(QStringLiteral("No external plugin (off)"));
    noneAction->setCheckable(true);
    noneAction->setChecked(!m_vst3 || !m_vst3->isLoaded() || !m_vst3->isActive());
    noneAction->setToolTip(QStringLiteral("Deactivate and unload the VST3 so only the built-in instrument sounds"));
    connect(noneAction, &QAction::triggered, this, [this] {
        if (m_vst3) m_vst3->unload();
        rebuildPluginsMenu();
        setStatus(QStringLiteral("External plugin off — built-in instrument only"));
    });
    m_pluginsMenu->addSeparator();

    const QVector<plugins::PluginInfo> found = plugins::scan(m_options.pluginDirectories);

    if (found.isEmpty()) {
        auto *empty = m_pluginsMenu->addAction(QStringLiteral("(no plugins installed)"));
        empty->setEnabled(false);
    } else {
        for (const plugins::PluginInfo &plugin : found) {
            // Checkable toggle: click again to deactivate (bypass) without
            // unloading. The checkmark is the source of truth — piano-only
            // when off, piano+VST3 when on.
            const bool isCurrentVst3 = (m_vst3 && m_vst3->isLoaded() && m_vst3->activePluginName() == plugin.modulePath);
            auto *action = m_pluginsMenu->addAction(plugins::summary(plugin));
            action->setCheckable(true);
            action->setChecked(isCurrentVst3 && m_vst3->isActive());
            action->setToolTip(plugin.modulePath.isEmpty() ? plugin.directory : plugin.modulePath);
            connect(action, &QAction::triggered, this, [this, plugin, action](bool checked) {
                if (plugin.kind == plugins::Kind::Vst3) {
                    const bool isCurrent = m_vst3 && m_vst3->isLoaded() && m_vst3->activePluginName() == plugin.modulePath;
                    if (isCurrent) {
                        // Already loaded: just flip the bypass without reloading
                        m_vst3->setActive(checked);
                        setStatus(checked ? QStringLiteral("VST3 activated: %1").arg(plugin.name)
                                          : QStringLiteral("VST3 deactivated (piano only): %1").arg(plugin.name));
                    } else if (checked) {
                        QString err;
                        if (!m_vst3->loadPlugin(plugin.modulePath, &err)) {
                            if (!err.isEmpty()) QMessageBox::information(this, QStringLiteral("VST3"), err);
                            action->setChecked(false);
                            return;
                        }
                        m_vst3->setActive(true);
                        setStatus(QStringLiteral("VST3 loaded + activated: %1").arg(plugin.name));
                    } else {
                        m_vst3->unload();
                        setStatus(QStringLiteral("VST3 unloaded: %1").arg(plugin.name));
                    }
                    rebuildPluginsMenu();
                } else {
                    // Non-VST3 plugins have no audio hook to bypass; show info
                    setStatus(QStringLiteral("Plugin: %1 (no bypass — check the plugin's own panel)").arg(plugin.name));
                    // Re-check so the toggle reflects reality (they're always "on" but inert)
                    action->setChecked(true);
                }
            });
            // (Control panel opens via the separate "Control panel…" entry below,
            // so a single click only toggles bypass and never double-opens a dialog.)
        }
        // Control panel for the loaded plugin (separate entry, not the toggle)
        if (m_vst3 && m_vst3->isLoaded()) {
            auto *panelAction = m_pluginsMenu->addAction(QStringLiteral("Control panel…"));
            connect(panelAction, &QAction::triggered, this, [this] {
                QString mod = m_vst3->activePluginName();
                for (const auto &plugin : plugins::scan(m_options.pluginDirectories))
                    if (plugin.modulePath == mod) { PluginDialog dlg(plugin, this); dlg.exec(); return; }
                PluginDialog dlg(plugins::PluginInfo{QStringLiteral("VST3"), {}, {}, {}, plugins::Kind::Vst3, {}, mod}, this);
                dlg.exec();
            });
        }
        // One-tap deactivate/unload for the currently loaded VST3
        if (m_vst3 && m_vst3->isLoaded() && m_vst3->isActive()) {
            m_pluginsMenu->addSeparator();
            auto *disableAll = m_pluginsMenu->addAction(QStringLiteral("Turn off external plugin (built-in only)"));
            connect(disableAll, &QAction::triggered, this, [this] {
                m_vst3->setActive(false);
                rebuildPluginsMenu();
                setStatus(QStringLiteral("VST3 deactivated — piano only"));
            });
            auto *unloadAll = m_pluginsMenu->addAction(QStringLiteral("Remove external plugin from session"));
            connect(unloadAll, &QAction::triggered, this, [this] {
                m_vst3->unload();
                rebuildPluginsMenu();
                setStatus(QStringLiteral("VST3 unloaded"));
            });
        } else if (m_vst3 && m_vst3->isLoaded() && !m_vst3->isActive()) {
            m_pluginsMenu->addSeparator();
            auto *activateAll = m_pluginsMenu->addAction(QStringLiteral("Activate deactivated VST3"));
            connect(activateAll, &QAction::triggered, this, [this] {
                m_vst3->setActive(true);
                rebuildPluginsMenu();
                setStatus(QStringLiteral("VST3 re-activated"));
            });
        }
    }

    m_pluginsMenu->addSeparator();
    auto *refresh = m_pluginsMenu->addAction(QStringLiteral("Rescan plugins"));
    connect(refresh, &QAction::triggered, this, [this] {
        rebuildPluginsMenu();
        setStatus(QStringLiteral("Plugins rescanned"));
    });
    auto *install = m_pluginsMenu->addAction(QStringLiteral("Install from archive…"));
    connect(install, &QAction::triggered, this, &MainWindow::installPluginArchive);
    auto *openFolder = m_pluginsMenu->addAction(QStringLiteral("Open plugins folder"));
    connect(openFolder, &QAction::triggered, this, &MainWindow::openPluginsFolder);
}

void MainWindow::openPluginsFolder()
{
    plugins::ensurePluginDirectory();
    QDesktopServices::openUrl(QUrl::fromLocalFile(plugins::pluginDirectory()));
}

void MainWindow::installPluginArchive()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Install plugin archive"), QDir::homePath(),
        QStringLiteral("Plugin archives (*.zip *.tar.gz *.tgz)"));
    if (path.isEmpty())
        return;

    QString error;
    const QString target = plugins::installFromZip(path, &error);
    if (target.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Cannot install plugin"),
                             error.isEmpty() ? QStringLiteral("extraction failed") : error);
        return;
    }
    rebuildPluginsMenu();
    setStatus(QStringLiteral("Plugin installed into %1").arg(target));
}

void MainWindow::showShortcuts()
{
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Keyboard shortcuts"));
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral(
        "<h3>Computer keyboard</h3>"
        "<p>Lower octave: <b>Z S X D C V G B H N J M , L . ; /</b><br>"
        "Upper octave: <b>Q 2 W 3 E R 5 T 6 Y 7 U I 9 O 0 P [ = ]</b></p>"
        "<h3>Transport</h3>"
        "<p><b>F5</b> play / pause &nbsp; <b>F6</b> stop &nbsp; <b>F7</b> record &nbsp; "
        "<b>F9</b> metronome &nbsp; <b>F11</b> fullscreen<br>"
        "<b>Esc</b> stop &nbsp; <b>Space</b> play / pause &nbsp; "
        "<b>Left / Right</b> seek 5 seconds &nbsp; <b>Up / Down</b> volume</p>"
        "<h3>Files</h3>"
        "<p><b>Ctrl+O</b> open score &nbsp; <b>Ctrl+E</b> export MIDI &nbsp; "
        "<b>Ctrl+Shift+E</b> export WAV &nbsp; <b>Ctrl+,</b> options &nbsp; "
        "<b>Ctrl+Q</b> quit</p>"
        "<p>The mouse also plays the piano keys and the on-screen keyboard. "
        "Right-click either keyboard for octave, dynamics and sustain controls. "
        "Drop an <code>.eop</code> file onto the window to open it.</p>"));
    box.exec();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, QStringLiteral("About %1").arg(QString::fromLatin1(app::kName)),
        QStringLiteral(
            "<h2>%1 %2</h2>"
            "<p>A native Linux piano learning and playback application for "
            "Everyone Piano <code>.eop</code> scores.</p>"
            "<p>Features a self-contained piano synthesizer, falling-note and "
            "staff views, the original computer-keyboard layout, per-hand "
            "octave/dynamics/sustain controls, and MIDI/WAV export.</p>"
            "<p>Written in C++17 with Qt 6. Licensed under the MIT license.</p>"
            "<p><b>EOP format support:</b> v200, v201, v301 (strict and lenient).</p>"
            "<p><b>Maintainer:</b> %3<br>"
            "<a href=\"%4\">%4</a></p>")
            .arg(QString::fromLatin1(app::kName), QString::fromLatin1(app::kVersion),
                 QString::fromLatin1(app::kMaintainer), QString::fromLatin1(app::kHomepage)));
}

QString MainWindow::formatTime(double ms)
{
    const int total = std::max(0, static_cast<int>(ms / 1000.0));
    const int hours = total / 3600;
    const int minutes = (total % 3600) / 60;
    const int seconds = total % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes)
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

void MainWindow::openPractice(){
    QDialog d(this); d.setWindowTitle("Practice mode");
    auto *lay=new QVBoxLayout(&d);
    auto *combo=new QComboBox; combo->addItems({"Both hands","Left hand","Right hand"}); lay->addWidget(combo);
    auto *info=new QLabel("Press Play, then play the highlighted notes.\nAccuracy is tracked live."); lay->addWidget(info);
    auto *btns=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel); lay->addWidget(btns);
    connect(btns,&QDialogButtonBox::accepted,this,[&]{ m_practice->setSong(m_song); m_practice->setHandFilter(combo->currentIndex()); m_practice->start(); m_player->play(); d.accept(); });
    connect(btns,&QDialogButtonBox::rejected,this,[&]{ m_practice->stop(); d.reject(); });
    d.exec();
}
void MainWindow::openPianoRoll(){
    QDialog d(this); d.setWindowTitle("Piano Roll");
    auto *lay=new QVBoxLayout(&d);
    PianoRollWidget *roll=new PianoRollWidget(&d);
    roll->setSong(m_song);
    connect(roll,&PianoRollWidget::seekRequested,this,&MainWindow::onPositionChanged);
    lay->addWidget(roll);
    auto *btns=new QDialogButtonBox(QDialogButtonBox::Close); connect(btns,&QDialogButtonBox::rejected,&d,&QDialog::reject); lay->addWidget(btns);
    d.exec();
}
void MainWindow::openMidiLearn(){
    QDialog d(this); d.setWindowTitle("MIDI Learn");
    auto *lay=new QVBoxLayout(&d);
    auto *list=new QListWidget; lay->addWidget(list);
    for(auto &id: MidiLearn::controlIds()) list->addItem(MidiLearn::controlLabel(id) + QString("  (CC %1)").arg(m_learn->mapping(id)));
    auto *learnBtn=new QPushButton("Learn selected");
    lay->addWidget(learnBtn);
    connect(learnBtn,&QPushButton::clicked,[&]{
        if(list->currentRow()>=0){ QString id=MidiLearn::controlIds()[list->currentRow()]; m_learn->beginLearn(id); setStatus(QString("Now move a MIDI controller for %1").arg(MidiLearn::controlLabel(id))); }
    });
    auto *btns=new QDialogButtonBox(QDialogButtonBox::Close); connect(btns,&QDialogButtonBox::rejected,&d,&QDialog::reject); lay->addWidget(btns);
    d.exec();
}
void MainWindow::applyGlowSettings()
{
    if (!m_glow) return;
    QSettings s;
    const bool enabled = s.value("glow/enabled", false).toBool();
    const int mode = s.value("glow/mode", 1).toInt();
    m_glow->setIntensity(s.value("glow/intensity", 70).toInt());
    m_glow->setThickness(s.value("glow/thickness", 8).toInt());
    m_glow->setSpeed(s.value("glow/speed", 55).toInt());
    m_glow->setMode(!enabled ? WindowGlow::Off : static_cast<WindowGlow::Mode>(std::clamp(mode, 0, 8)));
    if (m_glowToggle) {
        QSignalBlocker blocker(m_glowToggle);
        m_glowToggle->setChecked(enabled);
    }
    if (m_glowGroup) {
        for (QAction *act : m_glowGroup->actions()) {
            if (act->data().toInt() == mode) {
                QSignalBlocker blocker(act);
                act->setChecked(true);
            }
        }
    }
}

void MainWindow::openGlowSettings()
{
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Window glow settings"));
    auto *lay = new QVBoxLayout(&dlg);
    QSettings s;
    auto mkSlider = [&](const QString &label, int value, int min, int max, const QString &key) {
        auto *row = new QHBoxLayout;
        auto *lab = new QLabel(label);
        auto *slider = new QSlider(Qt::Horizontal);
        slider->setRange(min, max);
        slider->setValue(value);
        auto *readout = new QLabel(QString::number(value));
        readout->setFixedWidth(36);
        connect(slider, &QSlider::valueChanged, readout, [readout](int v){ readout->setText(QString::number(v)); });
        row->addWidget(lab); row->addWidget(slider, 1); row->addWidget(readout);
        lay->addLayout(row);
        return QPair<QSlider*, QString>{slider, key};
    };
    auto a = mkSlider("Intensity", s.value("glow/intensity", 70).toInt(), 0, 100, "glow/intensity");
    auto b = mkSlider("Thickness", s.value("glow/thickness", 8).toInt(), 2, 40, "glow/thickness");
    auto c = mkSlider("Speed", s.value("glow/speed", 55).toInt(), 0, 100, "glow/speed");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(buttons);
    if (dlg.exec() == QDialog::Accepted) {
        s.setValue(a.second, a.first->value());
        s.setValue(b.second, b.first->value());
        s.setValue(c.second, c.first->value());
        applyGlowSettings();
    }
}

void MainWindow::applyLatencyProfile(int index)
{
    const auto profile = static_cast<audio::AudioEngine::LatencyProfile>(index);
    // setLatencyProfile can call start() (device buffer change) — keep state consistent
    m_audio->setLatencyProfile(profile);
    m_options.bufferMs = m_audio->bufferDuration();
    QSettings().setValue("options/latencyProfile", index);
    if (m_latencyGroup) {
        for (QAction *act : m_latencyGroup->actions())
            if (act->data().toInt() == index) {
                QSignalBlocker blocker(act);
                act->setChecked(true);
            }
    }
    setStatus(QStringLiteral("Response: %1 — keyboard latency %2 ms")
              .arg(audio::AudioEngine::latencyProfileName(profile))
              .arg(m_audio->bufferDuration()));
}

void MainWindow::cycleLatencyProfile()
{
    const int next = (static_cast<int>(m_audio->latencyProfile()) + 1) % 3;
    applyLatencyProfile(next);
}

void MainWindow::openLatency(){
    LatencyDialog d(m_audio->bufferDuration(), this);
    if(d.exec()==QDialog::Accepted){ m_audio->setLatencyProfile(audio::AudioEngine::LatencyProfile::Custom); m_audio->setBufferDuration(d.latencyMs()); setStatus(QString("Latency %1 ms (custom)").arg(d.latencyMs())); }
}
void MainWindow::exportTheme(){
    QString path=QFileDialog::getSaveFileName(this,"Export theme","","JSON (*.json)");
    if(path.isEmpty()) return;
    if(theme::exportTheme(m_themeName, path)) setStatus("Theme exported"); else QMessageBox::warning(this,"Export failed","Cannot export theme");
}
void MainWindow::importTheme(){
    QString path=QFileDialog::getOpenFileName(this,"Import theme","","JSON (*.json)");
    if(path.isEmpty()) return;
    QString out; if(theme::importTheme(path,&out)) { applyTheme(out); setStatus(QString("Imported theme "+out)); } else QMessageBox::warning(this,"Import failed","Invalid theme file");
}
void MainWindow::openRecentWithFavorites(){
    QDialog d(this); d.setWindowTitle("Open Recent — favorites & tags");
    auto *lay=new QVBoxLayout(&d);
    auto *filter=new QLineEdit; filter->setPlaceholderText("Filter…"); lay->addWidget(filter);
    auto *list=new QListWidget; lay->addWidget(list);
    auto refresh=[&]{
        list->clear();
        QSettings s; QStringList favs=s.value("favorites/files").toStringList(); QMap<QString,QString> tags;
        s.beginGroup("favorites/tags"); for(auto &k:s.allKeys()) tags[k]=s.value(k).toString();
        for(auto &f: m_recentFiles){ if(!filter->text().isEmpty() && !f.contains(filter->text(),Qt::CaseInsensitive)) continue;
            QString label=QFileInfo(f).fileName();
            if(favs.contains(f)) label="★ "+label;
            if(tags.contains(f)) label+="  ["+tags[f]+"]";
            auto *it=new QListWidgetItem(label); it->setData(Qt::UserRole,f); list->addItem(it);
        }
    };
    refresh(); connect(filter,&QLineEdit::textChanged,[&]{ refresh(); });
    auto *row=new QHBoxLayout;
    auto *fav=new QPushButton("★ Favorite"); auto *tag=new QPushButton("Tag…"); auto *open=new QPushButton("Open");
    row->addWidget(fav); row->addWidget(tag); row->addWidget(open); lay->addLayout(row);
    connect(fav,&QPushButton::clicked,[&]{ if(auto*cur=list->currentItem()){ QSettings s; QStringList favs=s.value("favorites/files").toStringList(); QString f=cur->data(Qt::UserRole).toString(); if(favs.contains(f)) favs.removeAll(f); else favs<<f; s.setValue("favorites/files",favs); refresh(); }});
    connect(tag,&QPushButton::clicked,[&]{ if(auto*cur=list->currentItem()){ QString f=cur->data(Qt::UserRole).toString(); bool ok; QString t=QInputDialog::getText(this,"Tag",f,QLineEdit::Normal,"",&ok); if(ok){ QSettings s; s.beginGroup("favorites/tags"); s.setValue(f,t); refresh(); }}});
    connect(open,&QPushButton::clicked,[&]{ if(auto*cur=list->currentItem()){ openFile(cur->data(Qt::UserRole).toString()); d.accept(); }});
    connect(list,&QListWidget::itemDoubleClicked,[&]{ if(auto*cur=list->currentItem()){ openFile(cur->data(Qt::UserRole).toString()); d.accept(); }});
    auto *btns=new QDialogButtonBox(QDialogButtonBox::Close); connect(btns,&QDialogButtonBox::rejected,&d,&QDialog::reject); lay->addWidget(btns);
    d.exec();
}
void MainWindow::loadSoundFont(){
    QString path=QFileDialog::getOpenFileName(this,"Load SoundFont/SFZ","","SoundFont (*.sf2 *.sfz)");
    if(path.isEmpty()) return;
    QString err; bool ok = path.endsWith(".sfz",Qt::CaseInsensitive)? m_sf->loadSfz(path,&err) : m_sf->loadSf2(path,&err);
    if(ok) setStatus(QString("Loaded "+path)); else QMessageBox::warning(this,"Load failed",err);
}
void MainWindow::checkUpdates(){ m_update->checkForUpdates(); }
void MainWindow::toggleOverdub(){ m_overdub=!m_overdub; setStatus(m_overdub?"Overdub ON":"Overdub OFF"); }
void MainWindow::toggleFingering(){ m_showFingering=!m_showFingering; m_piano->setShowFingering(m_showFingering); setStatus(m_showFingering?"Fingering hints on":"Fingering hints off"); }
void MainWindow::onMasterOctaveChanged(int oct){ releaseAllUserNotes(); m_masterOctave=oct; setStatus(QString("Master octave %1").arg(oct)); }
void MainWindow::onScaleChanged(const QString &name){
    if(name.isEmpty() || name=="No scale"){ m_scaleId.clear(); m_piano->setScaleHighlight({}); return; }
    QString id = name.contains("minor")?"a_minor": name.contains("pent")?"pent": name.contains("blues")?"blues": name.contains("dorian")?"dorian": name.contains("mixolyd")?"mixolyd": name.contains("lydian")?"lydian":"c_major";
    m_scaleId=id; m_piano->setScaleHighlight(music::scaleNotes(id,60));
}
void MainWindow::requestAbSetA(double ms){ m_abA=ms; if(m_abB>m_abA) m_player->setAbLoop(m_abA,m_abB); m_controls->setAbLoop(m_abA,m_abB); }
void MainWindow::requestAbSetB(double ms){ m_abB=ms; if(m_abB>m_abA) m_player->setAbLoop(m_abA,m_abB); m_controls->setAbLoop(m_abA,m_abB); }

void MainWindow::togglePractice(bool on)
{
    if(on){
        m_practiceToggle->setText(QStringLiteral("Practice ON"));
        m_practice->setSong(m_song); m_practice->setHandFilter(0); m_practice->start();
        setStatus(QStringLiteral("Practice ON — press Play and play the highlighted notes"));
    } else {
        m_practiceToggle->setText(QStringLiteral("Practice OFF"));
        m_practice->stop(); setStatus(QStringLiteral("Practice OFF"));
    }
}
void MainWindow::openAiPanel()
{
    AiPanel dlg(this);
    QString instrument = QStringLiteral("Concert Grand (built-in piano)");
    if(m_audio && m_audio->program()>=0) instrument = QStringLiteral("General MIDI program %1").arg(m_audio->program());
    dlg.setContext(instrument, m_audio?m_audio->tuning():440.0, m_scaleId.isEmpty()?QStringLiteral("C major"):m_scaleId, m_player? static_cast<int>(m_player->speed()*120):120);
    connect(&dlg, &AiPanel::playRequested, this, [this](const eop::Song& song){
        m_song = song; m_player->setSong(song); m_staff->setSong(song); m_waterfall->setSong(song);
        updateSongInfo(); rebuildPianoLabels(); m_player->play();
        setStatus(QStringLiteral("Playing AI score: %1").arg(song.header.title));
    });
    connect(&dlg, &AiPanel::saveRequested, this, [this](const eop::Song& song){
        QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save AI score"), QStringLiteral("ai_score.eop"), QStringLiteral("EveryonePiano (*.eop)"));
        if(path.isEmpty()) return;
        struct Opt{} opt; // placeholder - use default options below
        // Use eopwriter with default options (same as recording)
        // Reuse the recording save path helper via a simple call
        // The writer needs options; build a minimal one
        // We do it via a lambda that mirrors saveRecording
        // Fallback: use writeFile with empty options struct
        // Import eopwriter.h already included
        // Build options from current song header
        eop::WriteOptions wo;
        wo.title = song.header.title; wo.author = song.header.author; wo.tempo = song.header.tempo;
        QString error;
        if(!eop::writeFile(path, wo, song.events, &error)) QMessageBox::warning(this, QStringLiteral("Save failed"), error);
        else setStatus(QStringLiteral("Saved AI score to %1").arg(path));
    });
    dlg.exec();
}
