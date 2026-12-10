#include "piano.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

constexpr std::array<double, 128> makeNoteFreqTable() {
    std::array<double, 128> t{};
    // Octave 3 (C3..B3)
    t['c'] = 130.81; t['!'] = 138.59; t['d'] = 146.83; t['@'] = 155.56;
    t['e'] = 164.81; t['f'] = 174.61; t['#'] = 185.00; t['g'] = 196.00;
    t['$'] = 207.65; t['a'] = 220.00; t['%'] = 233.08; t['b'] = 246.94;

    // Octave 4 (C4..B4)
    t['C'] = 261.63; t['1'] = 277.18; t['D'] = 293.66; t['2'] = 311.13;
    t['E'] = 329.63; t['F'] = 349.23; t['3'] = 369.99; t['G'] = 392.00;
    t['4'] = 415.30; t['A'] = 440.00; t['5'] = 466.16; t['B'] = 493.88;

    // Octave 5 (C5..B5)
    t['H'] = 523.25; t['6'] = 554.37; t['J'] = 587.33; t['7'] = 622.25;
    t['K'] = 659.25; t['L'] = 698.46; t['8'] = 739.99; t['M'] = 783.99;
    t['9'] = 830.61; t['N'] = 880.00; t['0'] = 932.33; t['O'] = 987.77;
    return t;
}

constexpr auto kNoteFreqTable = makeNoteFreqTable();

inline float xorshiftNoise(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (static_cast<float>(state) * (1.0f / 2147483648.0f)) - 1.0f;
}
} // namespace

fourierpiano::fourierpiano() {
    for (int i = 0; i <= kTableSize; ++i) {
        sinTable_[i] = static_cast<float>(std::sin(kTwoPi * static_cast<double>(i) / kTableSize));
    }
}

double fourierpiano::noteToFreq(char noteChar) const {
    const auto idx = static_cast<unsigned char>(noteChar);
    return (idx < kNoteFreqTable.size()) ? kNoteFreqTable[idx] : 0.0;
}

bool fourierpiano::nextSequenceStep(const std::string& sequence, size_t& index, SequenceStep& step) const {
    while (index < sequence.size()) {
        const char ch = sequence[index++];
        if (ch == '-' || ch == ' ') {
            step.isRest = true;
            step.count = 0;
            return true;
        }
        if (ch == '[') {
            step.isRest = false;
            step.count = 0;
            while (index < sequence.size() && sequence[index] != ']') {
                const char n = sequence[index++];
                if (noteToFreq(n) > 0.0 && step.count < static_cast<int>(step.notes.size())) {
                    step.notes[static_cast<size_t>(step.count++)] = n;
                }
            }
            if (index < sequence.size() && sequence[index] == ']') {
                ++index;
            }
            if (step.count == 0) {
                step.isRest = true;
            }
            return true;
        }
        if (noteToFreq(ch) > 0.0) {
            step.isRest = false;
            step.notes[0] = ch;
            step.count = 1;
            return true;
        }
    }
    return false;
}

void fourierpiano::initVoice(SynthVoice& v, char noteChar, double freq, const PianoParams& params) const {
    constexpr double dt = 1.0 / static_cast<double>(kSampleRate);
    constexpr double nyquist = kSampleRate * 0.48;

    const bool detuned = std::fabs(params.detuneCents) > 1e-6;
    const double detuneRatio = detuned ? std::pow(2.0, params.detuneCents / 1200.0) : 1.0;
    const double invDetuneRatio = 1.0 / detuneRatio;
    const double pitchScale = std::clamp(261.63 / freq, 0.35, 2.0);
    const double baseDecay = std::max(0.2, params.decayRate) / pitchScale;

    v.active = true;
    v.releasing = false;
    v.detuned = detuned;
    v.noteChar = noteChar;
    v.sampleIndex = 0;

    v.env = 1.0;
    v.envDecayMul = std::exp(-baseDecay * 0.35 * dt);
    v.releaseMul = std::exp(-dt / 0.045);

    v.hammerEnv = 1.0f;
    v.hammerMul = static_cast<float>(std::exp(-dt / 0.0045));
    v.hammerAmt = static_cast<float>(params.hammerBrightness * 0.22);
    v.noiseState = 2463534242u ^ (static_cast<uint32_t>(noteChar) * 2654435761u);
    v.lpNoise = 0.0f;

    const double brightBoost = 0.45 + 0.55 * params.hammerBrightness;
    const double rollStep = std::pow(brightBoost, 0.3);
    const double decayStep = v.envDecayMul;
    double partialDecayMul = std::exp(-baseDecay * 0.5 * dt) * decayStep;
    double harmonicRoll = 1.0;

    int count = 0;
    for (int h = 0; h < 12; ++h) {
        const int n = h + 1;
        const double stretchedFreq = n * freq * std::sqrt(1.0 + params.stretchB * n * n);
        if (stretchedFreq >= nyquist) {
            break;
        }

        v.effectiveWeight[h] = static_cast<float>(params.harmonics[h] * harmonicRoll);
        v.partialDecay[h] = 1.0f;
        v.partialDecayMul[h] = static_cast<float>(partialDecayMul);
        v.phaseA[h] = 0.0f;
        v.phaseB[h] = 0.0f;
        v.phaseIncA[h] = static_cast<float>((stretchedFreq * invDetuneRatio) * dt);
        v.phaseIncB[h] = static_cast<float>((stretchedFreq * detuneRatio) * dt);

        count = n;
        harmonicRoll *= rollStep;
        partialDecayMul *= decayStep;
    }
    v.activeHarmonics = count;
}

void fourierpiano::triggerRelease(SynthVoice& v, bool sustain) const {
    if (!sustain) {
        v.releasing = true;
    }
}

float fourierpiano::nextVoiceSample(SynthVoice& v) const {
    if (!v.active) return 0.0f;

    // 2ms smooth attack ramp (88 samples at 44.1kHz)
    constexpr double kInvAttackSamples = 1.0 / 88.0;
    const double attack = (v.sampleIndex < 88) ? (v.sampleIndex * kInvAttackSamples) : 1.0;

    float sum = 0.0f;
    for (int h = 0; h < v.activeHarmonics; ++h) {
        const float amp = v.effectiveWeight[h] * v.partialDecay[h];
        if (amp < 0.0001f) continue;
        v.partialDecay[h] *= v.partialDecayMul[h];

        float pA = v.phaseA[h] + v.phaseIncA[h];
        if (pA >= 1.0f) pA -= 1.0f;
        v.phaseA[h] = pA;

        if (v.detuned) {
            float pB = v.phaseB[h] + v.phaseIncB[h];
            if (pB >= 1.0f) pB -= 1.0f;
            v.phaseB[h] = pB;
            sum += 0.5f * (fastSin(pA) + fastSin(pB)) * amp;
        } else {
            sum += fastSin(pA) * amp;
        }
    }

    // Short filtered felt hammer strike transient
    if (v.sampleIndex < 1100 && v.hammerAmt > 0.001f) {
        const float raw = xorshiftNoise(v.noiseState);
        v.lpNoise = 0.72f * v.lpNoise + 0.28f * raw;
        sum += v.lpNoise * v.hammerAmt * v.hammerEnv;
        v.hammerEnv *= v.hammerMul;
    }

    const float out = sum * static_cast<float>(attack * v.env * 0.28);

    v.env *= v.releasing ? v.releaseMul : v.envDecayMul;
    ++v.sampleIndex;

    if (v.env < 0.0004) {
        v.active = false;
    }
    return out;
}

void fourierpiano::exportWav(const std::string& sequence, double noteDurationSec,
                             const std::string& filename, const PianoParams& params) const {
    if (filename.empty()) {
        throw std::invalid_argument("Output WAV filename cannot be empty.");
    }
    if (noteDurationSec <= 0.0) {
        throw std::invalid_argument("Note duration must be greater than zero.");
    }

    const int noteSamples = std::max(1, static_cast<int>(noteDurationSec * kSampleRate));
    const int gapSamples = std::max(static_cast<int>(0.025 * kSampleRate), noteSamples / 5);
    const int stepSamples = noteSamples + gapSamples;
    const int tailSamples = kSampleRate / 2;

    std::array<SynthVoice, 16> voices{};
    std::vector<int16_t> pcm;
    pcm.reserve(sequence.size() * static_cast<size_t>(stepSamples) + static_cast<size_t>(tailSamples));

    auto renderSample = [&]() {
        float mix = 0.0f;
        bool anyActive = false;
        for (auto& v : voices) {
            if (v.active) {
                mix += nextVoiceSample(v);
                anyActive = true;
            }
        }
        const float shaped = mix / (1.0f + std::fabs(mix));
        pcm.push_back(static_cast<int16_t>(shaped * 32767.0f));
        return anyActive;
    };

    auto startNote = [&](char ch) {
        const double freq = noteToFreq(ch);
        if (freq <= 0.0) return;

        int chosen = -1;
        int oldest = -1;
        for (int i = 0; i < static_cast<int>(voices.size()); ++i) {
            if (voices[i].active && voices[i].noteChar == ch) {
                chosen = i;
                break;
            }
            if (!voices[i].active) {
                chosen = i;
                break;
            }
            if (voices[i].sampleIndex > oldest) {
                oldest = voices[i].sampleIndex;
                chosen = i;
            }
        }
        if (chosen >= 0) {
            initVoice(voices[static_cast<size_t>(chosen)], ch, freq, params);
        }
    };

    size_t idx = 0;
    SequenceStep step;
    bool hasValidStep = false;
    while (nextSequenceStep(sequence, idx, step)) {
        hasValidStep = true;
        if (!step.isRest) {
            for (int n = 0; n < step.count; ++n) {
                startNote(step.notes[static_cast<size_t>(n)]);
            }
        }
        for (int i = 0; i < stepSamples; ++i) {
            if (!step.isRest && i == noteSamples) {
                for (int n = 0; n < step.count; ++n) {
                    const char ch = step.notes[static_cast<size_t>(n)];
                    for (auto& v : voices) {
                        if (v.active && v.noteChar == ch) {
                            triggerRelease(v, params.sustain);
                        }
                    }
                }
            }
            renderSample();
        }
    }

    if (!hasValidStep) {
        throw std::invalid_argument("Sequence contains no valid notes or rests to export.");
    }

    for (auto& v : voices) {
        if (v.active) triggerRelease(v, false);
    }
    for (int i = 0; i < tailSamples; ++i) {
        if (!renderSample()) break;
    }

    std::ofstream out(filename, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("Could not open '" + filename + "' for writing.");
    }

    const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
    const uint32_t riffSize = 36 + dataBytes;
    const uint16_t audioFormat = 1;
    const uint16_t numChannels = 1;
    const uint32_t sampleRate = kSampleRate;
    const uint32_t byteRate = kSampleRate * sizeof(int16_t);
    const uint16_t blockAlign = sizeof(int16_t);
    const uint16_t bitsPerSample = 16;

    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riffSize), 4);
    out.write("WAVEfmt ", 8);
    const uint32_t fmtSize = 16;
    out.write(reinterpret_cast<const char*>(&fmtSize), 4);
    out.write(reinterpret_cast<const char*>(&audioFormat), 2);
    out.write(reinterpret_cast<const char*>(&numChannels), 2);
    out.write(reinterpret_cast<const char*>(&sampleRate), 4);
    out.write(reinterpret_cast<const char*>(&byteRate), 4);
    out.write(reinterpret_cast<const char*>(&blockAlign), 2);
    out.write(reinterpret_cast<const char*>(&bitsPerSample), 2);
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&dataBytes), 4);
    if (dataBytes > 0) {
        out.write(reinterpret_cast<const char*>(pcm.data()), dataBytes);
    }
    out.flush();
    if (!out.good()) {
        throw std::runtime_error("Failed while writing WAV audio to '" + filename + "'.");
    }
}