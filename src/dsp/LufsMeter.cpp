#include "dsp/LufsMeter.h"
#include <cmath>

void LufsMeter::KWeightChannel::prepare (double sampleRate) {
    const double sr = (sampleRate > 0.0) ? sampleRate : 44100.0;

    // ITU-R BS.1770 K-weighting approximation: +4 dB high-shelf + ~38 Hz high-pass
    auto shelfCoeffs = juce::dsp::IIR::Coefficients<double>::makeHighShelf (
        sr, 1681.974450955533, 0.7071752369554196, juce::Decibels::decibelsToGain (4.0));
    auto hpCoeffs = juce::dsp::IIR::Coefficients<double>::makeHighPass (
        sr, 38.13547087602444, 0.5003270373238773);

    highShelf.coefficients = shelfCoeffs;
    highPass.coefficients  = hpCoeffs;
    reset();
}

void LufsMeter::KWeightChannel::reset() {
    highShelf.reset();
    highPass.reset();
}

double LufsMeter::KWeightChannel::processSample (double x) {
    return highPass.processSample (highShelf.processSample (x));
}

void LufsMeter::prepare (double sampleRate) {
    const double sr = (sampleRate > 0.0) ? sampleRate : 44100.0;
    for (auto& ch : channels)
        ch.prepare (sr);

    // ~1.5 second smoothing window for steady, readable live loudness
    const double timeConstantSec = 1.5;
    alpha = 1.0 - std::exp (-1.0 / (sr * timeConstantSec));
    reset();
}

void LufsMeter::reset() {
    for (auto& ch : channels)
        ch.reset();
    smoothedEnergy = 0.0;
    currentLufs = -70.0f;
}

float LufsMeter::processBlock (const juce::AudioBuffer<float>& buffer) {
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());

    if (numSamples <= 0 || numChannels <= 0)
        return currentLufs;

    for (int s = 0; s < numSamples; ++s)
    {
        double sampleEnergy = 0.0;
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const double y = channels[static_cast<size_t> (ch)].processSample (
                static_cast<double> (buffer.getSample (ch, s)));
            sampleEnergy += y * y;
        }

        // Exponentially smoothed mean-square energy
        smoothedEnergy += alpha * (sampleEnergy - smoothedEnergy);
    }

    if (smoothedEnergy > 1e-10)
        currentLufs = static_cast<float> (-0.691 + 10.0 * std::log10 (smoothedEnergy));
    else
        currentLufs = -70.0f;

    return juce::jlimit (-70.0f, 0.0f, currentLufs);
}

float LufsMeter::measureIntegratedLufs (const juce::AudioBuffer<float>& buffer,
                                        double sampleRate,
                                        int startSample,
                                        int numSamplesToMeasure) {
    const int totalSamples = buffer.getNumSamples();
    const int numChannels  = juce::jmin (2, buffer.getNumChannels());
    if (totalSamples <= 0 || numChannels <= 0)
        return -14.0f;

    const int begin = juce::jlimit (0, totalSamples - 1, startSample);
    const int end   = (numSamplesToMeasure > 0)
                          ? juce::jlimit (begin + 1, totalSamples, begin + numSamplesToMeasure)
                          : totalSamples;

    std::array<KWeightChannel, 2> filters;
    for (auto& f : filters)
        f.prepare (sampleRate);

    // Measure in 400ms blocks and ignore silent blocks (< -70 LUFS)
    const int blockSize = juce::jmax (1, static_cast<int> (sampleRate * 0.4));
    double gatedEnergySum = 0.0;
    int validBlocks = 0;

    for (int start = begin; start < end; start += blockSize)
    {
        const int len = juce::jmin (blockSize, end - start);
        double blockEnergy = 0.0;

        for (int s = 0; s < len; ++s)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const double y = filters[static_cast<size_t> (ch)].processSample (
                    static_cast<double> (buffer.getSample (ch, start + s)));
                blockEnergy += y * y;
            }
        }

        const double meanSquare = blockEnergy / static_cast<double> (len);
        const double blockLufs  = (meanSquare > 1e-10)
                                      ? (-0.691 + 10.0 * std::log10 (meanSquare))
                                      : -100.0;

        if (blockLufs > -70.0)
        {
            gatedEnergySum += meanSquare;
            ++validBlocks;
        }
    }

    if (validBlocks == 0)
        return -70.0f;

    const double avgEnergy = gatedEnergySum / static_cast<double> (validBlocks);
    const float lufs = static_cast<float> (-0.691 + 10.0 * std::log10 (avgEnergy));
    return juce::jlimit (-70.0f, 0.0f, lufs);
}