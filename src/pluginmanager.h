// SPDX-License-Identifier: MIT
// Third-party plugin discovery.
//
// Plugins live in a user-writable folder so they can be downloaded and dropped
// in without root access:
//
//   ~/.local/share/everyonepiano-linux/plugins/<Plugin Name>/
//
// A plugin folder is recognised by a manifest file named `plugin.json` (or
// `plugin.ini`) describing what it is.  Supported kinds are VST3 bundles and
// SoundFonts; anything else is still listed so the user can see it was found.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace plugins {

enum class Kind {
    Vst3,
    SoundFont,
    Unknown,
};

struct PluginInfo {
    QString name;
    QString version;
    QString author;
    QString description;
    Kind kind = Kind::Unknown;

    // Absolute path to the folder the plugin was found in.
    QString directory;
    // Path to the loadable module / file (VST3 bundle or .sf2), when found.
    QString modulePath;
    // Extra parameters the manifest exposes for a simple control panel.
    struct Param {
        QString id;
        QString label;
        int minimum = 0;
        int maximum = 127;
        int value = 0;
    };
    QVector<Param> parameters;

    QString kindName() const;
    bool isValid() const { return !name.isEmpty(); }
};

// The writable plugin root, created on demand.
QString pluginDirectory();
void ensurePluginDirectory();

// Scan the plugin root (and any extra directories) for plugins.
QVector<PluginInfo> scan(const QStringList &extraDirectories = {});

// Extract a .zip download into its own folder under the plugin root.
// Returns the created directory, or an empty string on failure.
QString installFromZip(const QString &zipPath, QString *error = nullptr);

// A short human readable summary used in the Plugins menu.
QString summary(const PluginInfo &plugin);

} // namespace plugins
