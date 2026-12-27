#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>

class MonitorProcessor {
public:
    enum class BandSolo    { Off = 0, Sub, LowMid, Mid, High };
    enum class StereoMode  { Stereo = 0, Mono, Side };
    enum class SpeakerMode { Studio = 0, Phone, Laptop, Car };

    static constexpr int kNumBands = 4;

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Real-time safe: runs post-A/B on the output buffer
    void process (juce::AudioBuffer<float>& buffer,
                  BandSolo bandSolo,
                  StereoMode stereoMode,
                  SpeakerMode speakerMode);

    // Real-time safe: tracks live mix 4-band tonal profile (dB relative to total energy)
    void analyzeMixBlock (const juce::AudioBuffer<float>& buffer,
                          std::array<float, kNumBands>& outRelativeDb);

    // Offline helper: computes 4-band tonal profile of a loaded reference track
    static std::array<float, kNumBands> measureTrackBandProfile (const juce::AudioBuffer<float>& buffer,
                                                                 double sampleRate);

private:
    struct FourBandSplitter {
        juce::dsp::LinkwitzRileyFilter<float> lp120, hp120;
        juce::dsp::LinkwitzRileyFilter<float> lp500, hp500;
        juce::dsp::LinkwitzRileyFilter<float> lp4k,  hp4k;

        void prepare (double sampleRate, int maxBlockSize);
        void reset();
        void splitSample (int ch, float x, std::array<float, kNumBands>& outBands);
    };

    struct SpeakerFilterChannel {
        // Phone: HPF 350 Hz, Peak +4 dB @ 1.8 kHz, LPF 4.5 kHz
        juce::dsp::IIR::Filter<float> phoneHp, phonePeak, phoneLp;
        // Laptop: HPF 180 Hz, Peak +2.5 dB @ 1.2 kHz, LPF 12 kHz
        juce::dsp::IIR::Filter<float> laptopHp, laptopPeak, laptopLp;
        // Car: LowShelf +3.5 dB @ 70 Hz, HighShelf -2.5 dB @ 8 kHz
        juce::dsp::IIR::Filter<float> carLow, carHigh;

        void prepare (double sampleRate);
        void reset();
    };

    FourBandSplitter monitorSplitter;
    FourBandSplitter mixAnalyzerSplitter;
    std::array<SpeakerFilterChannel, 2> speakerChannels;

    std::array<double, kNumBands> smoothedBandEnergy { 0.0, 0.0, 0.0, 0.0 };
    double analyzerAlpha = 0.001;
};