// SPDX-License-Identifier: MIT
// A small control panel for one discovered plugin.
//
// It lists what the plugin is and, when the plugin manifest exposes
// parameters, lets the user adjust them.  Values are persisted through the
// supplied settings object; the audio engine can read them back.
#include "plugindialog.h"
#include "pluginmanager.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QVBoxLayout>

PluginDialog::PluginDialog(const plugins::PluginInfo &plugin, QWidget *parent)
    : QDialog(parent)
    , m_plugin(plugin)
{
    setWindowTitle(QStringLiteral("Plugin — %1").arg(plugin.name));
    setMinimumWidth(460);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    auto *title = new QLabel(plugin.name);
    title->setObjectName(QStringLiteral("SongTitle"));
    layout->addWidget(title);

    auto *details = new QFormLayout;
    details->setHorizontalSpacing(14);
    details->addRow(QStringLiteral("Type"), new QLabel(plugin.kindName()));
    if (!plugin.version.isEmpty())
        details->addRow(QStringLiteral("Version"), new QLabel(plugin.version));
    if (!plugin.author.isEmpty())
        details->addRow(QStringLiteral("Author"), new QLabel(plugin.author));

    auto *path = new QLineEdit(plugin.modulePath.isEmpty() ? plugin.directory
                                                           : plugin.modulePath);
    path->setReadOnly(true);
    path->setToolTip(path->text());
    details->addRow(QStringLiteral("Location"), path);
    layout->addLayout(details);

    if (!plugin.description.isEmpty()) {
        auto *description = new QLabel(plugin.description);
        description->setWordWrap(true);
        description->setObjectName(QStringLiteral("SettingsHint"));
        layout->addWidget(description);
    }

    if (!plugin.parameters.isEmpty()) {
        auto *controls = new QGroupBox(QStringLiteral("Controls"));
        auto *form = new QFormLayout(controls);
        QSettings settings;
        for (const plugins::PluginInfo::Param &param : plugin.parameters) {
            const QString key = QStringLiteral("plugins/%1/%2")
                                    .arg(plugin.name, param.id);
            const int stored = settings.value(key, param.value).toInt();

            auto *row = new QHBoxLayout;
            auto *slider = new QSlider(Qt::Horizontal);
            slider->setRange(param.minimum, param.maximum);
            slider->setValue(stored);
            auto *value = new QLabel(QString::number(stored));
            value->setObjectName(QStringLiteral("ValueLabel"));
            value->setAlignment(Qt::AlignCenter);
            value->setFixedWidth(52);
            row->addWidget(slider, 1);
            row->addWidget(value);
            form->addRow(param.label.isEmpty() ? param.id : param.label, row);

            connect(slider, &QSlider::valueChanged, this,
                    [this, key, value](int v) {
                        value->setText(QString::number(v));
                        QSettings().setValue(key, v);
                        emit parameterChanged(key, v);
                    });
        }
        layout->addWidget(controls);
    } else {
        auto *hint = new QLabel(QStringLiteral(
            "This plugin does not declare any parameters in its manifest.  "
            "Add a \"parameters\" array to plugin.json to expose controls here."));
        hint->setWordWrap(true);
        hint->setObjectName(QStringLiteral("SettingsHint"));
        layout->addWidget(hint);
    }

    auto *note = new QLabel(QStringLiteral(
        "EveryonePiano Linux loads its own piano engine for playback.  VST3 "
        "plugins are discovered and can be inspected here; hosted audio is not "
        "processed through them yet."));
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("SettingsHint"));
    layout->addWidget(note);

    layout->addStretch(1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
