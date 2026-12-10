#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "piano.h"
#include <QIODevice>
#include <QMainWindow>
#include <QMutex>
#include <QMutexLocker>
#include <QPointF>
#include <QString>
#include <QWidget>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

class QAudioSink;
class QCheckBox;
class QDial;
class QKeyEvent;
class QLineEdit;
class QPushButton;
class QSlider;
class QStackedWidget;
class QTimer;

class AudioStreamDevice : public QIODevice {
    Q_OBJECT
public:
    static constexpr int kMaxVoices = 16;
    static constexpr int kScopeSize = 1024;

    explicit AudioStreamDevice(const fourierpiano* piano, QObject* parent = nullptr)
        : QIODevice(parent), piano_(piano) {
        open(QIODevice::ReadOnly);
    }

    void setParams(const PianoParams& p) {
        QMutexLocker locker(&mutex_);
        const bool wasSustain = params_.sustain;
        params_ = p;
        if (wasSustain && !p.sustain) {
            for (auto& v : voices_) {
                const auto idx = static_cast<unsigned char>(v.noteChar);
                if (v.active && (idx >= heldNotes_.size() || !heldNotes_[idx])) {
                    v.releasing = true;
                }
            }
        }
    }

    void pressNote(char noteChar) {
        if (!piano_) return;
        const double freq = piano_->noteToFreq(noteChar);
        if (freq <= 0.0) return;

        const auto idx = static_cast<unsigned char>(noteChar);
        QMutexLocker locker(&mutex_);
        if (idx < heldNotes_.size()) heldNotes_[idx] = true;

        int chosen = -1;
        int oldestSample = -1;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (voices_[i].active && voices_[i].noteChar == noteChar) {
                chosen = i;
                break;
            }
            if (!voices_[i].active) {
                chosen = i;
                break;
            }
            if (voices_[i].sampleIndex > oldestSample) {
                oldestSample = voices_[i].sampleIndex;
                chosen = i;
            }
        }
        if (chosen >= 0) {
            piano_->initVoice(voices_[chosen], noteChar, freq, params_);
        }
    }

    void releaseNote(char noteChar) {
        if (!piano_) return;
        const auto idx = static_cast<unsigned char>(noteChar);
        QMutexLocker locker(&mutex_);
        if (idx < heldNotes_.size()) heldNotes_[idx] = false;

        if (!params_.sustain) {
            for (auto& v : voices_) {
                if (v.active && v.noteChar == noteChar) {
                    piano_->triggerRelease(v, false);
                }
            }
        }
    }

    void releaseAllNotes() {
        QMutexLocker locker(&mutex_);
        heldNotes_.fill(false);
        for (auto& v : voices_) {
            if (v.active) {
                v.releasing = true;
            }
        }
    }

    bool hasActiveSignal() const {
        return activeSignal_.load(std::memory_order_acquire);
    }

    void copyScopeData(std::array<float, kScopeSize>& waveOut) const {
        QMutexLocker locker(&mutex_);
        const uint32_t start = writePos_ & (kScopeSize - 1);
        const uint32_t tail = kScopeSize - start;
        std::copy_n(scopeRing_.data() + start, tail, waveOut.data());
        if (start > 0) {
            std::copy_n(scopeRing_.data(), start, waveOut.data() + tail);
        }
    }

protected:
    qint64 readData(char* data, qint64 maxLen) override {
        const int numSamples = static_cast<int>(maxLen / static_cast<qint64>(sizeof(int16_t)));
        if (numSamples <= 0) return 0;

        auto* out = reinterpret_cast<int16_t*>(data);
        bool anySampleNonZero = false;

        {
            QMutexLocker locker(&mutex_);

            bool anyVoiceActive = false;
            for (const auto& v : voices_) {
                if (v.active) { anyVoiceActive = true; break; }
            }
            if (!anyVoiceActive) {
                std::memset(out, 0, static_cast<size_t>(numSamples) * sizeof(int16_t));
                if (!scopeCleared_) {
                    scopeRing_.fill(0.0f);
                    writePos_ = 0;
                    scopeCleared_ = true;
                    activeSignal_.store(false, std::memory_order_release);
                }
                return static_cast<qint64>(numSamples) * static_cast<qint64>(sizeof(int16_t));
            }

            for (int i = 0; i < numSamples; ++i) {
                float mix = 0.0f;
                for (auto& v : voices_) {
                    if (v.active) {
                        mix += piano_->nextVoiceSample(v);
                    }
                }
                const float shaped = mix / (1.0f + std::fabs(mix));
                out[i] = static_cast<int16_t>(shaped * 32767.0f);
                if (std::fabs(shaped) > 0.0005f) {
                    anySampleNonZero = true;
                }
                scopeRing_[writePos_ & (kScopeSize - 1)] = shaped;
                ++writePos_;
            }
            scopeCleared_ = false;
        }

        activeSignal_.store(anySampleNonZero, std::memory_order_release);
        return static_cast<qint64>(numSamples) * static_cast<qint64>(sizeof(int16_t));
    }

    qint64 writeData(const char*, qint64) override { return 0; }
    qint64 bytesAvailable() const override { return 2048 + QIODevice::bytesAvailable(); }

private:
    const fourierpiano* piano_ = nullptr;
    mutable QMutex mutex_;
    PianoParams params_{};
    std::array<SynthVoice, kMaxVoices> voices_{};
    std::array<bool, 128> heldNotes_{};
    std::array<float, kScopeSize> scopeRing_{};
    uint32_t writePos_ = 0;
    bool scopeCleared_ = true;
    std::atomic<bool> activeSignal_{false};
};

class WaveformWidget : public QWidget {
    Q_OBJECT
public:
    explicit WaveformWidget(QWidget* parent = nullptr);
    void setSamples(const std::array<float, AudioStreamDevice::kScopeSize>& samples);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::array<float, AudioStreamDevice::kScopeSize> samples_{};
    std::vector<QPointF> polyline_;
};

// 3-octave keyboard: C3..B5 (21 white keys, 36 total keys)
class PianoKeyboardWidget : public QWidget {
    Q_OBJECT
public:
    static constexpr int kNumWhiteKeys = 21;
    static constexpr int kNumTotalKeys = 36;

    struct KeyDef {
        char code;
        bool isSharp;
        int whiteIndex;
    };

    explicit PianoKeyboardWidget(QWidget* parent = nullptr);
    void setKeyHighlighted(char code, bool highlighted);
    void clearHighlights();

signals:
    void keyPressed(char code);
    void keyReleased(char code);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    char hitTestKey(const QPoint& pos) const;

    std::array<bool, 128> highlighted_{};
    char mouseHeldCode_ = 0;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    char mapQtKeyToNote(int qtKey) const;
    void triggerNotePress(char code);
    void triggerNoteRelease(char code);
    void syncParamsToAudio();

    void startTextSequence(const QString& text);
    void onSequenceTick();
    void stopTextSequence();
    void updateScopes();

    fourierpiano piano_;
    PianoParams params_{};
    AudioStreamDevice* audioDevice_ = nullptr;
    QAudioSink* audioSink_ = nullptr;

    QStackedWidget* stackedWidget_ = nullptr;
    QWidget* menuPage_ = nullptr;
    QWidget* pianoPage_ = nullptr;
    WaveformWidget* waveformWidget_ = nullptr;
    QDial* decayDial_ = nullptr;
    QDial* stretchDial_ = nullptr;
    QDial* detuneDial_ = nullptr;
    QDial* hammerDial_ = nullptr;
    QPushButton* sustainBtn_ = nullptr;
    std::array<QSlider*, 12> harmonicSliders_{};
    PianoKeyboardWidget* keyboardWidget_ = nullptr;

    QLineEdit* melodyInput_ = nullptr;
    QCheckBox* loopCheck_ = nullptr;
    QSlider* tempoSlider_ = nullptr;
    QTimer* seqTimer_ = nullptr;
    QTimer* scopeTimer_ = nullptr;

    std::array<float, AudioStreamDevice::kScopeSize> scopeWave_{};

    std::string sequence_;
    size_t seqIndex_ = 0;
    SequenceStep activeAutoStep_{};
    bool seqNotePhase_ = true;
    bool seqPlayedNote_ = false;
    bool lastScopeHadSignal_ = false;
    int noteMs_ = 260;
    int gapMs_ = 45;
};

#endif