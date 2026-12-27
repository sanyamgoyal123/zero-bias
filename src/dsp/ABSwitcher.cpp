#include "dsp/ABSwitcher.h"

void ABSwitcher::prepare (double sampleRate)
{
    crossfade.reset (sampleRate, 0.010); // 10ms click-free A/B fade
    crossfade.setCurrentAndTargetValue (0.0f);

    refGain.reset (sampleRate, 0.050);   // 50ms smooth volume-match ramp
    refGain.setCurrentAndTargetValue (1.0f);
}

void ABSwitcher::process (juce::AudioBuffer<float>& dawBuffer,
                          const juce::AudioBuffer<float>* refBuffer,
                          int& refPlayhead,
                          bool isRefPlaying,
                          bool listenToB,
                          float refTargetGainLinear,
                          int loopStart,
                          int loopEnd)
{
    const int numSamples  = dawBuffer.getNumSamples();
    const int numChannels = dawBuffer.getNumChannels();

    const bool hasRef = (refBuffer != nullptr && refBuffer->getNumSamples() > 0);
    crossfade.setTargetValue ((listenToB && hasRef) ? 1.0f : 0.0f);
    refGain.setTargetValue (refTargetGainLinear);

    const int refLen      = hasRef ? refBuffer->getNumSamples() : 0;
    const int refChannels = hasRef ? refBuffer->getNumChannels() : 0;
    const int effStart    = (hasRef && loopEnd > loopStart) ? juce::jlimit (0, refLen - 1, loopStart) : 0;
    const int effEnd      = (hasRef && loopEnd > loopStart) ? juce::jlimit (effStart + 1, refLen, loopEnd) : refLen;

    for (int s = 0; s < numSamples; ++s)
    {
        const float mixB = crossfade.getNextValue();
        const float mixA = 1.0f - mixB;
        const float gainB = refGain.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float dawSample = dawBuffer.getSample (ch, s);
            float refSample = 0.0f;

            if (hasRef && isRefPlaying)
            {
                if (refPlayhead < effStart || refPlayhead >= effEnd)
                    refPlayhead = effStart;

                const int srcCh = (ch < refChannels) ? ch : 0;
                refSample = refBuffer->getSample (srcCh, refPlayhead) * gainB;
            }

            dawBuffer.setSample (ch, s, dawSample * mixA + refSample * mixB);
        }

        if (hasRef && isRefPlaying)
        {
            if (++refPlayhead >= effEnd)
                refPlayhead = effStart;
        }
    }
}

void ABSwitcher::setCrossfadeMs (double sampleRate, float ms)
{
    const float current = crossfade.getCurrentValue();
    const float target  = crossfade.getTargetValue();
    crossfade.reset (sampleRate, juce::jlimit (2.0f, 50.0f, ms) * 0.001);
    crossfade.setCurrentAndTargetValue (current);
    crossfade.setTargetValue (target);
}