// SPDX-License-Identifier: MIT
#pragma once

#include "pluginmanager.h"

#include <QDialog>

// Simple control panel shown for one discovered plugin.
class PluginDialog : public QDialog {
    Q_OBJECT
public:
    explicit PluginDialog(const plugins::PluginInfo &plugin, QWidget *parent = nullptr);

signals:
    void parameterChanged(const QString &key, int value);

private:
    plugins::PluginInfo m_plugin;
};
