#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "core/UserSettings.h"
#include <functional>

class SettingsModal : public juce::Component
{
public:
    explicit SettingsModal (UserSettings& settingsRef);
    ~SettingsModal() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Called after Reload / Reset / Apply so parent can recompute slot metrics & repaint
    std::function<void()> onSettingsChanged;
    std::function<void()> onCloseRequested;

private:
    void syncControlsFromSettings();
    void applyControlsToSettings();

    UserSettings& settings;

    juce::TextButton closeButton { "X" };
    juce::TextButton reloadButton { "RELOAD XML" };
    juce::TextButton resetButton { "RESET DEFAULTS" };
    juce::TextButton applyButton { "APPLY & SAVE" };

    // Streaming targets (LUFS)
    juce::Slider spotifySlider;
    juce::Slider appleSlider;
    juce::Slider tiktokSlider;

    // Crossovers (Hz)
    juce::Slider subHzSlider;
    juce::Slider lowMidHzSlider;
    juce::Slider highHzSlider;

    // Clipping & phase
    juce::Slider clipCeilingSlider;
    juce::Slider clipHoldSlider;
    juce::Slider phaseWarnSlider;

    // Hints & A/B crossfade
    juce::Slider hintDeadbandSlider;
    juce::Slider abCrossfadeSlider;

    juce::Label statusLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsModal)
};