#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>

class LufsMeter {
public:
    void prepare (double sampleRate);
    void reset();

    // Real-time safe: updates rolling short-term loudness of live DAW audio
    float processBlock (const juce::AudioBuffer<float>& buffer);

    static float measureIntegratedLufs (const juce::AudioBuffer<float>& buffer,
                                        double sampleRate,
                                        int startSample = 0,
                                        int numSamplesToMeasure = -1);

private:
    struct KWeightChannel {
        juce::dsp::IIR::Filter<double> highShelf;
        juce::dsp::IIR::Filter<double> highPass;

        void prepare (double sampleRate);
        void reset();
        double processSample (double x);
    };

    std::array<KWeightChannel, 2> channels;
    double smoothedEnergy = 0.0;
    double alpha = 0.001;
    float currentLufs = -70.0f;
};