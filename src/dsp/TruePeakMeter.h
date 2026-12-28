#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

class TruePeakMeter
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Real-time safe: returns 4x oversampled linear True Peak without modifying input buffer
    float processBlock (const juce::AudioBuffer<float>& buffer);

private:
    // 2 channels, factor 2 (2^2 = 4x oversampling), ITU-R BS.1770-style FIR interpolation
    juce::dsp::Oversampling<float> oversampler {
        2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false
    };
    int preparedBlockSize = 512;
};