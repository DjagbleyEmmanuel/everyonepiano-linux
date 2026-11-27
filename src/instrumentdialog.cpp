// SPDX-License-Identifier: MIT
// Instrument picker: browse every bank from the VMPK instrument database
// (General MIDI, Roland GS, Yamaha XG) and audition programs before choosing.
#include "instrumentdialog.h"
#include "instruments.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

InstrumentDialog::InstrumentDialog(int currentProgram, bool currentIsDrums,
                                   QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Instrument"));
    resize(560, 620);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    auto *bankRow = new QHBoxLayout;
    bankRow->addWidget(new QLabel(QStringLiteral("Bank:")));
    m_bank = new QComboBox;
    for (const instruments::Bank &bank : instruments::banks())
        m_bank->addItem(bank.name);
    for (const instruments::DrumKit &kit : instruments::drumKits())
        m_bank->addItem(QStringLiteral("Drums: %1").arg(kit.name));
    bankRow->addWidget(m_bank, 1);
    layout->addLayout(bankRow);

    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(QStringLiteral("Filter programs…"));
    m_filter->setClearButtonEnabled(true);
    layout->addWidget(m_filter);

    m_list = new QTreeWidget;
    m_list->setHeaderHidden(true);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_list, 1);

    m_preview = new QLabel;
    m_preview->setObjectName(QStringLiteral("SettingsHint"));
    layout->addWidget(m_preview);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *clearButton = buttons->addButton(QStringLiteral("Deactivate (off)"), QDialogButtonBox::ActionRole);
    clearButton->setToolTip(QStringLiteral("Turn off the built-in instrument (leaves external plugins alone)"));
    m_audition = buttons->addButton(QStringLiteral("Play"), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_audition, &QPushButton::clicked, this, &InstrumentDialog::audition);
    connect(clearButton, &QPushButton::clicked, this, [this] {
        m_clearRequested = true;
        accept();
    });
    connect(m_bank, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &InstrumentDialog::rebuildList);
    connect(m_filter, &QLineEdit::textChanged, this, &InstrumentDialog::rebuildList);
    connect(m_list, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *, QTreeWidgetItem *) {
        updatePreview();
    });
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *, int) {
        if (selectedProgram() >= 0)
            accept();
    });

    // Preselect what is currently playing.
    const int soundBanks = instruments::banks().size();
    if (currentIsDrums) {
        if (!instruments::drumKits().isEmpty())
            m_bank->setCurrentIndex(soundBanks);   // first drum kit
    } else {
        // Prefer the bank that already contains the current program.
        for (int i = 0; i < soundBanks; ++i) {
            const instruments::Bank &bank = instruments::banks().at(i);
            bool contains = false;
            for (const instruments::Program &program : bank.programs) {
                if (program.number == currentProgram) {
                    contains = true;
                    break;
                }
            }
            if (contains) {
                m_bank->setCurrentIndex(i);
                break;
            }
        }
    }
    rebuildList();

    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_list->topLevelItem(i);
        if (!item->data(0, Qt::UserRole + 1).toBool()
            && item->data(0, Qt::UserRole).toInt() == currentProgram) {
            m_list->setCurrentItem(item);
            m_list->scrollToItem(item);
            break;
        }
    }
}

void InstrumentDialog::rebuildList()
{
    m_list->clear();
    const QString needle = m_filter->text().trimmed();
    const int index = m_bank->currentIndex();
    if (index < 0)
        return;

    const int soundBanks = instruments::banks().size();

    if (index < soundBanks) {
        const instruments::Bank &bank = instruments::banks().at(index);
        for (const instruments::Program &program : bank.programs) {
            if (!needle.isEmpty()
                && !program.name.contains(needle, Qt::CaseInsensitive))
                continue;
            auto *item = new QTreeWidgetItem(m_list);
            item->setText(0, QStringLiteral("%1  ·  %2")
                                 .arg(program.name)
                                 .arg(program.number + 1));
            item->setData(0, Qt::UserRole, program.number);
            item->setData(0, Qt::UserRole + 1, false);   // not drums
        }
    } else {
        const int kitIndex = index - soundBanks;
        if (kitIndex < 0 || kitIndex >= instruments::drumKits().size())
            return;
        const instruments::DrumKit &kit = instruments::drumKits().at(kitIndex);
        for (const instruments::Program &note : kit.notes) {
            if (!needle.isEmpty()
                && !note.name.contains(needle, Qt::CaseInsensitive))
                continue;
            auto *item = new QTreeWidgetItem(m_list);
            item->setText(0, QStringLiteral("%1  ·  note %2")
                                 .arg(note.name)
                                 .arg(note.number));
            item->setData(0, Qt::UserRole, note.number);
            item->setData(0, Qt::UserRole + 1, true);    // drum mapping
        }
    }
    if (m_list->topLevelItemCount() > 0 && !m_list->currentItem())
        m_list->setCurrentItem(m_list->topLevelItem(0));
    updatePreview();
}

void InstrumentDialog::updatePreview()
{
    QTreeWidgetItem *item = m_list->currentItem();
    if (!item) {
        m_preview->clear();
        return;
    }
    const bool drums = item->data(0, Qt::UserRole + 1).toBool();
    m_preview->setText(drums
        ? QStringLiteral("Bank: %1 — drum key map").arg(m_bank->currentText())
        : QStringLiteral("Bank: %1 · program %2 of 128")
              .arg(m_bank->currentText())
              .arg(item->data(0, Qt::UserRole).toInt() + 1));
    m_audition->setEnabled(true);
}

int InstrumentDialog::selectedProgram() const
{ QTreeWidgetItem *item=m_list->currentItem(); if(!item||item->data(0,Qt::UserRole+1).toBool()) return -1; return item->data(0,Qt::UserRole).toInt(); }
bool InstrumentDialog::isDrumSelection() const{ QTreeWidgetItem*it=m_list->currentItem(); return it && it->data(0,Qt::UserRole+1).toBool(); }
int InstrumentDialog::selectedDrumKit() const{
    const int soundBanks=instruments::banks().size();
    int idx=m_bank->currentIndex();
    return idx>=soundBanks ? idx-soundBanks : -1;
}

QString InstrumentDialog::selectedName() const
{
    QTreeWidgetItem *item = m_list->currentItem();
    return item ? item->text(0) : QString();
}

void InstrumentDialog::audition()
{
    if(isDrumSelection()){ emit previewRequested(-1000 - selectedDrumKit()); return; }
    const int program=selectedProgram(); if(program>=0) emit previewRequested(program);
}
