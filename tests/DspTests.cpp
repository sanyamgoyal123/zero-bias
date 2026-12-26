#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

#include "dsp/LufsMeter.h"
#include "dsp/ABSwitcher.h"

namespace
{
    juce::AudioBuffer<float> makeStereoSine (double sampleRate, double freqHz, float amplitude, int numSamples)
    {
        juce::AudioBuffer<float> buf (2, numSamples);
        const double inc = juce::MathConstants<double>::twoPi * freqHz / sampleRate;
        for (int i = 0; i < numSamples; ++i)
        {
            const float s = amplitude * static_cast<float> (std::sin (inc * i));
            buf.setSample (0, i, s);
            buf.setSample (1, i, s);
        }
        return buf;
    }

    float feedMeter (LufsMeter& meter, const juce::AudioBuffer<float>& signal, int blockSize = 512)
    {
        float lastLufs = -70.0f;
        juce::AudioBuffer<float> block (signal.getNumChannels(), blockSize);

        for (int pos = 0; pos + blockSize <= signal.getNumSamples(); pos += blockSize)
        {
            for (int ch = 0; ch < signal.getNumChannels(); ++ch)
                block.copyFrom (ch, 0, signal, ch, pos, blockSize);

            lastLufs = meter.processBlock (block);
        }
        return lastLufs;
    }
}

TEST_CASE ("LufsMeter handles silence cleanly", "[lufs]")
{
    LufsMeter meter;
    meter.prepare (48000.0);

    juce::AudioBuffer<float> silence (2, 48000);
    silence.clear();

    const float lufs = feedMeter (meter, silence);
    REQUIRE (std::isfinite (lufs));
    REQUIRE (lufs <= -65.0f);
}

TEST_CASE ("LufsMeter tracks 1 kHz sine linearity within +/- 0.1 dB", "[lufs]")
{
    constexpr double sr = 48000.0;
    constexpr int fourSeconds = static_cast<int> (sr * 4.0);

    LufsMeter meterA, meterB;
    meterA.prepare (sr);
    meterB.prepare (sr);

    // 0.5 amplitude (-6.02 dBFS) vs 0.25 amplitude (-12.04 dBFS)
    auto loudSine  = makeStereoSine (sr, 1000.0, 0.5f, fourSeconds);
    auto quietSine = makeStereoSine (sr, 1000.0, 0.25f, fourSeconds);

    const float lufsLoud  = feedMeter (meterA, loudSine);
    const float lufsQuiet = feedMeter (meterB, quietSine);

    // Halving amplitude MUST drop LUFS by exactly 6.0206 dB
    const float deltaDb = lufsLoud - lufsQuiet;
    REQUIRE_THAT (deltaDb, Catch::Matchers::WithinAbs (6.0206, 0.1));
}

TEST_CASE ("LufsMeter matches ITU-R BS.1770 1 kHz stereo reference", "[lufs]")
{
    constexpr double sr = 48000.0;
    constexpr int fourSeconds = static_cast<int> (sr * 4.0);

    LufsMeter meter;
    meter.prepare (sr);

    // Full-scale (1.0) stereo 1 kHz sine = -0.691 LUFS under ITU-R BS.1770-4
    auto fullScale = makeStereoSine (sr, 1000.0, 1.0f, fourSeconds);
    const float lufs = feedMeter (meter, fullScale);

    REQUIRE_THAT (lufs, Catch::Matchers::WithinAbs (-0.691, 0.2));
}

TEST_CASE ("ABSwitcher crossfades cleanly without NaN or Inf", "[ab]")
{
    ABSwitcher switcher;
    switcher.prepare (48000.0);

    auto mixBuf = makeStereoSine (48000.0, 440.0, 0.5f, 1024);
    auto refBuf = makeStereoSine (48000.0, 880.0, 0.5f, 4096);
    int playhead = 0;

    // Flip from A to B with -6 dB gain match applied
    const float gainB = juce::Decibels::decibelsToGain (-6.0f);
    switcher.process (mixBuf, &refBuf, playhead, true, true, gainB);

    for (int ch = 0; ch < 2; ++ch)
    {
        for (int i = 0; i < mixBuf.getNumSamples(); ++i)
        {
            const float s = mixBuf.getSample (ch, i);
            REQUIRE (std::isfinite (s));
            REQUIRE (std::abs (s) <= 1.0f);
        }
    }
}