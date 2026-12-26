#pragma once
#include "core/PluginProcessor.h"

class ZeroBiasAudioProcessorEditor : public juce::AudioProcessorEditor {
public:
    explicit ZeroBiasAudioProcessorEditor (ZeroBiasAudioProcessor&);
    ~ZeroBiasAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ZeroBiasAudioProcessor& audioProcessor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZeroBiasAudioProcessorEditor)
};