#include "ui/PluginEditor.h"

ZeroBiasAudioProcessorEditor::ZeroBiasAudioProcessorEditor (ZeroBiasAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p) {
    setSize (600, 360);
}

void ZeroBiasAudioProcessorEditor::paint (juce::Graphics& g) {
    g.fillAll (juce::Colour (0xff12141a));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawFittedText ("ZeroBias", getLocalBounds().reduced (20),
                      juce::Justification::centredTop, 1);

    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (15.0f));
    g.drawFittedText ("v0.1 Shell Ready - Drop Reference Track Coming Next",
                      getLocalBounds(), juce::Justification::centred, 1);
}

void ZeroBiasAudioProcessorEditor::resized() {}