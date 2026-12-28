#include "dsp/TruePeakMeter.h"
#include <algorithm>
#include <cmath>

void TruePeakMeter::prepare (double, int maxBlockSize)
{
    preparedBlockSize = juce::jmax (1, maxBlockSize);
    oversampler.initProcessing (static_cast<size_t> (preparedBlockSize));
    oversampler.reset();
}

void TruePeakMeter::reset()
{
    oversampler.reset();
}

float TruePeakMeter::processBlock (const juce::AudioBuffer<float>& buffer)
{
    const int totalSamples = buffer.getNumSamples();
    const int numChannels  = juce::jmin (2, buffer.getNumChannels());

    if (totalSamples <= 0 || numChannels <= 0)
        return 0.0f;

    float maxPeak = buffer.getMagnitude (0, totalSamples);
    juce::dsp::AudioBlock<const float> fullBlock (buffer);
    auto stereoBlock = fullBlock.getSubsetChannelBlock (0, static_cast<size_t> (numChannels));

    int offset = 0;
    while (offset < totalSamples)
    {
        const int chunk = juce::jmin (preparedBlockSize, totalSamples - offset);
        auto subBlock = stereoBlock.getSubBlock (static_cast<size_t> (offset),
                                                 static_cast<size_t> (chunk));

        auto osBlock = oversampler.processSamplesUp (subBlock);
        const size_t osSamples = osBlock.getNumSamples();

        for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
        {
            const float* ptr = osBlock.getChannelPointer (ch);
            for (size_t s = 0; s < osSamples; ++s)
            {
                const float a = std::abs (ptr[s]);
                if (a > maxPeak)
                    maxPeak = a;
            }
        }

        offset += chunk;
    }

    return maxPeak;
}