#pragma once
#include "core/PluginProcessor.h"
#include "ui/ZeroBiasLookAndFeel.h"

class ZeroBiasAudioProcessorEditor : public juce::AudioProcessorEditor,
                                     public juce::FileDragAndDropTarget,
                                     private juce::Timer
{
public:
    explicit ZeroBiasAudioProcessorEditor (ZeroBiasAudioProcessor&);
    ~ZeroBiasAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void openFileChooser();
    void updateLabels();
    float xToNorm (int mouseX) const;

    juce::Rectangle<int> getWaveformBounds() const { return { 24, 58, getWidth() - 48, 112 }; }

    ZeroBiasAudioProcessor& audioProcessor;
    ZeroBiasLookAndFeel customLookAndFeel;

    juce::TextButton abButton;
    juce::TextButton playPauseButton;
    juce::TextButton removeButton;
    juce::ToggleButton autoMatchToggle { "Auto Match" };
    juce::ToggleButton dawSyncToggle { "Sync to DAW" };
    juce::Label fileLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> abAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoMatchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dawSyncAttachment;
    std::unique_ptr<juce::FileChooser> fileChooser;

    int lastTrackVersion = -1;
    bool isDraggingFile = false;
    int dragStartX = 0;
    std::vector<float> cachedPeaks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZeroBiasAudioProcessorEditor)
};