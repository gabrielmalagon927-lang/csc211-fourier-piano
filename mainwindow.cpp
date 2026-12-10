#include "mainwindow.h"
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QCheckBox>
#include <QDial>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMediaDevices>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace {
struct KeyBinding {
    int qtKey;
    char noteCode;
    char pcKey;
};

// Single mapping between PC keyboard keys and all 36 piano note codes
constexpr std::array<KeyBinding, PianoKeyboardWidget::kNumTotalKeys> kKeyBindings = {{
    // Lower octave (C3..B3): white Z..M, sharps 1..5
    {Qt::Key_Z, 'c', 'Z'}, {Qt::Key_1, '!', '1'}, {Qt::Key_X, 'd', 'X'},
    {Qt::Key_2, '@', '2'}, {Qt::Key_C, 'e', 'C'}, {Qt::Key_V, 'f', 'V'},
    {Qt::Key_3, '#', '3'}, {Qt::Key_B, 'g', 'B'}, {Qt::Key_4, '$', '4'},
    {Qt::Key_N, 'a', 'N'}, {Qt::Key_5, '%', '5'}, {Qt::Key_M, 'b', 'M'},

    // Middle octave (C4..B4): white A..J, sharps W/E/T/Y/U
    {Qt::Key_A, 'C', 'A'}, {Qt::Key_W, '1', 'W'}, {Qt::Key_S, 'D', 'S'},
    {Qt::Key_E, '2', 'E'}, {Qt::Key_D, 'E', 'D'}, {Qt::Key_F, 'F', 'F'},
    {Qt::Key_T, '3', 'T'}, {Qt::Key_G, 'G', 'G'}, {Qt::Key_Y, '4', 'Y'},
    {Qt::Key_H, 'A', 'H'}, {Qt::Key_U, '5', 'U'}, {Qt::Key_J, 'B', 'J'},

    // Upper octave (C5..B5): white K,L,;,',,,.,/, sharps 6..0
    {Qt::Key_K, 'H', 'K'}, {Qt::Key_6, '6', '6'}, {Qt::Key_L, 'J', 'L'},
    {Qt::Key_7, '7', '7'}, {Qt::Key_Semicolon, 'K', ';'}, {Qt::Key_Apostrophe, 'L', '\''},
    {Qt::Key_8, '8', '8'}, {Qt::Key_Comma, 'M', ','}, {Qt::Key_9, '9', '9'},
    {Qt::Key_Period, 'N', '.'}, {Qt::Key_0, '0', '0'}, {Qt::Key_Slash, 'O', '/'}
}};

constexpr char pcKeyForNote(char noteCode) {
    for (const auto& binding : kKeyBindings) {
        if (binding.noteCode == noteCode) {
            return binding.pcKey;
        }
    }
    return '\0';
}

// 3-octave layout: C3..B5 (21 white keys, 36 total keys)
constexpr std::array<PianoKeyboardWidget::KeyDef, PianoKeyboardWidget::kNumTotalKeys> kPianoKeys = {{
    // Octave 3: C3..B3 (whiteIndex 0..6)
    {'c', false, 0}, {'!', true, 0}, {'d', false, 1}, {'@', true, 1}, {'e', false, 2},
    {'f', false, 3}, {'#', true, 3}, {'g', false, 4}, {'$', true, 4}, {'a', false, 5}, {'%', true, 5}, {'b', false, 6},

    // Octave 4: C4..B4 (whiteIndex 7..13)
    {'C', false, 7}, {'1', true, 7}, {'D', false, 8}, {'2', true, 8}, {'E', false, 9},
    {'F', false, 10}, {'3', true, 10}, {'G', false, 11}, {'4', true, 11}, {'A', false, 12}, {'5', true, 12}, {'B', false, 13},

    // Octave 5: C5..B5 (whiteIndex 14..20)
    {'H', false, 14}, {'6', true, 14}, {'J', false, 15}, {'7', true, 15}, {'K', false, 16},
    {'L', false, 17}, {'8', true, 17}, {'M', false, 18}, {'9', true, 18}, {'N', false, 19}, {'0', true, 19}, {'O', false, 20}
}};
} // namespace

// ---------------- WaveformWidget ----------------
WaveformWidget::WaveformWidget(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(130);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void WaveformWidget::setSamples(const std::array<float, AudioStreamDevice::kScopeSize>& samples) {
    if (samples_ == samples) return;
    samples_ = samples;
    update();
}

void WaveformWidget::paintEvent(QPaintEvent*) {
    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) return;

    QPainter p(this);
    static const QColor kBgColor(20, 23, 30);
    static const QPen kBorderPen(QColor(52, 58, 70), 1);
    static const QColor kLabelColor(190, 198, 210);
    static const QPen kWavePen(QColor(72, 209, 255), 1.8);
    static const QString kTitle = QStringLiteral("Waveform");

    p.fillRect(rect(), kBgColor);
    p.setPen(kBorderPen);
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    p.setPen(kLabelColor);
    p.drawText(10, 20, kTitle);

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(kWavePen);

    const float midY = h * 0.55f;
    const float ampScale = h * 0.38f;
    if (polyline_.size() != static_cast<size_t>(w)) {
        polyline_.resize(static_cast<size_t>(w));
    }
    for (int x = 0; x < w; ++x) {
        const int idx = (x * AudioStreamDevice::kScopeSize) / w;
        polyline_[static_cast<size_t>(x)] = QPointF(x, midY - samples_[static_cast<size_t>(idx)] * ampScale);
    }
    p.drawPolyline(polyline_.data(), w);
}

// ---------------- PianoKeyboardWidget ----------------
PianoKeyboardWidget::PianoKeyboardWidget(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(195);
    setMouseTracking(false);
}

void PianoKeyboardWidget::setKeyHighlighted(char code, bool highlighted) {
    const auto idx = static_cast<unsigned char>(code);
    if (idx >= highlighted_.size() || highlighted_[idx] == highlighted) return;

    for (const auto& k : kPianoKeys) {
        if (k.code == code) {
            highlighted_[idx] = highlighted;
            update();
            return;
        }
    }
}

void PianoKeyboardWidget::clearHighlights() {
    highlighted_.fill(false);
    update();
}

char PianoKeyboardWidget::hitTestKey(const QPoint& pos) const {
    if (width() <= 0 || height() <= 0) return 0;
    const float whiteW = static_cast<float>(width()) / kNumWhiteKeys;
    const float blackW = whiteW * 0.58f;
    const float blackH = height() * 0.62f;

    if (pos.y() <= blackH) {
        for (const auto& k : kPianoKeys) {
            if (!k.isSharp) continue;
            const float x = (k.whiteIndex + 1) * whiteW - (blackW * 0.5f);
            if (pos.x() >= x && pos.x() <= x + blackW) {
                return k.code;
            }
        }
    }

    const int wIdx = std::clamp(static_cast<int>(pos.x() / whiteW), 0, kNumWhiteKeys - 1);
    for (const auto& k : kPianoKeys) {
        if (!k.isSharp && k.whiteIndex == wIdx) {
            return k.code;
        }
    }
    return 0;
}

void PianoKeyboardWidget::paintEvent(QPaintEvent*) {
    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) return;

    QPainter p(this);
    const float whiteW = static_cast<float>(w) / kNumWhiteKeys;
    const float blackW = whiteW * 0.58f;
    const float blackH = h * 0.62f;

    static const QColor kWhiteActive(120, 195, 255);
    static const QColor kWhiteIdle(248, 249, 252);
    static const QPen kWhitePen(QColor(40, 44, 52), 1);
    static const QPen kWhiteTextPen(QColor(72, 80, 96));
    static const QPen kWhiteActiveTextPen(QColor(18, 24, 34));

    static const QColor kBlackActive(72, 165, 255);
    static const QColor kBlackIdle(24, 27, 34);
    static const QPen kBlackPen(QColor(10, 12, 16), 1.2);
    static const QPen kBlackTextPen(QColor(232, 238, 248));
    static const QPen kBlackActiveTextPen(QColor(16, 22, 32));

    QFont whiteFont = p.font();
    whiteFont.setBold(true);
    whiteFont.setPixelSize(qBound(9, static_cast<int>(whiteW * 0.30f), 14));

    QFont punctFont = whiteFont;
    punctFont.setPixelSize(qBound(12, static_cast<int>(whiteW * 0.42f), 20));

    for (const auto& k : kPianoKeys) {
        if (k.isSharp) continue;
        const QRectF r(k.whiteIndex * whiteW, 0, whiteW, h - 1);
        const bool active = highlighted_[static_cast<unsigned char>(k.code)];
        p.fillRect(r, active ? kWhiteActive : kWhiteIdle);
        p.setPen(kWhitePen);
        p.drawRect(r);

        if (const char pcKey = pcKeyForNote(k.code)) {
            const QChar ch(pcKey);
            p.setFont(ch.isLetterOrNumber() ? whiteFont : punctFont);
            p.setPen(active ? kWhiteActiveTextPen : kWhiteTextPen);
            const QRectF labelRect(r.x(), blackH, whiteW, (h - blackH) - 6.0f);
            p.drawText(labelRect, Qt::AlignHCenter | Qt::AlignBottom, QString(ch));
        }
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    QFont blackFont = whiteFont;
    blackFont.setPixelSize(qBound(8, static_cast<int>(blackW * 0.48f), 12));
    p.setFont(blackFont);

    for (const auto& k : kPianoKeys) {
        if (!k.isSharp) continue;
        const float x = (k.whiteIndex + 1) * whiteW - (blackW * 0.5f);
        const QRectF r(x, 0, blackW, blackH);
        const bool active = highlighted_[static_cast<unsigned char>(k.code)];
        p.setPen(kBlackPen);
        p.setBrush(active ? kBlackActive : kBlackIdle);
        p.drawRoundedRect(r, 3.0, 3.0);

        if (const char pcKey = pcKeyForNote(k.code)) {
            p.setPen(active ? kBlackActiveTextPen : kBlackTextPen);
            const QRectF labelRect(x, 0, blackW, blackH - 6.0f);
            p.drawText(labelRect, Qt::AlignHCenter | Qt::AlignBottom, QString(QChar(pcKey)));
        }
    }
}

void PianoKeyboardWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    const char code = hitTestKey(event->pos());
    if (code != 0) {
        mouseHeldCode_ = code;
        emit keyPressed(code);
    }
}

void PianoKeyboardWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!(event->buttons() & Qt::LeftButton)) return;
    const char code = hitTestKey(event->pos());
    if (code != mouseHeldCode_) {
        if (mouseHeldCode_ != 0) emit keyReleased(mouseHeldCode_);
        mouseHeldCode_ = code;
        if (mouseHeldCode_ != 0) emit keyPressed(mouseHeldCode_);
    }
}

void PianoKeyboardWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && mouseHeldCode_ != 0) {
        const char prev = mouseHeldCode_;
        mouseHeldCode_ = 0;
        emit keyReleased(prev);
    }
}

// ---------------- MainWindow ----------------
MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle("Fourier Piano");
    resize(1240, 700);

    setStyleSheet(
        "QMainWindow, QWidget#central { background-color: #181a20; color: #e2e6ee; }"
        "QGroupBox { border: 1px solid #3a404e; border-radius: 5px; margin-top: 8px; padding-top: 8px; font-weight: bold; color: #cfd6e4; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }"
        "QLineEdit { background-color: #222630; border: 1px solid #3f4656; border-radius: 4px; padding: 5px 8px; color: #f0f4fc; }"
        "QPushButton { background-color: #282d38; border: 1px solid #454d5e; border-radius: 4px; padding: 5px 12px; color: #e6ebf5; }"
        "QPushButton:hover { background-color: #323947; }"
        "QPushButton:checked { background-color: #2f6fed; border-color: #5c92ff; color: white; }"
        "QSlider::groove:vertical { background: #4c5260; width: 4px; border-radius: 2px; }"
        "QSlider::sub-page:vertical { background: #4c5260; }"
        "QSlider::add-page:vertical { background: #e63946; border-radius: 2px; }"
        "QSlider::handle:vertical { background: #3b404c; border: 2px solid #e63946; height: 12px; width: 12px; margin: 0 -5px; border-radius: 7px; }"
        );

    QAudioFormat format;
    format.setSampleRate(fourierpiano::kSampleRate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);

    audioDevice_ = new AudioStreamDevice(&piano_, this);
    audioDevice_->setParams(params_);
    const QAudioDevice outputDevice = QMediaDevices::defaultAudioOutput();
    if (!outputDevice.isNull()) {
        audioSink_ = new QAudioSink(outputDevice, format, this);
        audioSink_->setBufferSize(2048);
        audioSink_->start(audioDevice_);
    }

    auto* central = new QWidget(this);
    central->setObjectName("central");
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    stackedWidget_ = new QStackedWidget(central);
    rootLayout->addWidget(stackedWidget_);

    // ---------------- Page 0: Main Menu ----------------
    menuPage_ = new QWidget(stackedWidget_);
    auto* menuOuter = new QVBoxLayout(menuPage_);
    menuOuter->addStretch(1);

    auto* menuCard = new QGroupBox(menuPage_);
    menuCard->setMinimumWidth(560);
    menuCard->setMaximumWidth(640);
    auto* cardLayout = new QVBoxLayout(menuCard);
    cardLayout->setSpacing(12);
    cardLayout->setContentsMargins(28, 28, 28, 28);

    auto* titleLbl = new QLabel("Fourier Piano", menuCard);
    titleLbl->setAlignment(Qt::AlignCenter);
    titleLbl->setStyleSheet("font-size: 32px; font-weight: bold; color: #f0f4fc;");

    auto* subtitleLbl = new QLabel("BMCC CSC 211 Honors Project\nAdditive Fourier Synthesizer & Waveform Scope", menuCard);
    subtitleLbl->setAlignment(Qt::AlignCenter);
    subtitleLbl->setStyleSheet("font-size: 13px; color: #9aa5b8;");

    auto* enterBtn = new QPushButton("Enter Piano", menuCard);
    enterBtn->setMinimumHeight(42);
    enterBtn->setDefault(true);
    enterBtn->setStyleSheet("font-size: 15px; font-weight: bold; background-color: #2f6fed; border-color: #5c92ff; color: white;");

    auto* controlsBtn = new QPushButton("Controls & Notation", menuCard);
    controlsBtn->setCheckable(true);
    controlsBtn->setMinimumHeight(36);

    auto* controlsBox = new QLabel(
        "Keyboard:  Z..M + 1..5 (C3-B3)  |  A..J + W,E,T,Y,U (C4-B4)\n"
        "           K,L,;,',,,.,/ + 6..0 (C5-B5)  |  Space (Sustain)\n"
        "Mouse:     Click or drag across keys on the 3-octave keyboard\n"
        "Sequencer: Lowercase c..b (Oct 3), Uppercase C..B / 1..5 (Oct 4),\n"
        "           H..O / 6..0 (Oct 5), '-' or space = rest, [abc] = chord",
        menuCard);
    controlsBox->setWordWrap(true);
    controlsBox->setStyleSheet("background-color: #222630; border: 1px solid #3a404e; border-radius: 4px; padding: 10px; color: #cfd6e4;");
    controlsBox->setVisible(false);

    auto* exitBtn = new QPushButton("Quit", menuCard);
    exitBtn->setMinimumHeight(36);

    cardLayout->addWidget(titleLbl);
    cardLayout->addWidget(subtitleLbl);
    cardLayout->addSpacing(8);
    cardLayout->addWidget(enterBtn);
    cardLayout->addWidget(controlsBtn);
    cardLayout->addWidget(controlsBox);
    cardLayout->addWidget(exitBtn);

    menuOuter->addWidget(menuCard, 0, Qt::AlignHCenter);
    menuOuter->addStretch(1);
    stackedWidget_->addWidget(menuPage_);

    // ---------------- Page 1: Piano Studio ----------------
    pianoPage_ = new QWidget(stackedWidget_);
    auto* mainLayout = new QVBoxLayout(pianoPage_);
    mainLayout->setSpacing(8);

    // 1. Text Sequencer Bar pre-loaded with Fallen Down (chords + rests)
    auto* seqRow = new QHBoxLayout();
    auto* menuBtn = new QPushButton("Menu", pianoPage_);
    melodyInput_ = new QLineEdit(pianoPage_);
    melodyInput_->setPlaceholderText("Notes, '-' or space = rest, [d38] = chord...");
    melodyInput_->setText("[d38]68686-[d3B]A6ABK-[b27]K87B--[gBM]8M3M-[g5M]8M3N-[d38]68686-[a1N]6N1N--");

    auto* playBtn = new QPushButton("Play", pianoPage_);
    auto* stopBtn = new QPushButton("Stop", pianoPage_);
    loopCheck_ = new QCheckBox("Loop", pianoPage_);

    auto* speedLabel = new QLabel("Speed:", pianoPage_);
    tempoSlider_ = new QSlider(Qt::Horizontal, pianoPage_);
    tempoSlider_->setRange(90, 550);
    tempoSlider_->setValue(noteMs_);
    tempoSlider_->setInvertedAppearance(true);
    tempoSlider_->setMaximumWidth(120);

    auto* saveWavBtn = new QPushButton("Save WAV", pianoPage_);

    seqRow->addWidget(menuBtn);
    seqRow->addWidget(melodyInput_, 1);
    seqRow->addWidget(playBtn);
    seqRow->addWidget(stopBtn);
    seqRow->addWidget(loopCheck_);
    seqRow->addWidget(speedLabel);
    seqRow->addWidget(tempoSlider_);
    seqRow->addWidget(saveWavBtn);
    mainLayout->addLayout(seqRow);

    // 2. Waveform Scope + Piano String / Hammer Knobs
    auto* topPanels = new QHBoxLayout();
    waveformWidget_ = new WaveformWidget(pianoPage_);

    auto* stringBox = new QGroupBox("Piano String  Hammer", pianoPage_);
    auto* stringLayout = new QHBoxLayout(stringBox);

    auto makeDialCol = [stringBox](const QString& label, int minV, int maxV, int initV, QDial*& outDial) {
        auto* col = new QVBoxLayout();
        outDial = new QDial(stringBox);
        outDial->setRange(minV, maxV);
        outDial->setValue(initV);
        outDial->setNotchesVisible(true);
        outDial->setFixedSize(64, 64);
        auto* lbl = new QLabel(label, stringBox);
        lbl->setAlignment(Qt::AlignCenter);
        col->addWidget(outDial, 0, Qt::AlignHCenter);
        col->addWidget(lbl);
        return col;
    };

    stringLayout->addLayout(makeDialCol("Decay", 5, 80, 22, decayDial_));
    stringLayout->addLayout(makeDialCol("Stretch B", 0, 100, 35, stretchDial_));
    stringLayout->addLayout(makeDialCol("Detune", 0, 25, 4, detuneDial_));
    stringLayout->addLayout(makeDialCol("Hammer", 0, 100, 70, hammerDial_));

    sustainBtn_ = new QPushButton("Sustain\n(Space)", stringBox);
    sustainBtn_->setCheckable(true);
    sustainBtn_->setMinimumSize(78, 64);
    sustainBtn_->setFocusPolicy(Qt::NoFocus);
    stringLayout->addWidget(sustainBtn_);

    topPanels->addWidget(waveformWidget_, 1);
    topPanels->addWidget(stringBox, 1);
    mainLayout->addLayout(topPanels);

    // 3. Harmonics (1..12) Sliders
    auto* harmonicsBox = new QGroupBox("Harmonics (1..12)", pianoPage_);
    auto* harmonicsLayout = new QHBoxLayout(harmonicsBox);
    for (int i = 0; i < 12; ++i) {
        auto* col = new QVBoxLayout();
        auto* slider = new QSlider(Qt::Vertical, harmonicsBox);
        slider->setRange(0, 100);
        slider->setValue(static_cast<int>(params_.harmonics[i] * 100));
        slider->setMinimumHeight(125);
        slider->setFocusPolicy(Qt::NoFocus);
        harmonicSliders_[i] = slider;

        auto* lbl = new QLabel(QString("H%1").arg(i + 1), harmonicsBox);
        lbl->setAlignment(Qt::AlignCenter);
        col->addWidget(slider, 1, Qt::AlignHCenter);
        col->addWidget(lbl);
        harmonicsLayout->addLayout(col);

        connect(slider, &QSlider::valueChanged, this, [this, i](int val) {
            params_.harmonics[i] = val / 100.0;
            syncParamsToAudio();
        });
    }
    mainLayout->addWidget(harmonicsBox);

    // 4. Interactive 3-Octave Piano Keyboard
    keyboardWidget_ = new PianoKeyboardWidget(pianoPage_);
    mainLayout->addWidget(keyboardWidget_);

    stackedWidget_->addWidget(pianoPage_);
    stackedWidget_->setCurrentWidget(menuPage_);

    setCentralWidget(central);
    setFocusPolicy(Qt::StrongFocus);

    connect(enterBtn, &QPushButton::clicked, this, [this]() {
        stackedWidget_->setCurrentWidget(pianoPage_);
        setFocus();
    });
    connect(controlsBtn, &QPushButton::toggled, controlsBox, &QWidget::setVisible);
    connect(exitBtn, &QPushButton::clicked, this, &QWidget::close);
    connect(menuBtn, &QPushButton::clicked, this, [this]() {
        stopTextSequence();
        keyboardWidget_->clearHighlights();
        audioDevice_->releaseAllNotes();
        stackedWidget_->setCurrentWidget(menuPage_);
    });

    connect(decayDial_, &QDial::valueChanged, this, [this](int v) {
        params_.decayRate = v / 10.0;
        syncParamsToAudio();
    });
    connect(stretchDial_, &QDial::valueChanged, this, [this](int v) {
        params_.stretchB = v * 0.00001;
        syncParamsToAudio();
    });
    connect(detuneDial_, &QDial::valueChanged, this, [this](int v) {
        params_.detuneCents = static_cast<double>(v);
        syncParamsToAudio();
    });
    connect(hammerDial_, &QDial::valueChanged, this, [this](int v) {
        params_.hammerBrightness = v / 100.0;
        syncParamsToAudio();
    });
    connect(sustainBtn_, &QPushButton::toggled, this, [this](bool checked) {
        params_.sustain = checked;
        syncParamsToAudio();
    });

    connect(keyboardWidget_, &PianoKeyboardWidget::keyPressed, this, [this](char code) {
        stopTextSequence();
        triggerNotePress(code);
    });
    connect(keyboardWidget_, &PianoKeyboardWidget::keyReleased, this, [this](char code) {
        triggerNoteRelease(code);
    });

    seqTimer_ = new QTimer(this);
    seqTimer_->setSingleShot(true);
    connect(seqTimer_, &QTimer::timeout, this, &MainWindow::onSequenceTick);

    connect(playBtn, &QPushButton::clicked, this, [this]() {
        startTextSequence(melodyInput_->text());
    });
    connect(melodyInput_, &QLineEdit::returnPressed, this, [this]() {
        startTextSequence(melodyInput_->text());
    });
    connect(stopBtn, &QPushButton::clicked, this, &MainWindow::stopTextSequence);
    connect(tempoSlider_, &QSlider::valueChanged, this, [this](int val) {
        noteMs_ = val;
        gapMs_ = std::max(25, val / 5);
    });
    connect(saveWavBtn, &QPushButton::clicked, this, [this]() {
        try {
            piano_.exportWav(melodyInput_->text().toStdString(), noteMs_ / 1000.0, "melody.wav", params_);
            QMessageBox::information(this, "Exported", "Saved melody.wav to your build folder.");
        } catch (const std::invalid_argument& e) {
            QMessageBox::warning(this, "Invalid Sequence", e.what());
        } catch (const std::exception& e) {
            QMessageBox::critical(this, "Export Failed", e.what());
        }
    });

    scopeTimer_ = new QTimer(this);
    connect(scopeTimer_, &QTimer::timeout, this, &MainWindow::updateScopes);
    scopeTimer_->start(33);
}

MainWindow::~MainWindow() {
    if (scopeTimer_) scopeTimer_->stop();
    if (seqTimer_) seqTimer_->stop();
    if (audioSink_) {
        audioSink_->stop();
        delete audioSink_;
        audioSink_ = nullptr;
    }
    if (audioDevice_) {
        audioDevice_->close();
        delete audioDevice_;
        audioDevice_ = nullptr;
    }
}

void MainWindow::syncParamsToAudio() {
    if (audioDevice_) {
        audioDevice_->setParams(params_);
    }
}

void MainWindow::triggerNotePress(char code) {
    keyboardWidget_->setKeyHighlighted(code, true);
    audioDevice_->pressNote(code);
}

void MainWindow::triggerNoteRelease(char code) {
    keyboardWidget_->setKeyHighlighted(code, false);
    audioDevice_->releaseNote(code);
}

void MainWindow::updateScopes() {
    if (!audioDevice_ || isMinimized() || !isVisible()) return;
    const bool hasSignal = audioDevice_->hasActiveSignal();
    if (!hasSignal && !lastScopeHadSignal_) {
        return;
    }
    lastScopeHadSignal_ = hasSignal;

    audioDevice_->copyScopeData(scopeWave_);
    waveformWidget_->setSamples(scopeWave_);
}

void MainWindow::startTextSequence(const QString& text) {
    stopTextSequence();
    sequence_ = text.toStdString();
    seqIndex_ = 0;
    seqNotePhase_ = true;
    seqPlayedNote_ = false;
    if (sequence_.empty()) return;
    setFocus();
    onSequenceTick();
}

void MainWindow::onSequenceTick() {
    if (seqNotePhase_) {
        SequenceStep step;
        if (!piano_.nextSequenceStep(sequence_, seqIndex_, step)) {
            if (loopCheck_->isChecked() && seqPlayedNote_) {
                seqIndex_ = 0;
                seqPlayedNote_ = false;
                seqTimer_->start(gapMs_);
            }
            return;
        }
        if (step.isRest) {
            activeAutoStep_.count = 0;
            seqTimer_->start(noteMs_ + gapMs_);
            return;
        }

        seqPlayedNote_ = true;
        activeAutoStep_ = step;
        for (int i = 0; i < activeAutoStep_.count; ++i) {
            triggerNotePress(activeAutoStep_.notes[static_cast<size_t>(i)]);
        }
        seqNotePhase_ = false;
        seqTimer_->start(noteMs_);
    } else {
        for (int i = 0; i < activeAutoStep_.count; ++i) {
            triggerNoteRelease(activeAutoStep_.notes[static_cast<size_t>(i)]);
        }
        activeAutoStep_.count = 0;
        seqNotePhase_ = true;
        seqTimer_->start(gapMs_);
    }
}

void MainWindow::stopTextSequence() {
    if (seqTimer_->isActive()) seqTimer_->stop();
    for (int i = 0; i < activeAutoStep_.count; ++i) {
        triggerNoteRelease(activeAutoStep_.notes[static_cast<size_t>(i)]);
    }
    activeAutoStep_.count = 0;
    seqNotePhase_ = true;
}

char MainWindow::mapQtKeyToNote(int qtKey) const {
    for (const auto& binding : kKeyBindings) {
        if (binding.qtKey == qtKey) {
            return binding.noteCode;
        }
    }
    return 0;
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->isAutoRepeat()) return;
    if (stackedWidget_ && stackedWidget_->currentWidget() != pianoPage_) {
        QMainWindow::keyPressEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Space) {
        sustainBtn_->toggle();
        return;
    }

    const char code = mapQtKeyToNote(event->key());
    if (code != 0) {
        stopTextSequence();
        triggerNotePress(code);
        return;
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::keyReleaseEvent(QKeyEvent* event) {
    if (event->isAutoRepeat()) return;
    if (stackedWidget_ && stackedWidget_->currentWidget() != pianoPage_) {
        QMainWindow::keyReleaseEvent(event);
        return;
    }

    const char code = mapQtKeyToNote(event->key());
    if (code != 0) {
        triggerNoteRelease(code);
        return;
    }
    QMainWindow::keyReleaseEvent(event);
}