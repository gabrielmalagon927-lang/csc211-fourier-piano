#ifndef PIANO_H
#define PIANO_H

#include <array>
#include <cstdint>
#include <string>

struct PianoParams {
    std::array<double, 12> harmonics = {
        1.00, 0.72, 0.50, 0.35, 0.22, 0.14,
        0.09, 0.06, 0.04, 0.025, 0.015, 0.008
    };
    double decayRate = 2.2;
    double stretchB = 0.00035;
    double detuneCents = 4.0;
    double hammerBrightness = 0.70;
    bool sustain = false;
};

struct SynthVoice {
    bool active = false;
    bool releasing = false;
    bool detuned = false;
    char noteChar = 0;
    int sampleIndex = 0;
    int activeHarmonics = 12;

    double env = 1.0;
    double envDecayMul = 1.0;
    double releaseMul = 0.999;

    float hammerEnv = 1.0f;
    float hammerMul = 0.99f;
    float hammerAmt = 0.0f;
    uint32_t noiseState = 2463534242u;
    float lpNoise = 0.0f;

    std::array<float, 12> effectiveWeight{};
    std::array<float, 12> partialDecay{};
    std::array<float, 12> partialDecayMul{};
    std::array<float, 12> phaseA{};
    std::array<float, 12> phaseIncA{};
    std::array<float, 12> phaseB{};
    std::array<float, 12> phaseIncB{};
};

struct SequenceStep {
    bool isRest = false;
    std::array<char, 16> notes{};
    int count = 0;
};

class fourierpiano {
public:
    static constexpr int kSampleRate = 44100;
    static constexpr int kTableSize = 2048;

    fourierpiano();

    double noteToFreq(char noteChar) const;
    bool nextSequenceStep(const std::string& sequence, size_t& index, SequenceStep& step) const;
    void initVoice(SynthVoice& v, char noteChar, double freq, const PianoParams& params) const;
    void triggerRelease(SynthVoice& v, bool sustain) const;
    float nextVoiceSample(SynthVoice& v) const;
    void exportWav(const std::string& sequence, double noteDurationSec,
                   const std::string& filename, const PianoParams& params = PianoParams{}) const;

private:
    inline float fastSin(float phase) const {
        const float idx = phase * kTableSize;
        int i0 = static_cast<int>(idx);
        if (i0 >= kTableSize) i0 = kTableSize - 1;
        const float frac = idx - i0;
        return sinTable_[i0] + frac * (sinTable_[i0 + 1] - sinTable_[i0]);
    }

    std::array<float, kTableSize + 1> sinTable_{};
};

#endif