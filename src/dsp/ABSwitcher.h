#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

class ABSwitcher {
public:
    void prepare (double sampleRate);
    void process (juce::AudioBuffer<float>& dawBuffer,
                  const juce::AudioBuffer<float>* refBuffer,
                  int& refPlayhead,
                  bool isRefPlaying,
                  bool listenToB,
                  float refTargetGainLinear,
                  int loopStart = 0,
                  int loopEnd = -1);
    void setCrossfadeMs (double sampleRate, float ms);

private:
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> crossfade;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> refGain;
};