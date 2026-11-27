// SPDX-License-Identifier: MIT
#include "settingsdialog.h"

#include "audioengine.h"
#include "midiinput.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

const QStringList kSwatches = {
    QStringLiteral("#facc15"), QStringLiteral("#f59e0b"),
    QStringLiteral("#ef4444"), QStringLiteral("#dc2626"),
    QStringLiteral("#22c55e"), QStringLiteral("#3b82f6"),
    QStringLiteral("#6366f1"), QStringLiteral("#a855f7"),
};

QWidget *makePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(10);
    return page;
}

QLabel *makeHint(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("SettingsHint"));
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    return label;
}

} // namespace

SettingsDialog::SettingsDialog(const Settings &settings, QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
{
    setWindowTitle(QStringLiteral("Settings"));
    setMinimumSize(760, 560);

    if (m_settings.keyMappings.isEmpty())
        m_settings.keyMappings.append({QStringLiteral("Default keyboard"), QString()});

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(10);

    auto *body = new QHBoxLayout;
    body->setSpacing(10);

    auto *sections = new QListWidget;
    sections->setObjectName(QStringLiteral("SettingsSections"));
    sections->setFixedWidth(176);
    sections->setFocusPolicy(Qt::NoFocus);
    sections->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->addWidget(sections);

    m_pages = new QStackedWidget;
    body->addWidget(m_pages, 1);
    root->addLayout(body, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::acceptSettings);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    buildSectionList();
    buildAudioPage();
    buildInterfacePage();
    buildInstrumentPage();
    buildEffectsPage();
    buildPluginPage();
    buildMidiPage();
    buildGamingPage();

    sections->setCurrentRow(0);
    m_pages->setCurrentIndex(0);
    connect(sections, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
}

void SettingsDialog::buildSectionList()
{
    auto *sections = findChild<QListWidget *>(QStringLiteral("SettingsSections"));
    const QStringList names = {
        QStringLiteral("Audio"),
        QStringLiteral("Interface"),
        QStringLiteral("Instrument"),
        QStringLiteral("Keypress Effects"),
        QStringLiteral("VSTi Directory"),
        QStringLiteral("MIDI Input"),
        QStringLiteral("Gaming Mode"),
    };
    for (const QString &name : names) {
        auto *item = new QListWidgetItem(name, sections);
        item->setSizeHint(QSize(0, 34));
    }
}

void SettingsDialog::buildAudioPage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    layout->addWidget(new QLabel(QStringLiteral("Output:")));

    m_deviceList = new QListWidget;
    m_deviceList->setObjectName(QStringLiteral("DeviceList"));
    m_deviceList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_deviceList->setMaximumHeight(168);

    auto *defaultItem = new QListWidgetItem(QStringLiteral("Select Default"), m_deviceList);
    defaultItem->setData(Qt::UserRole, QString());
    for (const QString &name : audio::AudioEngine::outputDevices()) {
        auto *item = new QListWidgetItem(name, m_deviceList);
        item->setData(Qt::UserRole, name);
    }
    int selected = 0;
    for (int i = 0; i < m_deviceList->count(); ++i) {
        if (m_deviceList->item(i)->data(Qt::UserRole).toString() == m_settings.deviceName) {
            selected = i;
            break;
        }
    }
    m_deviceList->setCurrentRow(selected);
    layout->addWidget(m_deviceList);

    auto *delayRow = new QHBoxLayout;
    delayRow->setSpacing(10);
    delayRow->addWidget(new QLabel(QStringLiteral("Delay(ms):")));
    m_delay = new QSlider(Qt::Horizontal);
    m_delay->setRange(30, 500);
    m_delay->setValue(m_settings.bufferMs);
    m_delayValue = new QLabel(QString::number(m_settings.bufferMs));
    m_delayValue->setObjectName(QStringLiteral("ValueLabel"));
    m_delayValue->setAlignment(Qt::AlignCenter);
    m_delayValue->setFixedWidth(56);
    delayRow->addWidget(m_delay, 1);
    delayRow->addWidget(m_delayValue);
    layout->addLayout(delayRow);
    connect(m_delay, &QSlider::valueChanged, this, [this](int value) {
        m_delayValue->setText(QString::number(value));
    });

    auto *delayHelp = new QLabel(
        QStringLiteral("<a href=\"help\">How to reach zero time delay?</a>"));
    delayHelp->setTextFormat(Qt::RichText);
    connect(delayHelp, &QLabel::linkActivated, this, [this](const QString &) {
        QMessageBox::information(
            this, QStringLiteral("Audio latency"),
            QStringLiteral(
                "A smaller buffer reduces the delay between pressing a key and "
                "hearing the note, but it needs a stable audio server.\n\n"
                "Recommended:\n"
                "• PipeWire or JACK with a 128–256 frame quantum\n"
                "• A buffer of 20–40 ms on a modern desktop\n"
                "• Increase the buffer if you hear crackles or drop-outs\n\n"
                "USB MIDI keyboards add their own small hardware latency."));
    });
    layout->addWidget(delayHelp);

    auto *volumeRow = new QHBoxLayout;
    volumeRow->setSpacing(10);
    volumeRow->addWidget(new QLabel(QStringLiteral("Volume of Audio Source(0-200%):")));
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 200);
    m_volume->setValue(m_settings.volumePercent);
    m_volumeValue = new QLabel(QStringLiteral("%1%").arg(m_settings.volumePercent));
    m_volumeValue->setObjectName(QStringLiteral("ValueLabel"));
    m_volumeValue->setAlignment(Qt::AlignCenter);
    m_volumeValue->setFixedWidth(56);
    volumeRow->addWidget(m_volume, 1);
    volumeRow->addWidget(m_volumeValue);
    layout->addLayout(volumeRow);
    connect(m_volume, &QSlider::valueChanged, this, [this](int value) {
        m_volumeValue->setText(QStringLiteral("%1%").arg(value));
    });

    auto *metroRow = new QHBoxLayout;
    metroRow->setSpacing(10);
    m_metronome = new QCheckBox(QStringLiteral("Enable metronome"));
    m_metronome->setChecked(m_settings.metronome);
    m_bpm = new QSpinBox;
    m_bpm->setRange(40, 240);
    m_bpm->setSuffix(QStringLiteral(" BPM"));
    m_bpm->setValue(m_settings.metronomeBpm);
    metroRow->addWidget(m_metronome);
    metroRow->addStretch(1);
    metroRow->addWidget(m_bpm);
    layout->addLayout(metroRow);

    layout->addStretch(1);
    m_pages->addWidget(page);
}

void SettingsDialog::buildInterfacePage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    auto *form = new QFormLayout;
    form->setSpacing(10);
    m_theme = new QComboBox;
    for (const QString &name : theme::names())
        m_theme->addItem(theme::displayName(name), name);
    const int themeIndex = m_theme->findData(m_settings.theme);
    m_theme->setCurrentIndex(themeIndex >= 0 ? themeIndex : 0);
    form->addRow(QStringLiteral("Theme"), m_theme);

    m_noteNames = new QCheckBox(QStringLiteral("Show note names on keys"));
    m_noteNames->setChecked(m_settings.showNoteNames);
    form->addRow(QString(), m_noteNames);

    m_degrees = new QCheckBox(QStringLiteral("Show degree names (1, 2, 3…)"));
    m_degrees->setChecked(m_settings.showDegrees);
    form->addRow(QString(), m_degrees);

    m_waterfall = new QCheckBox(QStringLiteral("Show falling notes"));
    m_waterfall->setChecked(m_settings.showWaterfall);
    form->addRow(QString(), m_waterfall);

    m_scoreMapping = new QCheckBox(QStringLiteral("Use the score's key mapping"));
    m_scoreMapping->setChecked(m_settings.scoreMapping);
    form->addRow(QString(), m_scoreMapping);

    layout->addLayout(form);
    layout->addWidget(makeHint(QStringLiteral(
        "The interface theme is applied immediately.  Note names can be shown "
        "as pitch names (C4) or scale degrees (1, 2, 3…).")));
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void SettingsDialog::buildInstrumentPage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    auto *form = new QFormLayout;
    form->setSpacing(10);
    m_preset = new QComboBox;
    m_preset->addItem(QStringLiteral("None — external plugins only"), -2);
    m_preset->setToolTip(QStringLiteral("Turn off the built-in synthesizer so an external VSTi isn't doubled"));
    for (int i = 0; i < 4; ++i)
        m_preset->addItem(audio::PianoSynth::presetName(static_cast<audio::PianoSynth::Preset>(i)), i);
    const int idx = m_preset->findData(m_settings.preset);
    m_preset->setCurrentIndex(idx < 0 ? 0 : idx);
    form->addRow(QStringLiteral("Instrument"), m_preset);

    m_tuning = new QDoubleSpinBox;
    m_tuning->setRange(400.0, 480.0);
    m_tuning->setDecimals(1);
    m_tuning->setSingleStep(0.5);
    m_tuning->setSuffix(QStringLiteral(" Hz"));
    m_tuning->setValue(m_settings.tuning);
    form->addRow(QStringLiteral("Master tuning (A4)"), m_tuning);

    layout->addLayout(form);
    layout->addWidget(makeHint(QStringLiteral(
        "EveryonePiano Linux uses a self-contained additive piano synthesizer. "
        "Choose a voicing here; the original VSTi instruments are Windows-only.")));
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void SettingsDialog::buildEffectsPage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    m_effectsEnabled = new QCheckBox(QStringLiteral("Enable keypress effects"));
    m_effectsEnabled->setChecked(m_settings.effectsEnabled);
    layout->addWidget(m_effectsEnabled);

    auto *tabs = new QTabWidget;

    // ---- Keypress effects -------------------------------------------------
    auto *effectsTab = new QWidget;
    auto *effectsLayout = new QVBoxLayout(effectsTab);
    effectsLayout->setContentsMargins(14, 14, 14, 14);
    effectsLayout->setSpacing(10);

    m_fadeOut = new QCheckBox(QStringLiteral("Fade Out"));
    m_fadeOut->setChecked(m_settings.fadeOut);
    m_outerGlow = new QCheckBox(QStringLiteral("Outer Glow"));
    m_outerGlow->setChecked(m_settings.outerGlow);
    effectsLayout->addWidget(m_fadeOut);
    effectsLayout->addWidget(m_outerGlow);

    auto *colorGroup = new QGroupBox(QStringLiteral("Color Settings"));
    auto *colorLayout = new QVBoxLayout(colorGroup);
    colorLayout->setSpacing(8);

    auto addColorRow = [this, colorLayout](const QString &label, bool left) {
        auto *row = new QHBoxLayout;
        row->setSpacing(6);
        auto *name = new QLabel(label);
        name->setFixedWidth(44);
        row->addWidget(name);

        auto *button = new QPushButton;
        button->setFixedSize(46, 24);
        button->setFocusPolicy(Qt::NoFocus);
        setColorButton(button, left ? m_settings.leftColor : m_settings.rightColor);
        if (left)
            m_leftColor = button;
        else
            m_rightColor = button;
        connect(button, &QPushButton::clicked, this, [this, left] { chooseColor(left); });
        row->addWidget(button);

        for (const QString &swatch : kSwatches) {
            auto *chip = new QPushButton;
            chip->setFixedSize(22, 22);
            chip->setFocusPolicy(Qt::NoFocus);
            chip->setToolTip(swatch);
            chip->setStyleSheet(QStringLiteral(
                "QPushButton { background: %1; border: 1px solid rgba(0,0,0,0.35);"
                " border-radius: 4px; } QPushButton:hover { border-color: white; }")
                                    .arg(swatch));
            const QColor color(swatch);
            connect(chip, &QPushButton::clicked, this, [this, left, color] {
                if (left) {
                    m_settings.leftColor = color;
                    setColorButton(m_leftColor, color);
                } else {
                    m_settings.rightColor = color;
                    setColorButton(m_rightColor, color);
                }
            });
            row->addWidget(chip);
        }
        row->addStretch(1);
        colorLayout->addLayout(row);
    };

    addColorRow(QStringLiteral("Left"), true);
    addColorRow(QStringLiteral("Right"), false);
    effectsLayout->addWidget(colorGroup);
    effectsLayout->addStretch(1);
    tabs->addTab(effectsTab, QStringLiteral("Keypress Effects"));

    // ---- Background -------------------------------------------------------
    auto *backgroundTab = new QWidget;
    auto *backgroundLayout = new QVBoxLayout(backgroundTab);
    backgroundLayout->setContentsMargins(14, 14, 14, 14);
    backgroundLayout->setSpacing(10);

    m_noBackground = new QRadioButton(QStringLiteral("No background picture"));
    m_customBackground = new QRadioButton(QStringLiteral("Custom background picture"));
    m_noBackground->setChecked(!m_settings.backgroundEnabled);
    m_customBackground->setChecked(m_settings.backgroundEnabled);
    backgroundLayout->addWidget(m_noBackground);
    backgroundLayout->addWidget(m_customBackground);

    auto *pathRow = new QHBoxLayout;
    m_backgroundPath = new QLineEdit(m_settings.backgroundPath);
    m_backgroundPath->setPlaceholderText(QStringLiteral("Choose an image…"));
    m_browseBackground = new QPushButton(QStringLiteral("Browse…"));
    connect(m_browseBackground, &QPushButton::clicked, this, &SettingsDialog::chooseBackground);
    pathRow->addWidget(m_backgroundPath, 1);
    pathRow->addWidget(m_browseBackground);
    backgroundLayout->addLayout(pathRow);

    auto *fitRow = new QHBoxLayout;
    m_stretch = new QRadioButton(QStringLiteral("Stretch"));
    m_crop = new QRadioButton(QStringLiteral("Crop"));
    m_stretch->setChecked(m_settings.backgroundStretch);
    m_crop->setChecked(!m_settings.backgroundStretch);
    fitRow->addWidget(m_stretch);
    fitRow->addWidget(m_crop);
    fitRow->addStretch(1);
    backgroundLayout->addLayout(fitRow);

    auto *opacityRow = new QHBoxLayout;
    opacityRow->addWidget(new QLabel(QStringLiteral("Opacity:")));
    m_opacity = new QSlider(Qt::Horizontal);
    m_opacity->setRange(0, 100);
    m_opacity->setValue(m_settings.backgroundOpacity);
    m_opacityValue = new QLabel(QStringLiteral("%1%").arg(m_settings.backgroundOpacity));
    m_opacityValue->setObjectName(QStringLiteral("ValueLabel"));
    m_opacityValue->setAlignment(Qt::AlignCenter);
    m_opacityValue->setFixedWidth(56);
    opacityRow->addWidget(m_opacity, 1);
    opacityRow->addWidget(m_opacityValue);
    backgroundLayout->addLayout(opacityRow);
    connect(m_opacity, &QSlider::valueChanged, this, [this](int value) {
        m_opacityValue->setText(QStringLiteral("%1%").arg(value));
    });

    auto updateBackgroundState = [this] {
        const bool custom = m_customBackground->isChecked();
        m_backgroundPath->setEnabled(custom);
        m_browseBackground->setEnabled(custom);
        m_stretch->setEnabled(custom);
        m_crop->setEnabled(custom);
        m_opacity->setEnabled(custom);
    };
    connect(m_noBackground, &QRadioButton::toggled, this, [updateBackgroundState](bool) {
        updateBackgroundState();
    });
    connect(m_customBackground, &QRadioButton::toggled, this, [updateBackgroundState](bool) {
        updateBackgroundState();
    });
    updateBackgroundState();

    backgroundLayout->addStretch(1);
    tabs->addTab(backgroundTab, QStringLiteral("Background"));

    layout->addWidget(tabs, 1);
    m_pages->addWidget(page);
}

void SettingsDialog::buildPluginPage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    layout->addWidget(makeHint(QStringLiteral(
        "EveryonePiano Linux has a built-in piano synthesizer and does not host "
        "Windows VSTi plug-ins.  You can still keep a list of SoundFont or "
        "plug-in directories here for reference and future support.")));

    m_pluginDirs = new QListWidget;
    m_pluginDirs->setObjectName(QStringLiteral("DeviceList"));
    m_pluginDirs->addItems(m_settings.pluginDirectories);
    layout->addWidget(m_pluginDirs, 1);

    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("Add…"));
    auto *remove = new QPushButton(QStringLiteral("Remove"));
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    connect(add, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Add audio source directory"));
        if (!dir.isEmpty() && !m_pluginDirs->findItems(dir, Qt::MatchExactly).size())
            m_pluginDirs->addItem(dir);
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        delete m_pluginDirs->takeItem(m_pluginDirs->currentRow());
    });

    m_pages->addWidget(page);
}

void SettingsDialog::buildMidiPage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    layout->addWidget(makeHint(QStringLiteral(
        "Connect a MIDI keyboard with ALSA or PipeWire.  EveryonePiano Linux "
        "subscribes to the selected port and plays incoming notes through the "
        "built-in instrument.")));

    auto *portRow = new QHBoxLayout;
    m_midiPorts = new QComboBox;
    auto *refresh = new QPushButton(QStringLiteral("Refresh"));
    portRow->addWidget(m_midiPorts, 1);
    portRow->addWidget(refresh);
    layout->addLayout(portRow);
    connect(refresh, &QPushButton::clicked, this, &SettingsDialog::refreshMidiPorts);

    m_midiStatus = new QLabel;
    m_midiStatus->setObjectName(QStringLiteral("SettingsHint"));
    layout->addWidget(m_midiStatus);

    auto *form = new QFormLayout;
    form->setSpacing(10);
    m_midiSync = new QCheckBox(QStringLiteral("Use MIDI sustain pedal (CC64)"));
    m_midiSync->setChecked(true);
    form->addRow(QString(), m_midiSync);

    m_midiOffset = new QSpinBox;
    m_midiOffset->setRange(-24, 24);
    m_midiOffset->setSuffix(QStringLiteral(" semitones"));
    m_midiOffset->setValue(m_settings.midiKeyOffset);
    form->addRow(QStringLiteral("Key offset"), m_midiOffset);
    layout->addLayout(form);
    layout->addStretch(1);

    refreshMidiPorts();
    m_pages->addWidget(page);
}

void SettingsDialog::buildGamingPage()
{
    QWidget *page = makePage();
    auto *layout = qobject_cast<QVBoxLayout *>(page->layout());

    layout->addWidget(makeHint(QStringLiteral(
        "Background mode keeps the window above other applications and hides "
        "the menu bar.  Key mapping lets you play the on-screen keyboard with "
        "a custom computer-key layout.  System-wide key transfer is only "
        "available on X11 sessions.")));

    m_backgroundMode = new QCheckBox(QStringLiteral("Turn on the background mode"));
    m_backgroundMode->setChecked(m_settings.backgroundMode);
    m_transferKeys = new QCheckBox(
        QStringLiteral("Transfer the key information to the system (X11 only)"));
    m_transferKeys->setChecked(m_settings.transferKeys);
    m_keyMapping = new QCheckBox(QStringLiteral("Turn on the key mapping"));
    m_keyMapping->setChecked(m_settings.keyMappingEnabled);
    layout->addWidget(m_backgroundMode);
    layout->addWidget(m_transferKeys);
    layout->addWidget(m_keyMapping);

    m_mappingList = new QListWidget;
    m_mappingList->setObjectName(QStringLiteral("DeviceList"));
    layout->addWidget(m_mappingList, 1);

    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("Add"));
    auto *edit = new QPushButton(QStringLiteral("Edit"));
    auto *remove = new QPushButton(QStringLiteral("Delete"));
    buttons->addStretch(1);
    buttons->addWidget(add);
    buttons->addWidget(edit);
    buttons->addWidget(remove);
    layout->addLayout(buttons);

    connect(add, &QPushButton::clicked, this, &SettingsDialog::addMapping);
    connect(edit, &QPushButton::clicked, this, &SettingsDialog::editMapping);
    connect(remove, &QPushButton::clicked, this, &SettingsDialog::deleteMapping);
    connect(m_mappingList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        editMapping();
    });

    refreshMappingList();
    m_pages->addWidget(page);
}

void SettingsDialog::refreshMidiPorts()
{
    if (!m_midiPorts)
        return;
    m_midiPorts->clear();
    m_ports = MidiInput::availablePorts();
    m_midiPorts->addItem(QStringLiteral("None (disabled)"), -1);
    m_midiPorts->addItem(QStringLiteral("Virtual input (for other apps)"), -2);
    for (int i = 0; i < m_ports.size(); ++i)
        m_midiPorts->addItem(m_ports[i].name, i);

    int selected = 0;
    if (m_settings.midiPortName == QStringLiteral("Virtual input")) {
        selected = 1;
    } else if (!m_settings.midiPortName.isEmpty()) {
        for (int i = 0; i < m_ports.size(); ++i) {
            if (m_ports[i].name == m_settings.midiPortName) {
                selected = i + 2;
                break;
            }
        }
    }
    m_midiPorts->setCurrentIndex(selected);

    if (!MidiInput::available()) {
        m_midiStatus->setText(QStringLiteral("MIDI support is not available in this build."));
    } else if (m_ports.isEmpty()) {
        m_midiStatus->setText(QStringLiteral(
            "No MIDI ports found.  Connect a keyboard and press Refresh."));
    } else {
        m_midiStatus->setText(QStringLiteral("%1 MIDI port(s) available.").arg(m_ports.size()));
    }
}

void SettingsDialog::chooseBackground()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Choose background picture"), m_backgroundPath->text(),
        QStringLiteral("Images (*.png *.jpg *.jpeg *.bmp *.webp *.svg)"));
    if (!path.isEmpty())
        m_backgroundPath->setText(path);
}

void SettingsDialog::chooseColor(bool left)
{
    const QColor current = left ? m_settings.leftColor : m_settings.rightColor;
    const QColor color = QColorDialog::getColor(current, this, QStringLiteral("Choose color"));
    if (!color.isValid())
        return;
    if (left) {
        m_settings.leftColor = color;
        setColorButton(m_leftColor, color);
    } else {
        m_settings.rightColor = color;
        setColorButton(m_rightColor, color);
    }
}

void SettingsDialog::setColorButton(QPushButton *button, const QColor &color)
{
    if (!button)
        return;
    button->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: 1px solid rgba(0,0,0,0.45);"
        " border-radius: 4px; } QPushButton:hover { border-color: white; }")
                              .arg(color.name()));
    button->setToolTip(color.name());
}

void SettingsDialog::refreshMappingList()
{
    if (!m_mappingList)
        return;
    const int current = m_mappingList->currentRow();
    m_mappingList->clear();
    for (const KeyMapping &mapping : m_settings.keyMappings) {
        auto *item = new QListWidgetItem(mapping.name, m_mappingList);
        item->setToolTip(mapping.definition);
    }
    if (current >= 0 && current < m_mappingList->count())
        m_mappingList->setCurrentRow(current);
    else if (m_mappingList->count() > 0)
        m_mappingList->setCurrentRow(0);
}

void SettingsDialog::addMapping()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Add key mapping"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *name = new QLineEdit;
    name->setPlaceholderText(QStringLiteral("My mapping"));
    auto *definition = new QPlainTextEdit;
    definition->setPlaceholderText(QStringLiteral("Q=C4\nW=D4\nE=E4"));
    definition->setMinimumHeight(140);
    form->addRow(QStringLiteral("Name"), name);
    form->addRow(QStringLiteral("Mappings"), definition);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    KeyMapping mapping;
    mapping.name = name->text().trimmed();
    if (mapping.name.isEmpty())
        mapping.name = QStringLiteral("Mapping %1").arg(m_settings.keyMappings.size() + 1);
    mapping.definition = definition->toPlainText();
    m_settings.keyMappings.append(mapping);
    refreshMappingList();
    m_mappingList->setCurrentRow(m_mappingList->count() - 1);
}

void SettingsDialog::editMapping()
{
    const int row = m_mappingList->currentRow();
    if (row < 0 || row >= m_settings.keyMappings.size())
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Edit key mapping"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *name = new QLineEdit(m_settings.keyMappings[row].name);
    auto *definition = new QPlainTextEdit(m_settings.keyMappings[row].definition);
    definition->setPlaceholderText(QStringLiteral("Q=C4\nW=D4\nE=E4"));
    definition->setMinimumHeight(140);
    form->addRow(QStringLiteral("Name"), name);
    form->addRow(QStringLiteral("Mappings"), definition);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_settings.keyMappings[row].name = name->text().trimmed();
    m_settings.keyMappings[row].definition = definition->toPlainText();
    refreshMappingList();
    m_mappingList->setCurrentRow(row);
}

void SettingsDialog::deleteMapping()
{
    const int row = m_mappingList->currentRow();
    if (row < 0 || row >= m_settings.keyMappings.size())
        return;
    if (m_settings.keyMappings.size() == 1)
        return;
    m_settings.keyMappings.remove(row);
    refreshMappingList();
}

void SettingsDialog::acceptSettings()
{
    // Audio
    if (m_deviceList->currentItem())
        m_settings.deviceName = m_deviceList->currentItem()->data(Qt::UserRole).toString();
    m_settings.bufferMs = m_delay->value();
    m_settings.volumePercent = m_volume->value();
    m_settings.metronome = m_metronome->isChecked();
    m_settings.metronomeBpm = m_bpm->value();

    // Instrument
    m_settings.preset = m_preset->currentData().toInt();
    m_settings.tuning = m_tuning->value();

    // Interface
    m_settings.theme = m_theme->currentData().toString();
    m_settings.showNoteNames = m_noteNames->isChecked();
    m_settings.showDegrees = m_degrees->isChecked();
    m_settings.showWaterfall = m_waterfall->isChecked();
    m_settings.scoreMapping = m_scoreMapping->isChecked();

    // Effects
    m_settings.effectsEnabled = m_effectsEnabled->isChecked();
    m_settings.fadeOut = m_fadeOut->isChecked();
    m_settings.outerGlow = m_outerGlow->isChecked();
    m_settings.backgroundEnabled = m_customBackground->isChecked();
    m_settings.backgroundPath = m_backgroundPath->text();
    m_settings.backgroundStretch = m_stretch->isChecked();
    m_settings.backgroundOpacity = m_opacity->value();

    // MIDI
    const int portIndex = m_midiPorts->currentData().toInt();
    if (portIndex == -2)
        m_settings.midiPortName = QStringLiteral("Virtual input");
    else if (portIndex >= 0 && portIndex < m_ports.size())
        m_settings.midiPortName = m_ports[portIndex].name;
    else
        m_settings.midiPortName.clear();
    m_settings.midiKeyOffset = m_midiOffset->value();
    m_settings.midiSustain = m_midiSync->isChecked();

    // Gaming mode
    m_settings.backgroundMode = m_backgroundMode->isChecked();
    m_settings.transferKeys = m_transferKeys->isChecked();
    m_settings.keyMappingEnabled = m_keyMapping->isChecked();
    m_settings.activeKeyMapping = qMax(0, m_mappingList->currentRow());

    // Plugins
    m_settings.pluginDirectories.clear();
    for (int i = 0; i < m_pluginDirs->count(); ++i)
        m_settings.pluginDirectories << m_pluginDirs->item(i)->text();

    accept();
}
