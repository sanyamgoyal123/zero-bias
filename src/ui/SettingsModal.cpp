#include "ui/SettingsModal.h"
#include <array>

namespace
{
    void configureSlider (juce::Slider& s, double minVal, double maxVal, double step, const juce::String& suffix)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 20);
        s.setRange (minVal, maxVal, step);
        s.setTextValueSuffix (suffix);
        s.setColour (juce::Slider::trackColourId, juce::Colour (0xff222836));
        s.setColour (juce::Slider::thumbColourId, juce::Colour (0xff38bdf8));
        s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff0f131c));
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::white.withAlpha (0.12f));
    }
}

SettingsModal::SettingsModal (UserSettings& settingsRef)
    : settings (settingsRef)
{
    setInterceptsMouseClicks (true, true);

    configureSlider (spotifySlider,    -24.0, -6.0, 0.5,  " LUFS");
    configureSlider (appleSlider,      -24.0, -6.0, 0.5,  " LUFS");
    configureSlider (tiktokSlider,     -24.0, -6.0, 0.5,  " LUFS");

    configureSlider (subHzSlider,       40.0,  250.0, 1.0,  " Hz");
    configureSlider (lowMidHzSlider,   150.0, 1500.0, 5.0,  " Hz");
    configureSlider (highHzSlider,    1500.0, 10000.0, 50.0, " Hz");

    configureSlider (clipCeilingSlider, -3.0,  0.0,  0.1,  " dB");
    configureSlider (clipHoldSlider,     0.5,  5.0,  0.1,  " s");
    configureSlider (phaseWarnSlider,   -0.5,  0.2,  0.05, "");

    configureSlider (hintDeadbandSlider, 1.0,  6.0,  0.5,  " dB");
    configureSlider (abCrossfadeSlider,  2.0,  50.0, 1.0,  " ms");

    for (auto* s : { &spotifySlider, &appleSlider, &tiktokSlider,
                      &subHzSlider, &lowMidHzSlider, &highHzSlider,
                      &clipCeilingSlider, &clipHoldSlider, &phaseWarnSlider,
                      &hintDeadbandSlider, &abCrossfadeSlider })
    {
        addAndMakeVisible (*s);
    }

    closeButton.setComponentID ("remove_btn");
    closeButton.onClick = [this]
    {
        if (onCloseRequested)
            onCloseRequested();
    };
    addAndMakeVisible (closeButton);

    reloadButton.onClick = [this]
    {
        settings.loadFromDisk();
        syncControlsFromSettings();
        statusLabel.setText ("Reloaded from settings.xml", juce::dontSendNotification);
        if (onSettingsChanged)
            onSettingsChanged();
    };
    addAndMakeVisible (reloadButton);

    resetButton.setComponentID ("reset_mon_btn");
    resetButton.onClick = [this]
    {
        settings.resetToDefaults();
        syncControlsFromSettings();
        statusLabel.setText ("Reset to defaults & saved", juce::dontSendNotification);
        if (onSettingsChanged)
            onSettingsChanged();
    };
    addAndMakeVisible (resetButton);

    applyButton.onClick = [this]
    {
        applyControlsToSettings();
        statusLabel.setText ("Saved to settings.xml", juce::dontSendNotification);
        if (onSettingsChanged)
            onSettingsChanged();
    };
    addAndMakeVisible (applyButton);

    statusLabel.setColour (juce::Label::textColourId, juce::Colour (0xff94a3b8));
    statusLabel.setFont (juce::FontOptions (11.0f));
    addAndMakeVisible (statusLabel);

    syncControlsFromSettings();
}

void SettingsModal::syncControlsFromSettings()
{
    spotifySlider.setValue    (settings.getSpotifyTargetLufs(),  juce::dontSendNotification);
    appleSlider.setValue      (settings.getAppleTargetLufs(),    juce::dontSendNotification);
    tiktokSlider.setValue     (settings.getTiktokTargetLufs(),   juce::dontSendNotification);

    subHzSlider.setValue      (settings.getCrossoverSubHz(),     juce::dontSendNotification);
    lowMidHzSlider.setValue   (settings.getCrossoverLowMidHz(),  juce::dontSendNotification);
    highHzSlider.setValue     (settings.getCrossoverHighHz(),    juce::dontSendNotification);

    clipCeilingSlider.setValue(settings.getClipCeilingDb(),      juce::dontSendNotification);
    clipHoldSlider.setValue   (settings.getClipHoldSec(),        juce::dontSendNotification);
    phaseWarnSlider.setValue  (settings.getPhaseWarnThreshold(), juce::dontSendNotification);

    hintDeadbandSlider.setValue(settings.getHintBandDeadbandDb(),juce::dontSendNotification);
    abCrossfadeSlider.setValue(settings.getAbCrossfadeMs(),      juce::dontSendNotification);
}

void SettingsModal::applyControlsToSettings()
{
    settings.setSpotifyTargetLufs  (static_cast<float> (spotifySlider.getValue()));
    settings.setAppleTargetLufs    (static_cast<float> (appleSlider.getValue()));
    settings.setTiktokTargetLufs   (static_cast<float> (tiktokSlider.getValue()));

    settings.setCrossovers (static_cast<float> (subHzSlider.getValue()),
                            static_cast<float> (lowMidHzSlider.getValue()),
                            static_cast<float> (highHzSlider.getValue()));

    settings.setClipCeilingDb      (static_cast<float> (clipCeilingSlider.getValue()));
    settings.setClipHoldSec        (static_cast<float> (clipHoldSlider.getValue()));
    settings.setPhaseWarnThreshold (static_cast<float> (phaseWarnSlider.getValue()));

    settings.setHintBandDeadbandDb (static_cast<float> (hintDeadbandSlider.getValue()));
    settings.setAbCrossfadeMs      (static_cast<float> (abCrossfadeSlider.getValue()));

    syncControlsFromSettings();
}

void SettingsModal::paint (juce::Graphics& g)
{
    // Dim backdrop
    g.fillAll (juce::Colours::black.withAlpha (0.72f));

    auto panel = getLocalBounds().reduced (36, 28).toFloat();
    g.setColour (juce::Colour (0xff121620));
    g.fillRoundedRectangle (panel, 12.0f);

    g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.55f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 12.0f, 1.2f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawFittedText ("User Settings (settings.xml)",
                      panel.toNearestInt().reduced (18, 12).removeFromTop (28),
                      juce::Justification::centredLeft, 1);

    const std::array<std::pair<juce::String, juce::Component*>, 11> rows {{
        { "Spotify Target",     &spotifySlider },
        { "Apple Music Target", &appleSlider },
        { "TikTok Target",      &tiktokSlider },
        { "Sub Crossover",      &subHzSlider },
        { "Low-Mid Crossover",  &lowMidHzSlider },
        { "High Crossover",     &highHzSlider },
        { "Clip Ceiling",       &clipCeilingSlider },
        { "Clip Hold Time",     &clipHoldSlider },
        { "Phase Warn Below",   &phaseWarnSlider },
        { "Hint Deadband",      &hintDeadbandSlider },
        { "A/B Crossfade",      &abCrossfadeSlider }
    }};

    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    for (const auto& [label, comp] : rows)
    {
        auto b = comp->getBounds();
        g.setColour (juce::Colour (0xffcbd5e1));
        g.drawFittedText (label, juce::Rectangle<int> (b.getX() - 165, b.getY(), 155, b.getHeight()),
                          juce::Justification::centredLeft, 1);
    }
}

void SettingsModal::resized()
{
    auto panel = getLocalBounds().reduced (36, 28);
    auto header = panel.removeFromTop (48).reduced (16, 10);
    closeButton.setBounds (header.removeFromRight (28));

    auto footer = panel.removeFromBottom (52).reduced (16, 10);
    applyButton.setBounds  (footer.removeFromRight (120));
    footer.removeFromRight (8);
    resetButton.setBounds  (footer.removeFromRight (126));
    footer.removeFromRight (8);
    reloadButton.setBounds (footer.removeFromRight (110));
    statusLabel.setBounds  (footer);

    auto body = panel.reduced (16, 8);
    const std::array<juce::Component*, 11> sliders {
        &spotifySlider, &appleSlider, &tiktokSlider,
        &subHzSlider, &lowMidHzSlider, &highHzSlider,
        &clipCeilingSlider, &clipHoldSlider, &phaseWarnSlider,
        &hintDeadbandSlider, &abCrossfadeSlider
    };

    const int rowH = juce::jmax (24, body.getHeight() / static_cast<int> (sliders.size()));
    const int labelColW = 168;

    for (size_t i = 0; i < sliders.size(); ++i)
    {
        auto row = body.removeFromTop (rowH).reduced (0, 2);
        row.removeFromLeft (labelColW);
        sliders[i]->setBounds (row);
    }
}