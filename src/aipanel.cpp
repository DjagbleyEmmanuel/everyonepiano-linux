// SPDX-License-Identifier: MIT
#include "aipanel.h"
#include "ai.h"
#include "knobwidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSplitter>
#include <QButtonGroup>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QSettings>

// Small helper: a labeled spin row
static QHBoxLayout *spinRow(QWidget *parent, QLabel *&label, QSpinBox *spin, const QString &suffix)
{
    (void)parent;
    auto *row = new QHBoxLayout;
    row->setContentsMargins(0,0,0,0);
    row->setSpacing(6);
    label = new QLabel;
    label->setObjectName(QStringLiteral("SettingsHint"));
    spin->setSuffix(suffix);
    row->addWidget(label);
    row->addWidget(spin);
    row->addStretch(1);
    return row;
}

AiPanel::AiPanel(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("AI Score Generator"));
    setObjectName(QStringLiteral("AiPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    // Modern, resizable: small default, real minimum, scrollable tabs so
    // nothing overlaps on small screens (previous fixed 720×620 + group
    // boxes stacked without scroll caused overlay on resize).
    setMinimumSize(560, 420);
    resize(660, 560);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(8);

    // --- header: context + status dot (compact, wraps in two lines max) ---
    auto *header = new QHBoxLayout;
    m_ctxLabel = new QLabel;
    m_ctxLabel->setWordWrap(true);
    m_ctxLabel->setObjectName(QStringLiteral("SettingsHint"));
    m_ctxLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_dot = new QLabel(QStringLiteral("●"));
    m_dot->setToolTip(QStringLiteral("Connection status"));
    header->addWidget(m_ctxLabel, 1);
    header->addWidget(m_dot);
    root->addLayout(header);

    auto *split = new QSplitter(Qt::Vertical);
    split->setChildrenCollapsible(false);
    root->addWidget(split, 1);

    // --- top: tabbed settings (scrollable, never overlaps) ---
    auto *tabs = new QTabWidget;
    tabs->setMinimumHeight(220);
    split->addWidget(tabs);

    // CONNECTION TAB
    {
        auto *page = new QWidget;
        page->setObjectName(QStringLiteral("ControlPanel"));
        page->setAttribute(Qt::WA_StyledBackground, true);
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        area->setWidget(page);
        area->viewport()->setObjectName(QStringLiteral("ControlPanel"));
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(12, 10, 12, 10);
        lay->setSpacing(8);

        auto *form = new QFormLayout;
        form->setSpacing(8);
        m_preset = new QComboBox;
        m_preset->setEditable(true);
        m_preset->setInsertPolicy(QComboBox::InsertAtBottom);
        m_preset->addItems({QStringLiteral("LM Studio (local)"), QStringLiteral("llama.cpp server"),
                            QStringLiteral("Ollama"), QStringLiteral("OpenAI"), QStringLiteral("Groq"),
                            QStringLiteral("DeepSeek"), QStringLiteral("Custom…"), QStringLiteral("Offline demo")});
        m_preset->setCurrentIndex(0);
        m_preset->setToolTip(QStringLiteral("Pick a provider or type a custom name"));
        m_endpoint = new QLineEdit;
        m_endpoint->setText(QStringLiteral("http://127.0.0.1:1234/v1/chat/completions"));
        m_endpoint->setPlaceholderText(QStringLiteral("https://api.example.com/v1/chat/completions"));
        m_endpoint->setClearButtonEnabled(true);
        m_endpoint->setToolTip(QStringLiteral("Full URL or base URL — we add /v1/chat/completions automatically. Custom clouds can leave the full path."));
        m_model = new QLineEdit;
        m_model->setText(QStringLiteral("local-model"));
        m_model->setPlaceholderText(QStringLiteral("gpt-4o-mini / llama-3.1-8b / …"));
        m_model->setClearButtonEnabled(true);
        m_apiKey = new QLineEdit;
        m_apiKey->setEchoMode(QLineEdit::Password);
        m_apiKey->setPlaceholderText(QStringLiteral("(blank for local servers)"));
        m_apiKey->setClearButtonEnabled(true);
        m_showKey = new QCheckBox(QStringLiteral("Show"));
        m_showKey->setFocusPolicy(Qt::NoFocus);
        auto *keyRow = new QHBoxLayout;
        keyRow->setContentsMargins(0,0,0,0);
        keyRow->addWidget(m_apiKey, 1); keyRow->addWidget(m_showKey);

        m_temp = new QSlider(Qt::Horizontal);
        m_temp->setRange(0, 200);
        m_temp->setValue(70);
        m_tempLabel = new QLabel(QStringLiteral("0.70"));
        m_tempLabel->setFixedWidth(36);
        auto *tempRow = new QHBoxLayout;
        tempRow->setContentsMargins(0,0,0,0);
        tempRow->addWidget(m_temp, 1); tempRow->addWidget(m_tempLabel);

        form->addRow(QStringLiteral("Provider"), m_preset);
        form->addRow(QStringLiteral("Endpoint"), m_endpoint);
        form->addRow(QStringLiteral("Model"), m_model);
        form->addRow(QStringLiteral("API key"), keyRow);
        form->addRow(QStringLiteral("Temperature"), tempRow);
        m_maxTokens = new QSpinBox;
        m_maxTokens->setRange(1024, 32768);
        m_maxTokens->setSingleStep(1024);
        m_maxTokens->setValue(8192);
        m_maxTokens->setToolTip(QStringLiteral("Reasoning models need many tokens to think. If generation is cut off or times out, raise this."));
        form->addRow(QStringLiteral("Max tokens"), m_maxTokens);
        lay->addLayout(form);
        lay->addStretch(1);

        auto *hint = new QLabel(QStringLiteral("Custom: paste any OpenAI-compatible base URL (e.g. https://api.deepseek.com) — /v1/chat/completions is appended. API keys are stored locally only."));
        hint->setWordWrap(true); hint->setObjectName(QStringLiteral("SettingsHint"));
        lay->addWidget(hint);
        tabs->addTab(area, QStringLiteral("Connection"));
    }

    // PROMPT & LENGTH TAB
    {
        auto *page = new QWidget;
        page->setObjectName(QStringLiteral("ControlPanel"));
        page->setAttribute(Qt::WA_StyledBackground, true);
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        area->setWidget(page);
        area->viewport()->setObjectName(QStringLiteral("ControlPanel"));
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(12, 10, 12, 10);
        lay->setSpacing(8);

        auto *examples = new QComboBox;
        examples->setEditable(true);
        examples->addItems({QStringLiteral("A cheerful 12-bar blues in C, 120 BPM"),
                            QStringLiteral("Happy birthday in C major"),
                            QStringLiteral("A gentle minor ballad, 72 BPM"),
                            QStringLiteral("Upbeat pop arpeggio in G, 128 BPM"),
                            QStringLiteral("Classical minuet in C, 100 BPM"),
                            QStringLiteral("Dark cinematic piano, D minor, slow")});
        examples->setCurrentText(QStringLiteral("A cheerful 12-bar blues in C, 120 BPM"));
        examples->setToolTip(QStringLiteral("Pick an example or type your own"));
        lay->addWidget(examples);

        m_prompt = new QTextEdit;
        m_prompt->setMinimumHeight(64);
        m_prompt->setMaximumHeight(96);
        m_prompt->setPlaceholderText(QStringLiteral("Describe the score…"));
        m_prompt->setText(QStringLiteral("A cheerful 12-bar blues in C, 120 BPM"));
        m_prompt->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        lay->addWidget(m_prompt);

        // Length + tempo as 3D knobs (replaces spins + stuck chips)
        auto *knobs = new QHBoxLayout;
        knobs->setSpacing(24);
        auto *lenWrap = new QWidget;
        auto *lenLay = new QVBoxLayout(lenWrap);
        lenLay->setContentsMargins(0,0,0,0);
        m_duration = new KnobWidget;
        m_duration->setRange(5, 300, 1);
        m_duration->setValue(20);
        m_duration->setSuffix(QStringLiteral(" s"));
        m_duration->setTitle(QStringLiteral("LENGTH"));
        m_duration->setToolTip(QStringLiteral("How long the generated score should play — drag up/down, scroll, or click ticks"));
        // Custom length field (type any seconds; knob stays in sync) — no chips.
        auto *lenFieldRow = new QHBoxLayout;
        auto *lenFieldLabel = new QLabel(QStringLiteral("Custom:"));
        lenFieldLabel->setObjectName(QStringLiteral("SettingsHint"));
        m_customLen = new QSpinBox;
        m_customLen->setRange(5, 300);
        m_customLen->setValue(60);
        m_customLen->setSuffix(QStringLiteral(" s"));
        m_customLen->setToolTip(QStringLiteral("Type any length 5–300 seconds; the knob follows"));
        connect(m_customLen, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v){ m_duration->setValue(v); });
        connect(m_duration, &KnobWidget::valueChanged, this, [this](int v){
            QSignalBlocker b(m_customLen);
            m_customLen->setValue(v);
        });
        lenFieldRow->addWidget(lenFieldLabel);
        lenFieldRow->addWidget(m_customLen);
        lenFieldRow->addStretch(1);
        lenLay->addWidget(m_duration, 0, Qt::AlignHCenter);
        lenLay->addLayout(lenFieldRow);

        auto *tempoWrap = new QWidget;
        auto *tempoLay = new QVBoxLayout(tempoWrap);
        tempoLay->setContentsMargins(0,0,0,0);
        m_tempo = new KnobWidget;
        m_tempo->setRange(40, 220, 1);
        m_tempo->setValue(120);
        m_tempo->setSuffix(QStringLiteral(" BPM"));
        m_tempo->setTitle(QStringLiteral("TEMPO"));
        m_tempo->setToolTip(QStringLiteral("BPM — drag up/down or scroll"));
        tempoLay->addWidget(m_tempo, 0, Qt::AlignHCenter);
        auto *tempoCap = new QLabel(QStringLiteral("BPM"));
        tempoCap->setAlignment(Qt::AlignHCenter);
        tempoCap->setObjectName(QStringLiteral("SettingsHint"));
        tempoLay->addWidget(tempoCap);

        knobs->addWidget(lenWrap);
        knobs->addWidget(tempoWrap);
        knobs->addStretch(1);
        lay->addLayout(knobs);

        m_durationHint = new QLabel;
        m_durationHint->setWordWrap(true);
        m_durationHint->setObjectName(QStringLiteral("SettingsHint"));
        lay->addWidget(m_durationHint);
        lay->addStretch(1);
        tabs->addTab(area, QStringLiteral("Prompt & length"));

        connect(examples, &QComboBox::activated, this, [this, examples](int idx){
            if (idx>=0) m_prompt->setPlainText(examples->itemText(idx));
        });
        connect(m_duration, &KnobWidget::valueChanged, this, &AiPanel::updateDurationLabel);
        connect(m_tempo, &KnobWidget::valueChanged, this, &AiPanel::updateDurationLabel);
    }

    // PREVIEW TAB
    {
        auto *page = new QWidget;
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(8, 8, 8, 8);
        m_preview = new QTextEdit;
        m_preview->setPlaceholderText(QStringLiteral("{ \"title\": …, \"tempo_bpm\": …, \"notes\": […] }"));
        m_preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        lay->addWidget(m_preview);
        tabs->addTab(page, QStringLiteral("Preview"));
    }

    // --- bottom: persistent actions + status ---
    auto *actions = new QWidget;
    auto *aLay = new QVBoxLayout(actions);
    aLay->setContentsMargins(0, 0, 0, 0);
    aLay->setSpacing(6);
    auto *btnRow = new QHBoxLayout;
    m_testBtn = new QPushButton(QStringLiteral("Test"));
    m_genBtn = new QPushButton(QStringLiteral("Generate"));
    m_regenBtn = new QPushButton(QStringLiteral("Regenerate"));
    auto *demoBtn = new QPushButton(QStringLiteral("Demo"));
    m_playBtn = new QPushButton(QStringLiteral("▶ Play"));
    m_saveBtn = new QPushButton(QStringLiteral("Save .eop…"));
    m_genBtn->setObjectName(QStringLiteral("PlayButton"));
    for (auto *b : {m_testBtn, m_genBtn, m_regenBtn, demoBtn, m_playBtn, m_saveBtn}) b->setFocusPolicy(Qt::NoFocus);
    m_testBtn->setToolTip(QStringLiteral("GET /v1/models"));
    m_genBtn->setToolTip(QStringLiteral("Send the prompt to the LLM"));
    m_regenBtn->setToolTip(QStringLiteral("Same prompt, new variation"));
    m_playBtn->setEnabled(false); m_saveBtn->setEnabled(false);
    btnRow->addWidget(m_testBtn); btnRow->addWidget(m_genBtn); btnRow->addWidget(m_regenBtn); btnRow->addWidget(demoBtn);
    btnRow->addStretch(1); btnRow->addWidget(m_playBtn); btnRow->addWidget(m_saveBtn);
    aLay->addLayout(btnRow);
    m_status = new QLabel(QStringLiteral("Ready"));
    m_status->setObjectName(QStringLiteral("SettingsHint"));
    m_status->setWordWrap(true);
    aLay->addWidget(m_status);
    split->addWidget(actions);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 0);

    m_client = new LlmClient(this);
    loadConnectionSettings();
    updateDurationLabel();

    connect(m_preset, &QComboBox::activated, this, &AiPanel::applyPreset);
    connect(m_preset, &QComboBox::textActivated, this, [this](const QString& t){
        // Custom provider name typed by user — save it to the list and settings
        if (m_preset->findText(t) < 0) m_preset->addItem(t);
    });
    connect(m_temp, &QSlider::valueChanged, this, [this](int v){ m_tempLabel->setText(QString::number(v/100.0,'f',2)); });
    connect(m_showKey, &QCheckBox::toggled, this, [this](bool on){
        m_apiKey->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    connect(m_endpoint, &QLineEdit::textChanged, this, [this](const QString&){
        // Keep the URL field readable; normalize on Generate
    });

    connect(m_testBtn, &QPushButton::clicked, this, [this]{
        m_client->setEndpoint(normalizedEndpoint(m_endpoint->text()));
        m_client->setModel(m_model->text());
        m_client->setApiKey(m_apiKey->text());
        saveConnectionSettings();
        m_status->setText(QStringLiteral("Testing…"));
        m_client->testConnection();
    });
    connect(m_client, &LlmClient::connectionResult, this, [this](bool ok, const QString& detail){
        m_status->setText(detail);
        m_dot->setStyleSheet(ok ? QStringLiteral("color:#4ade80") : QStringLiteral("color:#f87171"));
        QMessageBox::information(this, ok?QStringLiteral("Connection OK"):QStringLiteral("Connection failed"), detail);
    });
    connect(m_genBtn, &QPushButton::clicked, this, &AiPanel::onGenerate);
    connect(m_regenBtn, &QPushButton::clicked, this, &AiPanel::onRegenerate);
    connect(demoBtn, &QPushButton::clicked, this, &AiPanel::onDemo);
    connect(m_playBtn, &QPushButton::clicked, this, &AiPanel::onPlay);
    connect(m_saveBtn, &QPushButton::clicked, this, &AiPanel::onSave);

    connect(m_client, &LlmClient::busyChanged, this, [this](bool busy){
        m_genBtn->setEnabled(!busy); m_regenBtn->setEnabled(!busy);
        if(busy) m_status->setText(QStringLiteral("Waiting for the model…"));
    });
    connect(m_client, &LlmClient::progress, this, [this](const QString& s){ m_status->setText(s); });
    connect(m_client, &LlmClient::error, this, [this](const QString& s){
        m_status->setText(s);
        m_dot->setStyleSheet(QStringLiteral("color:#f87171"));
        QMessageBox::warning(this, QStringLiteral("AI error"), s);
    });
    connect(m_client, &LlmClient::generatedSong, this, [this](const eop::Song& song, const QString& raw){
        m_song = song; m_rawJson = raw; m_preview->setPlainText(raw);
        m_playBtn->setEnabled(true); m_saveBtn->setEnabled(true);
        m_dot->setStyleSheet(QStringLiteral("color:#4ade80"));
        m_status->setText(QStringLiteral("Generated: %1 (%2 notes, %.1fs)").arg(song.header.title).arg(song.events.size()/2).arg(song.durationMs/1000.0));
        m_regenCount++;
    });
}

void AiPanel::setContext(const QString &instrument, double tuningHz, const QString &scaleName, int tempoBpm)
{
    m_instrument=instrument; m_tuning=tuningHz; m_scaleName=scaleName; m_tempoBpm=tempoBpm;
    if(m_tempo) m_tempo->setValue(tempoBpm);
    m_ctxLabel->setText(QStringLiteral("%1 · A4=%2 Hz · %3").arg(instrument, QString::number(tuningHz, 'f', 0), scaleName.isEmpty()?QStringLiteral("C major"):scaleName));
}

QString AiPanel::normalizedEndpoint(const QString &raw) const
{
    QString s = raw.trimmed();
    if (s.isEmpty() || s == QStringLiteral("offline")) return s;
    if (s.contains("/v1/chat/completions")) return s;
    if (s.contains("/chat/completions")) return s;
    // Bare base URL: https://api.example.com  ->  .../v1/chat/completions
    if (s.endsWith('/')) s.chop(1);
    return s + QStringLiteral("/v1/chat/completions");
}

void AiPanel::updateDurationLabel()
{
    if (!m_duration || !m_tempo || !m_durationHint) return;
    int secs = m_duration->value();
    int bpm = m_tempo->value();
    double bars = secs * bpm / 60.0 / 4.0; // 4/4
    int approxNotes = int(secs * 1.8); // ~1.8 notes/sec average density
    m_durationHint->setText(QStringLiteral("≈ %1 seconds (%2 bars at %3 BPM, ~%4 notes). Longer scores need more tokens — the app raises max_tokens automatically.")
        .arg(secs).arg(QString::number(bars, 'f', 1)).arg(bpm).arg(approxNotes));
}

void AiPanel::applyPreset(int index)
{
    QString key = m_preset->itemText(index);
    if (key == QStringLiteral("LM Studio (local)")) { m_endpoint->setText(QStringLiteral("http://127.0.0.1:1234/v1/chat/completions")); m_model->setText(QStringLiteral("local-model")); }
    else if (key == QStringLiteral("llama.cpp server")) { m_endpoint->setText(QStringLiteral("http://127.0.0.1:8080/v1/chat/completions")); m_model->setText(QStringLiteral("local-model")); }
    else if (key == QStringLiteral("Ollama")) { m_endpoint->setText(QStringLiteral("http://127.0.0.1:11434/v1/chat/completions")); m_model->setText(QStringLiteral("llama3.1")); }
    else if (key == QStringLiteral("OpenAI")) { m_endpoint->setText(QStringLiteral("https://api.openai.com/v1/chat/completions")); m_model->setText(QStringLiteral("gpt-4o-mini")); }
    else if (key == QStringLiteral("Groq")) { m_endpoint->setText(QStringLiteral("https://api.groq.com/openai/v1/chat/completions")); m_model->setText(QStringLiteral("llama-3.1-8b-instant")); }
    else if (key == QStringLiteral("DeepSeek")) { m_endpoint->setText(QStringLiteral("https://api.deepseek.com/chat/completions")); m_model->setText(QStringLiteral("deepseek-chat")); }
    else if (key == QStringLiteral("Custom…")) { /* keep user's values for custom */ }
    else if (key == QStringLiteral("Offline demo")) { m_endpoint->setText(QStringLiteral("offline")); }
    else {
        // Custom provider name typed by user: try stored settings for that name
        QSettings st;
        QString ep = st.value(QStringLiteral("ai/custom/") + key + "/endpoint").toString();
        if (!ep.isEmpty()) m_endpoint->setText(ep);
        QString mod = st.value(QStringLiteral("ai/custom/") + key + "/model").toString();
        if (!mod.isEmpty()) m_model->setText(mod);
    }
}

void AiPanel::saveConnectionSettings()
{
    QString provider = m_preset ? m_preset->currentText() : QString();
    QString ep = normalizedEndpoint(m_endpoint->text());
    saveAiSettings(ep, m_model->text(), m_apiKey->text(), m_temp->value()/100.0);
    // Per-provider storage so switching providers keeps each cloud's key/endpoint
    if (!provider.isEmpty() && provider != QStringLiteral("Offline demo")) {
        QSettings st;
        st.setValue(QStringLiteral("ai/custom/") + provider + "/endpoint", m_endpoint->text());
        st.setValue(QStringLiteral("ai/custom/") + provider + "/model", m_model->text());
        st.setValue(QStringLiteral("ai/custom/") + provider + "/apiKey", m_apiKey->text());
    }
    QSettings st;
    st.setValue("ai/maxTokens", m_maxTokens ? m_maxTokens->value() : 8192);
    st.setValue("ai/durationSec", m_duration ? m_duration->value() : 60);
    st.setValue("ai/tempoBpm", m_tempo ? m_tempo->value() : 120);
    st.setValue("ai/provider", provider);
}

void AiPanel::loadConnectionSettings()
{
    QString ep, mod, key; double t;
    loadAiSettings(&ep,&mod,&key,&t);
    if(!ep.isEmpty()) m_endpoint->setText(ep);
    if(!mod.isEmpty()) m_model->setText(mod);
    m_apiKey->setText(key);
    m_temp->setValue(int(t*100));
    QSettings st;
    if (m_maxTokens) m_maxTokens->setValue(st.value("ai/maxTokens", 8192).toInt());
    m_duration->setValue(st.value("ai/durationSec", 60).toInt());
    if(m_customLen) m_customLen->setValue(m_duration->value());
    m_tempo->setValue(st.value("ai/tempoBpm", 120).toInt());
    QString prov = st.value("ai/provider", "LM Studio (local)").toString();
    int idx = m_preset->findText(prov);
    if (idx >= 0) m_preset->setCurrentIndex(idx);
    else if (!prov.isEmpty()) {
        if (m_preset->findText(prov) < 0) m_preset->addItem(prov);
        m_preset->setCurrentIndex(m_preset->findText(prov));
    }
}

void AiPanel::onGenerate()
{
    QString ep = normalizedEndpoint(m_endpoint->text());
    m_client->setEndpoint(ep);
    m_client->setModel(m_model->text());
    m_client->setApiKey(m_apiKey->text());
    m_client->setTemperature(m_temp->value()/100.0);
    int secs = m_duration ? m_duration->value() : 20;
    // User-controlled cap (reasoning models burn tokens thinking before the JSON).
    m_client->setMaxTokens(m_maxTokens ? m_maxTokens->value() : 8192);
    saveConnectionSettings();
    if (m_prompt->toPlainText().trimmed().isEmpty()) { m_status->setText(QStringLiteral("Type a prompt first")); return; }
    AiContext ctx;
    ctx.instrumentName = m_instrument.isEmpty()?QStringLiteral("Concert Grand (built-in piano)"):m_instrument;
    ctx.scaleName = m_scaleName; ctx.tempoBpm = m_tempo ? m_tempo->value() : m_tempoBpm; ctx.tuningHz = m_tuning;
    ctx.scaleId = m_scaleName;
    ctx.durationSec = secs;
    m_client->generate(m_prompt->toPlainText(), ctx);
}

void AiPanel::onRegenerate()
{
    int v = std::min(200, m_temp->value() + 10);
    m_temp->setValue(v);
    m_status->setText(QStringLiteral("Regenerating (attempt %1, T=%.2f)…").arg(m_regenCount+1).arg(v/100.0));
    onGenerate();
}

void AiPanel::onDemo()
{
    m_client->setEndpoint(QStringLiteral("offline"));
    m_client->setTemperature(0);
    AiContext ctx; ctx.durationSec = m_duration ? m_duration->value() : 20; ctx.instrumentName=m_instrument; ctx.scaleName=m_scaleName; ctx.tuningHz=m_tuning; ctx.tempoBpm=m_tempo?m_tempo->value():m_tempoBpm;
    m_client->generate(m_prompt->toPlainText(), ctx);
}

void AiPanel::onPlay()
{
    QString edited = m_preview->toPlainText();
    eop::Song parsed; QString err;
    if (!parseAiJson(edited, &parsed, &err)) {
        QMessageBox::warning(this, QStringLiteral("Play failed"), err);
        return;
    }
    m_song = parsed;
    emit playRequested(m_song);
}

void AiPanel::onSave()
{
    QString edited = m_preview->toPlainText();
    eop::Song parsed; QString err;
    if (!parseAiJson(edited, &parsed, &err)) {
        QMessageBox::warning(this, QStringLiteral("Save failed"), err);
        return;
    }
    emit saveRequested(parsed);
}
