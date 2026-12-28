#pragma once
#include "core/PluginProcessor.h"
#include "ui/ZeroBiasLookAndFeel.h"
#include "ui/SettingsModal.h"
#include "ui/HintsOverlay.h"

#include <array>
#include <memory>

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
    void fileDragMove (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

private:
    static constexpr int kWidth      = 620;
    static constexpr int kActiveCardHeight  = 96;
    static constexpr int kCompactCardHeight = 36;
    static constexpr int kCardGap    = 8;
    static constexpr int kCardsTopY  = 56;

    void timerCallback() override;
    void openFileChooserForSlot (int slotIndex);
    void openSettingsModal();
    void toggleBlindMode();
    void updateLabels();
    void updateWindowSize();
    void drawHeader (juce::Graphics& g);
    void drawSlotCard (juce::Graphics& g, int slotIndex, bool isActive);
    void drawTelemetryCard (juce::Graphics& g);
    void drawBandSoloSection (juce::Graphics& g);
    void drawMonitorStrip (juce::Graphics& g);
    void syncMonitorButtonsFromParams();
    void openHintsOverlay();

    juce::Rectangle<int> getSlotBounds (int slotIndex) const;
    int getSlotHeight (int slotIndex) const;
    int getCardsBottomY() const;
    int getSlotIndexAt (juce::Point<int> pt) const;
    float xToNorm (int slotIndex, int mouseX) const;

    ZeroBiasAudioProcessor& audioProcessor;
    ZeroBiasLookAndFeel customLookAndFeel;

    juce::TextButton blindButton { "BLIND" };
    juce::TextButton hintsButton { "HINTS" };
    juce::TextButton settingsButton;
    juce::TextButton addSlotButton;
    juce::TextButton abButton;
    juce::ToggleButton autoMatchToggle { "Auto Match" };
    juce::ToggleButton dawSyncToggle { "Sync to DAW" };

    std::array<juce::TextButton, ZeroBiasAudioProcessor::kNumSlots> playPauseButtons;
    std::array<juce::TextButton, ZeroBiasAudioProcessor::kNumSlots> removeButtons;
    std::array<juce::Label, ZeroBiasAudioProcessor::kNumSlots> fileLabels;
    std::array<juce::TextButton, 4> bandSoloButtons;
    std::array<juce::TextButton, 3> stereoButtons;
    std::array<juce::TextButton, 4> speakerButtons;
    std::array<juce::TextButton, 4> streamButtons;
    juce::TextButton resetMonitorButton { "RESET" };
    juce::Slider refTrimSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> refTrimAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> abAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoMatchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> dawSyncAttachment;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::unique_ptr<SettingsModal> settingsModal;
    std::unique_ptr<HintsOverlay> hintsOverlay;

    int lastTrackVersion = -1;
    int lastHintVersion = -1;
    int hoveredDropSlot = -1;
    int dragSlotIndex = -1;
    int dragStartX = 0;
    bool isDraggingLoop = false;
    bool isBlindMode = false;
    bool blindSwapped = false;
    juce::String revealBannerText;
    int revealBannerTicks = 0;
    std::array<std::vector<float>, ZeroBiasAudioProcessor::kNumSlots> cachedPeaks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZeroBiasAudioProcessorEditor)
};