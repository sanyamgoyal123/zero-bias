#include "dsp/MonitorProcessor.h"
#include <cmath>

void MonitorProcessor::FourBandSplitter::prepare (double sampleRate, int maxBlockSize) {
    const double sr = (sampleRate > 0.0) ? sampleRate : 44100.0;
    const auto bs   = static_cast<juce::uint32> (juce::jmax (1, maxBlockSize));
    juce::dsp::ProcessSpec spec { sr, bs, 2 };

    auto setup = [&] (juce::dsp::LinkwitzRileyFilter<float>& f,
                      juce::dsp::LinkwitzRileyFilterType type,
                      float cutoffHz)
    {
        f.prepare (spec);
        f.setType (type);
        f.setCutoffFrequency (cutoffHz);
    };

    setup (lp120, juce::dsp::LinkwitzRileyFilterType::lowpass,  120.0f);
    setup (hp120, juce::dsp::LinkwitzRileyFilterType::highpass, 120.0f);
    setup (lp500, juce::dsp::LinkwitzRileyFilterType::lowpass,  500.0f);
    setup (hp500, juce::dsp::LinkwitzRileyFilterType::highpass, 500.0f);
    setup (lp4k,  juce::dsp::LinkwitzRileyFilterType::lowpass,  4000.0f);
    setup (hp4k,  juce::dsp::LinkwitzRileyFilterType::highpass, 4000.0f);
    reset();
}

void MonitorProcessor::FourBandSplitter::reset() {
    lp120.reset(); hp120.reset();
    lp500.reset(); hp500.reset();
    lp4k.reset();  hp4k.reset();
}

void MonitorProcessor::FourBandSplitter::splitSample (int ch, float x,
                                                      std::array<float, kNumBands>& outBands) {
    const float sub       = lp120.processSample (ch, x);
    const float above120  = hp120.processSample (ch, x);
    const float lowMid    = lp500.processSample (ch, above120);
    const float above500  = hp500.processSample (ch, above120);
    const float mid       = lp4k.processSample  (ch, above500);
    const float high      = hp4k.processSample  (ch, above500);

    outBands[0] = sub;
    outBands[1] = lowMid;
    outBands[2] = mid;
    outBands[3] = high;
}

void MonitorProcessor::SpeakerFilterChannel::prepare (double sampleRate) {
    const double sr = (sampleRate > 0.0) ? sampleRate : 44100.0;
    const float nyqLimit = static_cast<float> (sr * 0.45);

    // Phone speaker emulation
    phoneHp.coefficients   = juce::dsp::IIR::Coefficients<float>::makeHighPass   (sr, juce::jmin (350.0f, nyqLimit));
    phonePeak.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, juce::jmin (1800.0f, nyqLimit), 1.0f, juce::Decibels::decibelsToGain (4.0f));
    phoneLp.coefficients   = juce::dsp::IIR::Coefficients<float>::makeLowPass    (sr, juce::jmin (4500.0f, nyqLimit));

    // Laptop speaker emulation
    laptopHp.coefficients   = juce::dsp::IIR::Coefficients<float>::makeHighPass   (sr, juce::jmin (180.0f, nyqLimit));
    laptopPeak.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sr, juce::jmin (1200.0f, nyqLimit), 0.9f, juce::Decibels::decibelsToGain (2.5f));
    laptopLp.coefficients   = juce::dsp::IIR::Coefficients<float>::makeLowPass    (sr, juce::jmin (12000.0f, nyqLimit));

    // Car cabin emulation
    carLow.coefficients  = juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sr, juce::jmin (70.0f, nyqLimit), 0.7f, juce::Decibels::decibelsToGain (3.5f));
    carHigh.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, juce::jmin (8000.0f, nyqLimit), 0.7f, juce::Decibels::decibelsToGain (-2.5f));
    reset();
}

void MonitorProcessor::SpeakerFilterChannel::reset() {
    phoneHp.reset(); phonePeak.reset(); phoneLp.reset();
    laptopHp.reset(); laptopPeak.reset(); laptopLp.reset();
    carLow.reset(); carHigh.reset();
}

void MonitorProcessor::prepare (double sampleRate, int maxBlockSize) {
    const double sr = (sampleRate > 0.0) ? sampleRate : 44100.0;
    monitorSplitter.prepare (sr, maxBlockSize);
    mixAnalyzerSplitter.prepare (sr, maxBlockSize);

    for (auto& ch : speakerChannels)
        ch.prepare (sr);

    // ~1.0 second smoothing for readable tonal balance bars
    analyzerAlpha = 1.0 - std::exp (-1.0 / (sr * 1.0));
    switchFade.reset (sr, 0.008); // 8ms click-free fade on monitor mode switch
    switchFade.setCurrentAndTargetValue (1.0f);
    corrAlpha = 1.0 - std::exp (-1.0 / (sr * 0.3)); // 300ms correlation smoothing
    reset();
}

void MonitorProcessor::reset() {
    monitorSplitter.reset();
    mixAnalyzerSplitter.reset();
    for (auto& ch : speakerChannels)
        ch.reset();
    smoothedBandEnergy.fill (0.0);
    switchFade.setCurrentAndTargetValue (1.0f);
    smoothedLR = smoothedL2 = smoothedR2 = 0.0;
    currentCorrelation = 1.0f;
}

void MonitorProcessor::process (juce::AudioBuffer<float>& buffer,
                                BandSolo bandSolo,
                                StereoMode stereoMode,
                                SpeakerMode speakerMode) {
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numSamples <= 0 || numChannels <= 0)
        return;

    if (bandSolo != lastBandSolo || stereoMode != lastStereoMode || speakerMode != lastSpeakerMode)
    {
        if (bandSolo != lastBandSolo)
            monitorSplitter.reset();
        if (speakerMode != lastSpeakerMode)
            for (auto& ch : speakerChannels)
                ch.reset();

        lastBandSolo    = bandSolo;
        lastStereoMode  = stereoMode;
        lastSpeakerMode = speakerMode;

        switchFade.setCurrentAndTargetValue (0.0f);
        switchFade.setTargetValue (1.0f);
    }

    // 1. 4-Band Solo (if active)
    if (bandSolo != BandSolo::Off)
    {
        const int targetBand = static_cast<int> (bandSolo) - 1;
        std::array<float, kNumBands> bands {};

        for (int s = 0; s < numSamples; ++s)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                monitorSplitter.splitSample (ch, buffer.getSample (ch, s), bands);
                buffer.setSample (ch, s, bands[static_cast<size_t> (targetBand)]);
            }
        }
    }

    // 2. Monitor Matrix (Stereo / Mono / Side)
    if (numChannels == 2 && stereoMode != StereoMode::Stereo)
    {
        auto* left  = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        if (stereoMode == StereoMode::Mono)
        {
            for (int s = 0; s < numSamples; ++s)
            {
                const float m = 0.5f * (left[s] + right[s]);
                left[s]  = m;
                right[s] = m;
            }
        }
        else if (stereoMode == StereoMode::Side)
        {
            for (int s = 0; s < numSamples; ++s)
            {
                const float side = 0.5f * (left[s] - right[s]);
                left[s]  = side;
                right[s] = side;
            }
        }
    }

    // 3. Speaker Emulation (Studio = Bypass)
    if (speakerMode != SpeakerMode::Studio)
    {
        for (int s = 0; s < numSamples; ++s)
        {
            if (speakerMode == SpeakerMode::Phone && numChannels == 2)
            {
                // Phone speakers are mono
                const float mono = 0.5f * (buffer.getSample (0, s) + buffer.getSample (1, s));
                auto& f = speakerChannels[0];
                float y = f.phoneLp.processSample (f.phonePeak.processSample (f.phoneHp.processSample (mono)));
                buffer.setSample (0, s, y);
                buffer.setSample (1, s, y);
                continue;
            }

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& f = speakerChannels[static_cast<size_t> (ch)];
                float x = buffer.getSample (ch, s);

                if (speakerMode == SpeakerMode::Phone)
                    x = f.phoneLp.processSample (f.phonePeak.processSample (f.phoneHp.processSample (x)));
                else if (speakerMode == SpeakerMode::Laptop)
                    x = f.laptopLp.processSample (f.laptopPeak.processSample (f.laptopHp.processSample (x)));
                else if (speakerMode == SpeakerMode::Car)
                    x = f.carHigh.processSample (f.carLow.processSample (x));

                buffer.setSample (ch, s, x);
            }
        }
    }

    // 4. Click-free fade on monitor mode switch
    if (switchFade.isSmoothing())
    {
        for (int s = 0; s < numSamples; ++s)
        {
            const float g = switchFade.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.setSample (ch, s, buffer.getSample (ch, s) * g);
        }
    }
}

void MonitorProcessor::analyzeMixBlock (const juce::AudioBuffer<float>& buffer,
                                        std::array<float, kNumBands>& outRelativeDb) {
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    if (numSamples <= 0 || numChannels <= 0)
        return;

    std::array<float, kNumBands> bands {};
    for (int s = 0; s < numSamples; ++s)
    {
        std::array<double, kNumBands> sampleEnergy { 0.0, 0.0, 0.0, 0.0 };
        for (int ch = 0; ch < numChannels; ++ch)
        {
            mixAnalyzerSplitter.splitSample (ch, buffer.getSample (ch, s), bands);
            for (size_t b = 0; b < kNumBands; ++b)
                sampleEnergy[b] += static_cast<double> (bands[b]) * static_cast<double> (bands[b]);
        }

        for (size_t b = 0; b < kNumBands; ++b)
            smoothedBandEnergy[b] += analyzerAlpha * (sampleEnergy[b] - smoothedBandEnergy[b]);
    }

    double totalEnergy = 0.0;
    for (double e : smoothedBandEnergy)
        totalEnergy += e;

    const double totalDb = (totalEnergy > 1e-10) ? 10.0 * std::log10 (totalEnergy) : -100.0;
    for (size_t b = 0; b < kNumBands; ++b)
    {
        const double bandDb = (smoothedBandEnergy[b] > 1e-10) ? 10.0 * std::log10 (smoothedBandEnergy[b]) : -100.0;
        outRelativeDb[b] = static_cast<float> (bandDb - totalDb);
    }
}

float MonitorProcessor::analyzePhaseCorrelation (const juce::AudioBuffer<float>& buffer) {
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() < 2)
        return 1.0f;

    const auto* left  = buffer.getReadPointer (0);
    const auto* right = buffer.getReadPointer (1);

    for (int s = 0; s < numSamples; ++s)
    {
        const double l = static_cast<double> (left[s]);
        const double r = static_cast<double> (right[s]);
        smoothedLR += corrAlpha * (l * r - smoothedLR);
        smoothedL2 += corrAlpha * (l * l - smoothedL2);
        smoothedR2 += corrAlpha * (r * r - smoothedR2);
    }

    const double denom = std::sqrt (smoothedL2 * smoothedR2);
    if (denom > 1e-10)
        currentCorrelation = static_cast<float> (juce::jlimit (-1.0, 1.0, smoothedLR / denom));
    else
        currentCorrelation = 1.0f;

    return currentCorrelation;
}

std::array<float, MonitorProcessor::kNumBands> MonitorProcessor::measureTrackBandProfile (
    const juce::AudioBuffer<float>& buffer,
    double sampleRate,
    int startSample,
    int numSamplesToMeasure,
    float subHz,
    float lowMidHz,
    float highHz)
{
    std::array<float, kNumBands> profile { 0.0f, 0.0f, 0.0f, 0.0f };
    const int totalSamples = buffer.getNumSamples();
    const int numChannels  = juce::jmin (2, buffer.getNumChannels());
    if (totalSamples <= 0 || numChannels <= 0)
        return profile;

    const int begin = juce::jlimit (0, totalSamples - 1, startSample);
    const int end   = (numSamplesToMeasure > 0)
                          ? juce::jlimit (begin + 1, totalSamples, begin + numSamplesToMeasure)
                          : totalSamples;

    FourBandSplitter splitter;
    splitter.prepare (sampleRate, 512);
    splitter.setCrossovers (subHz, lowMidHz, highHz);

    std::array<double, kNumBands> sumEnergy { 0.0, 0.0, 0.0, 0.0 };
    std::array<float, kNumBands> bands {};

    for (int s = begin; s < end; ++s)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            splitter.splitSample (ch, buffer.getSample (ch, s), bands);
            for (size_t b = 0; b < kNumBands; ++b)
                sumEnergy[b] += static_cast<double> (bands[b]) * static_cast<double> (bands[b]);
        }
    }

    double totalEnergy = 0.0;
    for (double e : sumEnergy)
        totalEnergy += e;

    if (totalEnergy <= 1e-10)
        return profile;

    const double totalDb = 10.0 * std::log10 (totalEnergy);
    for (size_t b = 0; b < kNumBands; ++b)
    {
        const double bandDb = (sumEnergy[b] > 1e-10) ? 10.0 * std::log10 (sumEnergy[b]) : -100.0;
        profile[b] = static_cast<float> (bandDb - totalDb);
    }
    return profile;
}

void MonitorProcessor::FourBandSplitter::setCrossovers (float subHz, float lowMidHz, float highHz)
{
    lp120.setCutoffFrequency (subHz);
    hp120.setCutoffFrequency (subHz);
    lp500.setCutoffFrequency (lowMidHz);
    hp500.setCutoffFrequency (lowMidHz);
    lp4k.setCutoffFrequency  (highHz);
    hp4k.setCutoffFrequency  (highHz);
}

void MonitorProcessor::setCrossovers (float subHz, float lowMidHz, float highHz)
{
    monitorSplitter.setCrossovers (subHz, lowMidHz, highHz);
    mixAnalyzerSplitter.setCrossovers (subHz, lowMidHz, highHz);
}