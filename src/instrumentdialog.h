// SPDX-License-Identifier: MIT
#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// Browser for the full instrument database: every bank plus drum key maps.
class InstrumentDialog : public QDialog {
    Q_OBJECT
public:
    InstrumentDialog(int currentProgram, bool currentIsDrums, QWidget *parent = nullptr);

    // -1 when a drum key map (rather than a pitched program) is selected.
    int selectedProgram() const;
    bool isDrumSelection() const;
    int selectedDrumKit() const;
    QString selectedName() const;
    bool clearRequested() const { return m_clearRequested; }

signals:
    void previewRequested(int program);

private:
    void rebuildList();
    void updatePreview();
    void audition();

    QComboBox *m_bank = nullptr;
    QLineEdit *m_filter = nullptr;
    QTreeWidget *m_list = nullptr;
    QLabel *m_preview = nullptr;
    QPushButton *m_audition = nullptr;
    bool m_clearRequested = false;
};
