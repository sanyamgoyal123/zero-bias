#include "ui/PluginEditor.h"
#include "core/ParameterIDs.h"
#include <cmath>

namespace
{
    juce::String formatTime (double seconds)
    {
        const int total = juce::jmax (0, static_cast<int> (std::floor (seconds)));
        const int mins  = total / 60;
        const int secs  = total % 60;
        return juce::String::formatted ("%02d:%02d", mins, secs);
    }

    juce::String formatHz (float hz)
    {
        if (hz >= 1000.0f)
        {
            const float khz = hz / 1000.0f;
            return (std::abs (khz - std::round (khz)) < 0.05f)
                       ? juce::String (static_cast<int> (std::round (khz))) + " kHz"
                       : juce::String (khz, 1) + " kHz";
        }
        return juce::String (static_cast<int> (std::round (hz))) + " Hz";
    }
}

ZeroBiasAudioProcessorEditor::ZeroBiasAudioProcessorEditor (ZeroBiasAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&customLookAndFeel);

    hintsButton.setComponentID ("hints_btn");
    hintsButton.setTooltip ("View timestamped mix support hints");
    hintsButton.onClick = [this] { openHintsOverlay(); };
    addAndMakeVisible (hintsButton);

    blindButton.setComponentID ("blind_btn");
    blindButton.setTooltip ("Hide visuals and randomize A/B into neutral X/Y");
    blindButton.onClick = [this] { toggleBlindMode(); };
    addAndMakeVisible (blindButton);

    settingsButton.setComponentID ("settings_btn");
    settingsButton.setTooltip ("User Settings (settings.xml)");
    settingsButton.onClick = [this] { openSettingsModal(); };
    // hiding settings feature for now
    // addAndMakeVisible (settingsButton);

    addSlotButton.setComponentID ("add_slot_btn");
    addSlotButton.setTooltip ("Add Reference Track Slot (Max 4)");
    addSlotButton.onClick = [this]
    {
        audioProcessor.addSlot();
        updateWindowSize();
        updateLabels();
    };
    addAndMakeVisible (addSlotButton);

    for (int i = 0; i < ZeroBiasAudioProcessor::kNumSlots; ++i)
    {
        auto& pp = playPauseButtons[static_cast<size_t> (i)];
        pp.setComponentID ("play_pause_btn");
        pp.setTooltip ("Play / Pause Reference");
        pp.onClick = [this, i]
        {
            audioProcessor.selectSlot (i);
            audioProcessor.setRefPlaying (! audioProcessor.isRefPlaying());
            updateLabels();
        };
        addAndMakeVisible (pp);

        auto& rm = removeButtons[static_cast<size_t> (i)];
        rm.setComponentID ("remove_btn");
        rm.onClick = [this, i]
        {
            if (audioProcessor.isSlotLoaded (i))
                audioProcessor.clearReferenceFile (i);
            else if (audioProcessor.getVisibleSlots() > 1)
                audioProcessor.removeSlot (i);

            updateWindowSize();
            updateLabels();
        };
        addAndMakeVisible (rm);

        auto& lbl = fileLabels[static_cast<size_t> (i)];
        lbl.setColour (juce::Label::textColourId, juce::Colour (0xffb0b8c8));
        lbl.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (lbl);
    }

    abButton.setComponentID ("ab_switch");
    abButton.setClickingTogglesState (true);
    abButton.onClick = [this]
    {
        if (abButton.getToggleState())
            audioProcessor.setRefPlaying (true);
        updateLabels();
    };
    addAndMakeVisible (abButton);
    abAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, ParamIDs::listenB, abButton);

    autoMatchToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff22c55e));
    addAndMakeVisible (autoMatchToggle);
    autoMatchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, ParamIDs::autoMatch, autoMatchToggle);

    dawSyncToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff38bdf8));
    dawSyncToggle.onClick = [this] { updateLabels(); };
    addAndMakeVisible (dawSyncToggle);
    dawSyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, ParamIDs::dawSync, dawSyncToggle);
    
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = bandSoloButtons[static_cast<size_t> (i)];
        btn.setButtonText ("SOLO");
        btn.setComponentID ("band_solo_btn");
        btn.onClick = [this, i]
        {
            const int current = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::bandSolo)->load());
            const int next = (current == i + 1) ? 0 : (i + 1);
            if (auto* param = audioProcessor.apvts.getParameter (ParamIDs::bandSolo))
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (next)));
            syncMonitorButtonsFromParams();
            repaint();
        };
        addAndMakeVisible (btn);
    }

    const std::array<juce::String, 3> stereoNames { "STEREO", "MONO", "SIDE" };
    for (int i = 0; i < 3; ++i)
    {
        auto& btn = stereoButtons[static_cast<size_t> (i)];
        btn.setButtonText (stereoNames[static_cast<size_t> (i)]);
        btn.setComponentID ("monitor_pill_btn");
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.apvts.getParameter (ParamIDs::stereoMode))
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (i)));
            syncMonitorButtonsFromParams();
            repaint();
        };
        addAndMakeVisible (btn);
    }

    const std::array<juce::String, 4> speakerNames { "STUDIO", "PHONE", "LAPTOP", "CAR" };
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = speakerButtons[static_cast<size_t> (i)];
        btn.setButtonText (speakerNames[static_cast<size_t> (i)]);
        btn.setComponentID ("monitor_pill_btn");
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.apvts.getParameter (ParamIDs::speakerMode))
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (i)));
            syncMonitorButtonsFromParams();
            repaint();
        };
        addAndMakeVisible (btn);
    }

    const std::array<juce::String, 4> streamNames { "OFF", "SPOTIFY", "APPLE", "TIKTOK" };
    for (int i = 0; i < 4; ++i)
    {
        auto& btn = streamButtons[static_cast<size_t> (i)];
        btn.setButtonText (streamNames[static_cast<size_t> (i)]);
        btn.setComponentID ("monitor_pill_btn");
        btn.onClick = [this, i]
        {
            if (auto* param = audioProcessor.apvts.getParameter (ParamIDs::streamMode))
                param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (i)));
            syncMonitorButtonsFromParams();
            repaint();
        };
        addAndMakeVisible (btn);
    }

    resetMonitorButton.setComponentID ("reset_mon_btn");
    resetMonitorButton.setTooltip ("Reset Band Solo, Monitor Matrix, Speaker Emulation, and Streaming Preview");
    resetMonitorButton.onClick = [this]
    {
        for (const auto* id : { ParamIDs::bandSolo, ParamIDs::stereoMode, ParamIDs::speakerMode, ParamIDs::streamMode })
            if (auto* param = audioProcessor.apvts.getParameter (id))
                param->setValueNotifyingHost (0.0f);

        syncMonitorButtonsFromParams();
        repaint();
    };
    addAndMakeVisible (resetMonitorButton);

    refTrimSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    refTrimSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    refTrimSlider.setDoubleClickReturnValue (true, 0.0);
    refTrimSlider.setTooltip ("Manual Reference Trim (-12 to +12 dB, double-click to reset)");
    addAndMakeVisible (refTrimSlider);
    refTrimAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, ParamIDs::refTrim, refTrimSlider);

    syncMonitorButtonsFromParams();

    updateWindowSize();
    updateLabels();
    startTimerHz (30);
}

ZeroBiasAudioProcessorEditor::~ZeroBiasAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void ZeroBiasAudioProcessorEditor::openSettingsModal()
{
    if (settingsModal == nullptr)
    {
        settingsModal = std::make_unique<SettingsModal> (audioProcessor.getUserSettings());
        settingsModal->onSettingsChanged = [this]
        {
            audioProcessor.recomputeAllSlotMetrics();
            updateLabels();
            repaint();
        };
        settingsModal->onCloseRequested = [this]
        {
            if (settingsModal != nullptr)
                settingsModal->setVisible (false);
        };
        addAndMakeVisible (*settingsModal);
    }

    settingsModal->setBounds (getLocalBounds());
    settingsModal->setVisible (true);
    settingsModal->toFront (true);
}

void ZeroBiasAudioProcessorEditor::openHintsOverlay()
{
    if (hintsOverlay == nullptr)
    {
        hintsOverlay = std::make_unique<HintsOverlay> (audioProcessor.getHintTracker(),
                                                       audioProcessor.getUserSettings());
        hintsOverlay->onCloseRequested = [this]
        {
            if (hintsOverlay != nullptr)
                hintsOverlay->setVisible (false);
        };
        addAndMakeVisible (*hintsOverlay);
    }

    const int activeSlot = audioProcessor.getActiveSlot();
    const bool hasRef    = audioProcessor.hasReferenceLoaded();
    const bool hasLoop   = hasRef && (audioProcessor.getLoopEndNorm (activeSlot) > audioProcessor.getLoopStartNorm (activeSlot) + 0.005f);
    hintsOverlay->setReferenceContext (hasRef, audioProcessor.getLoadedFileName (activeSlot), hasLoop);
    hintsOverlay->refresh();
    hintsOverlay->setBounds (getLocalBounds());
    hintsOverlay->setVisible (true);
    hintsOverlay->toFront (true);
}

void ZeroBiasAudioProcessorEditor::toggleBlindMode()
{
    if (! isBlindMode)
    {
        if (! audioProcessor.hasReferenceLoaded())
            return;

        isBlindMode  = true;
        blindSwapped = juce::Random::getSystemRandom().nextBool();
        revealBannerText.clear();
        revealBannerTicks = 0;

        blindButton.setButtonText ("REVEAL");
        blindButton.setToggleState (true, juce::dontSendNotification);
        abButton.getProperties().set ("blindMode", true);
        abButton.getProperties().set ("blindSwapped", blindSwapped);

        audioProcessor.setRefPlaying (true);
    }
    else
    {
        isBlindMode = false;
        blindButton.setButtonText ("BLIND");
        blindButton.setToggleState (false, juce::dontSendNotification);
        abButton.getProperties().set ("blindMode", false);

        revealBannerText  = blindSwapped ? "REVEAL:  X = Reference  |  Y = My Mix"
                                         : "REVEAL:  X = My Mix  |  Y = Reference";
        revealBannerTicks = 120; // ~4 seconds at 30 Hz
    }

    updateLabels();
    repaint();
}

void ZeroBiasAudioProcessorEditor::updateWindowSize()
{
    const int desiredHeight = getCardsBottomY() + 512;
    if (getWidth() != kWidth || getHeight() != desiredHeight)
        setSize (kWidth, desiredHeight);
}

juce::Rectangle<int> ZeroBiasAudioProcessorEditor::getSlotBounds (int slotIndex) const
{
    int y = kCardsTopY;
    for (int i = 0; i < slotIndex; ++i)
        y += getSlotHeight (i) + kCardGap;
    return { 24, y, getWidth() - 48, getSlotHeight (slotIndex) };
}
int ZeroBiasAudioProcessorEditor::getSlotIndexAt (juce::Point<int> pt) const
{
    const int vis = audioProcessor.getVisibleSlots();
    for (int i = 0; i < vis; ++i)
        if (getSlotBounds (i).contains (pt))
            return i;
    return -1;
}

void ZeroBiasAudioProcessorEditor::timerCallback()
{
    if (isBlindMode && ! audioProcessor.hasReferenceLoaded())
        toggleBlindMode();

    if (revealBannerTicks > 0 && --revealBannerTicks == 0)
        revealBannerText.clear();
    
    const int ver = audioProcessor.getTrackVersion();
    if (ver != lastTrackVersion)
    {
        lastTrackVersion = ver;
        for (int i = 0; i < ZeroBiasAudioProcessor::kNumSlots; ++i)
            cachedPeaks[static_cast<size_t> (i)] = audioProcessor.getWaveformPeaks (i);

        updateWindowSize();
        updateLabels();
        if (hintsOverlay != nullptr && hintsOverlay->isVisible())
        {
            const int activeSlot = audioProcessor.getActiveSlot();
            const bool hasRef    = audioProcessor.hasReferenceLoaded();
            const bool hasLoop   = hasRef && (audioProcessor.getLoopEndNorm (activeSlot) > audioProcessor.getLoopStartNorm (activeSlot) + 0.005f);
            hintsOverlay->setReferenceContext (hasRef, audioProcessor.getLoadedFileName (activeSlot), hasLoop);
        }
    }

    const int hVer = audioProcessor.getHintTracker().getVersion();
    if (hVer != lastHintVersion)
    {
        lastHintVersion = hVer;
        const int issueCount = audioProcessor.getHintTracker().getActiveIssueCount (
            audioProcessor.getUserSettings().getHintBandDeadbandDb());
        hintsButton.setButtonText (issueCount > 0 ? ("HINTS (" + juce::String (issueCount) + ")") : "HINTS");
        hintsButton.setToggleState (issueCount > 0, juce::dontSendNotification);

        if (hintsOverlay != nullptr && hintsOverlay->isVisible())
        {
            const int activeSlot = audioProcessor.getActiveSlot();
            const bool hasRef    = audioProcessor.hasReferenceLoaded();
            const bool hasLoop   = hasRef && (audioProcessor.getLoopEndNorm (activeSlot) > audioProcessor.getLoopStartNorm (activeSlot) + 0.005f);
            hintsOverlay->setReferenceContext (hasRef, audioProcessor.getLoadedFileName (activeSlot), hasLoop);
            hintsOverlay->refresh();
        }
    }
    
    syncMonitorButtonsFromParams();
    repaint();
}

void ZeroBiasAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient bgGrad (juce::Colour (0xff171b26),
                                 static_cast<float> (getWidth()) * 0.5f, 0.0f,
                                 juce::Colour (0xff0b0d13),
                                 static_cast<float> (getWidth()) * 0.5f, static_cast<float> (getHeight()),
                                 true);
    g.setGradientFill (bgGrad);
    g.fillAll();

    drawHeader (g);

    const int vis = audioProcessor.getVisibleSlots();
    const int activeSlot = audioProcessor.getActiveSlot();
    for (int s = 0; s < vis; ++s)
        drawSlotCard (g, s, s == activeSlot);

    drawTelemetryCard (g);
    drawBandSoloSection (g);
    drawMonitorStrip (g);
}

void ZeroBiasAudioProcessorEditor::drawHeader (juce::Graphics& g)
{
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawFittedText ("ZeroBias", juce::Rectangle<int> (24, 14, 110, 30),
                      juce::Justification::centredLeft, 1);

    auto badge = juce::Rectangle<float> (120.0f, 20.0f, 42.0f, 18.0f);
    g.setColour (juce::Colour (0xff1e2433));
    g.fillRoundedRectangle (badge, 4.0f);
    g.setColour (juce::Colour (0xff64748b));
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawFittedText ("v2.0.0", badge.toNearestInt(), juce::Justification::centred, 1);

    if (revealBannerText.isNotEmpty())
    {
        auto banner = juce::Rectangle<float> (170.0f, 16.0f, 232.0f, 24.0f);
        g.setColour (juce::Colour (0xff4f46e5).withAlpha (0.22f));
        g.fillRoundedRectangle (banner, 6.0f);
        g.setColour (juce::Colour (0xff818cf8).withAlpha (0.85f));
        g.drawRoundedRectangle (banner.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawFittedText (revealBannerText, banner.toNearestInt(), juce::Justification::centred, 1);
    }
}

void ZeroBiasAudioProcessorEditor::drawSlotCard (juce::Graphics& g, int s, bool isActive)
{
    auto dropArea = getSlotBounds (s);
    const bool isLoaded  = ! cachedPeaks[static_cast<size_t> (s)].empty();
    const bool isHovered = (s == hoveredDropSlot);

    g.setColour (juce::Colour (0xff11141d));
    g.fillRoundedRectangle (dropArea.toFloat(), 10.0f);

    if (isHovered || (isActive && isLoaded))
    {
        g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.20f));
        g.drawRoundedRectangle (dropArea.toFloat().expanded (1.5f), 11.5f, 3.0f);

        g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.95f));
        g.drawRoundedRectangle (dropArea.toFloat().reduced (0.5f), 10.0f, 1.8f);

        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawLine (static_cast<float> (dropArea.getX() + 14),
                    static_cast<float> (dropArea.getY()) + 1.0f,
                    static_cast<float> (dropArea.getRight() - 14),
                    static_cast<float> (dropArea.getY()) + 1.0f, 1.0f);
    }
    else
    {
        g.setColour (juce::Colours::white.withAlpha (isActive ? 0.16f : 0.07f));
        g.drawRoundedRectangle (dropArea.toFloat().reduced (0.5f), 10.0f, 1.0f);
    }

    if (isBlindMode)
    {
        g.setColour (juce::Colour (0xff818cf8).withAlpha (isActive ? 0.85f : 0.35f));
        g.setFont (juce::FontOptions (isActive ? 13.0f : 11.0f, juce::Font::bold));
        g.drawFittedText (isActive ? "BLIND MODE ACTIVE  -  TRUST YOUR EARS" : "HIDDEN",
                          dropArea, juce::Justification::centred, 1);
        return;
    }

    if (! isLoaded || ! isActive)
        return;

    const auto& peaks = cachedPeaks[static_cast<size_t> (s)];
    const float progress = audioProcessor.getPlayheadProgress (s);
    const double totalSec = audioProcessor.getTrackDurationSeconds (s);

    g.setColour (juce::Colour (0xff7c8598));
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::plain));
    const juce::String timeStr = formatTime (progress * totalSec) + " / " + formatTime (totalSec);
    const int rightPad = playPauseButtons[static_cast<size_t> (s)].isVisible() ? 52 : 28;
    g.drawFittedText (timeStr,
                      dropArea.reduced (12, 5).withTrimmedRight (rightPad).removeFromTop (18),
                      juce::Justification::centredRight, 1);

    auto waveArea = dropArea.withTrimmedTop (24).reduced (10, 6);
    const float barW = static_cast<float> (waveArea.getWidth()) / static_cast<float> (peaks.size());
    const float midY = static_cast<float> (waveArea.getCentreY());
    const float maxH = static_cast<float> (waveArea.getHeight()) * 0.46f;

    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine (static_cast<int> (midY),
                          static_cast<float> (waveArea.getX()),
                          static_cast<float> (waveArea.getRight()));

    juce::ColourGradient activeGrad (juce::Colour (isActive ? 0xfffb7185 : 0xff64748b), 0.0f, midY - maxH,
                                     juce::Colour (isActive ? 0xffe11d48 : 0xff475569), 0.0f, midY + maxH, false);

    for (size_t i = 0; i < peaks.size(); ++i)
    {
        const float normX = static_cast<float> (i) / static_cast<float> (peaks.size());
        const float x = static_cast<float> (waveArea.getX()) + static_cast<float> (i) * barW;
        const float h = juce::jmax (1.5f, peaks[i] * maxH);

        if (normX <= progress)
            g.setGradientFill (activeGrad);
        else
            g.setColour (juce::Colour (0xff2e3546));

        g.fillRect (x, midY - h, juce::jmax (1.0f, barW - 0.6f), h * 2.0f);
    }

    const float loopS = audioProcessor.getLoopStartNorm (s);
    const float loopE = audioProcessor.getLoopEndNorm (s);
    if (loopE > loopS + 0.005f)
    {
        const float lx1 = static_cast<float> (waveArea.getX()) + loopS * static_cast<float> (waveArea.getWidth());
        const float lx2 = static_cast<float> (waveArea.getX()) + loopE * static_cast<float> (waveArea.getWidth());
        auto loopRect = juce::Rectangle<float> (lx1, static_cast<float> (waveArea.getY()),
                                                lx2 - lx1, static_cast<float> (waveArea.getHeight()));

        g.setColour (juce::Colour (0xff38bdf8).withAlpha (isActive ? 0.16f : 0.08f));
        g.fillRect (loopRect);
        g.setColour (juce::Colour (0xff38bdf8).withAlpha (isActive ? 0.85f : 0.40f));
        g.drawLine (lx1, loopRect.getY(), lx1, loopRect.getBottom(), 1.8f);
        g.drawLine (lx2, loopRect.getY(), lx2, loopRect.getBottom(), 1.8f);
    }

    const float playheadX = static_cast<float> (waveArea.getX()) + progress * static_cast<float> (waveArea.getWidth());
    if (isActive)
    {
        g.setColour (juce::Colour (0xfff43f5e).withAlpha (0.35f));
        g.drawLine (playheadX, static_cast<float> (waveArea.getY()),
                    playheadX, static_cast<float> (waveArea.getBottom()), 5.0f);
    }
    g.setColour (isActive ? juce::Colours::white : juce::Colours::white.withAlpha (0.45f));
    g.drawLine (playheadX, static_cast<float> (waveArea.getY()),
                playheadX, static_cast<float> (waveArea.getBottom()), 1.8f);
}
void ZeroBiasAudioProcessorEditor::drawTelemetryCard (juce::Graphics& g)
{
    const int cardsBottom = getCardsBottomY();
    auto meterBox = juce::Rectangle<int> (24, cardsBottom + 14, getWidth() - 48, 76);

    g.setColour (juce::Colour (0xff131722));
    g.fillRoundedRectangle (meterBox.toFloat(), 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (meterBox.toFloat().reduced (0.5f), 10.0f, 1.0f);

    const float mixLufs = isBlindMode ? -70.0f : audioProcessor.getMixLufs();
    const float refLufs = isBlindMode ? -70.0f : audioProcessor.getRefLufs();
    const float matchDb = isBlindMode ? 0.0f   : audioProcessor.getAppliedMatchDb();
    const bool hasRef   = ! isBlindMode && audioProcessor.hasReferenceLoaded();

    auto formatLufs = [] (float v) { return (v <= -65.0f) ? "--.-" : juce::String (v, 1); };
    auto lufsToNorm = [] (float v) { return juce::jlimit (0.0f, 1.0f, (v + 42.0f) / 42.0f); };

    const int colW = meterBox.getWidth() / 3;
    auto col1 = meterBox.removeFromLeft (colW);
    auto col2 = meterBox.removeFromLeft (colW);
    auto col3 = meterBox;

    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawVerticalLine (col1.getRight(), static_cast<float> (col1.getY() + 12), static_cast<float> (col1.getBottom() - 12));
    g.drawVerticalLine (col2.getRight(), static_cast<float> (col2.getY() + 12), static_cast<float> (col2.getBottom() - 12));

    auto col1Header = col1.removeFromTop (24).reduced (10, 0);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.setColour (juce::Colour (0xff6b7280));
    g.drawFittedText ("MY MIX (LUFS)", col1Header, juce::Justification::bottomLeft, 1);

    const float mixPeakDb = isBlindMode ? -70.0f : audioProcessor.getMixPeakDb();
    const bool isClipping = ! isBlindMode && audioProcessor.isMixClipping();

    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::bold));
    g.setColour (isClipping ? juce::Colour (0xfff43f5e) : juce::Colour (0xff94a3b8));
    const juce::String peakStr = (mixPeakDb <= -65.0f) ? "PK --"
                                 : (isClipping ? "CLIP" : "PK " + juce::String (mixPeakDb, 1));
    g.drawFittedText (peakStr, col1Header, juce::Justification::bottomRight, 1);

    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.setColour (juce::Colour (0xff6b7280));
    g.drawFittedText ("REFERENCE (LUFS)", col2.removeFromTop (24), juce::Justification::centredBottom, 1);
    g.drawFittedText ("AUTO OFFSET",      col3.removeFromTop (24), juce::Justification::centredBottom, 1);

    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 20.0f, juce::Font::bold));

    g.setColour (juce::Colour (0xff60a5fa));
    g.drawFittedText (formatLufs (mixLufs), col1.removeFromTop (28), juce::Justification::centred, 1);

    g.setColour (juce::Colour (0xfff43f5e));
    g.drawFittedText (hasRef ? formatLufs (refLufs) : "--.-", col2.removeFromTop (28), juce::Justification::centred, 1);

    g.setColour (autoMatchToggle.getToggleState() ? juce::Colour (0xff22c55e) : juce::Colour (0xff6b7280));
    const juce::String offsetText = (std::abs (matchDb) < 0.05f ? "0.0 dB"
                                     : (matchDb > 0.0f ? "+" : "") + juce::String (matchDb, 1) + " dB");
    g.drawFittedText (hasRef ? offsetText : "0.0 dB", col3.removeFromTop (28), juce::Justification::centred, 1);

    auto drawMiniBar = [&g] (juce::Rectangle<int> area, float norm, juce::Colour col)
    {
        auto bar = area.reduced (26, 8).withHeight (4).toFloat();
        g.setColour (juce::Colour (0xff222836));
        g.fillRoundedRectangle (bar, 2.0f);
        if (norm > 0.01f)
        {
            g.setColour (col);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * norm), 2.0f);
        }
    };

    drawMiniBar (col1, lufsToNorm (mixLufs), juce::Colour (0xff3b82f6));
    drawMiniBar (col2, hasRef ? lufsToNorm (refLufs) : 0.0f, juce::Colour (0xfff43f5e));
}

void ZeroBiasAudioProcessorEditor::syncMonitorButtonsFromParams()
{
    const int bandSolo    = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::bandSolo)->load());
    const int stereoMode  = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::stereoMode)->load());
    const int speakerMode = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::speakerMode)->load());

    for (int i = 0; i < 4; ++i)
        bandSoloButtons[static_cast<size_t> (i)].setToggleState (bandSolo == i + 1, juce::dontSendNotification);

    for (int i = 0; i < 3; ++i)
        stereoButtons[static_cast<size_t> (i)].setToggleState (stereoMode == i, juce::dontSendNotification);

    for (int i = 0; i < 4; ++i)
        speakerButtons[static_cast<size_t> (i)].setToggleState (speakerMode == i, juce::dontSendNotification);
    
    const int streamMode  = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::streamMode)->load());
    for (int i = 0; i < 4; ++i)
        streamButtons[static_cast<size_t> (i)].setToggleState (streamMode == i, juce::dontSendNotification);

    const bool anyFilterActive = (bandSolo != 0 || stereoMode != 0 || speakerMode != 0 || streamMode != 0);
    resetMonitorButton.setVisible (anyFilterActive);
}

void ZeroBiasAudioProcessorEditor::drawBandSoloSection (juce::Graphics& g)
{
    const int cardsBottom = getCardsBottomY();
    auto box = juce::Rectangle<int> (24, cardsBottom + 102, getWidth() - 48, 284);

    g.setColour (juce::Colour (0xff131722));
    g.fillRoundedRectangle (box.toFloat(), 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 10.0f, 1.0f);

    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.setColour (juce::Colour (0xff6b7280));
    g.drawFittedText ("BAND SOLO & DELTA BALANCE",
                      box.reduced (14, 8).removeFromTop (16),
                      juce::Justification::centredLeft, 1);

    const std::array<juce::String, 4> titles { "SUB", "LOW-MID", "MID", "HIGH" };

    const auto& cfg = audioProcessor.getUserSettings();
    const juce::String sSub = formatHz (cfg.getCrossoverSubHz());
    const juce::String sLm  = formatHz (cfg.getCrossoverLowMidHz());
    const juce::String sHi  = formatHz (cfg.getCrossoverHighHz());
    const std::array<juce::String, 4> ranges {
        "< " + sSub, sSub + " - " + sLm, sLm + " - " + sHi, "> " + sHi
    };

    const int activeBand = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::bandSolo)->load());
    const bool hasRef    = ! isBlindMode && audioProcessor.hasReferenceLoaded();

    auto inner = box.withHeight (146).reduced (12, 10).withTrimmedTop (22);
    const int gap = 10;
    const int cardW = (inner.getWidth() - gap * 3) / 4;

    for (int i = 0; i < 4; ++i)
    {
        auto card = juce::Rectangle<int> (inner.getX() + i * (cardW + gap), inner.getY(), cardW, inner.getHeight());
        const bool isSoloed = (activeBand == i + 1);

        g.setColour (isSoloed ? juce::Colour (0xff122030) : juce::Colour (0xff0f131c));
        g.fillRoundedRectangle (card.toFloat(), 8.0f);

        if (isSoloed)
        {
            g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.20f));
            g.drawRoundedRectangle (card.toFloat().expanded (1.2f), 9.0f, 2.5f);
            g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.95f));
            g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 8.0f, 1.5f);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 8.0f, 1.0f);
        }

        // Band Title & Range
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.setColour (isSoloed ? juce::Colour (0xff38bdf8) : juce::Colours::white);
        g.drawFittedText (titles[static_cast<size_t> (i)],
                          card.withTrimmedTop (8).removeFromTop (16),
                          juce::Justification::centred, 1);

        g.setFont (juce::FontOptions (10.0f, juce::Font::plain));
        g.setColour (juce::Colour (0xff64748b));
        g.drawFittedText (ranges[static_cast<size_t> (i)],
                          card.withTrimmedTop (23).removeFromTop (14),
                          juce::Justification::centred, 1);

        // Center-zero Delta Bar (+/- 12 dB)
        const float delta = hasRef ? audioProcessor.getBandDeltaDb (i) : 0.0f;
        const float norm  = juce::jlimit (-1.0f, 1.0f, delta / 12.0f);

        auto barTrack = juce::Rectangle<float> (static_cast<float> (card.getX() + 14),
                                                static_cast<float> (card.getY() + 44),
                                                static_cast<float> (card.getWidth() - 28), 5.0f);
        g.setColour (juce::Colour (0xff222836));
        g.fillRoundedRectangle (barTrack, 2.5f);

        const float centerX = barTrack.getCentreX();
        if (std::abs (norm) > 0.02f)
        {
            const float halfW = barTrack.getWidth() * 0.5f;
            const float fillW = std::abs (norm) * halfW;
            const float fillX = (norm >= 0.0f) ? centerX : (centerX - fillW);
            g.setColour (juce::Colour (0xff38bdf8));
            g.fillRoundedRectangle (fillX, barTrack.getY(), fillW, barTrack.getHeight(), 2.5f);
        }

        // Center tick mark
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawLine (centerX, barTrack.getY() - 2.0f, centerX, barTrack.getBottom() + 2.0f, 1.2f);

        // Numeric Delta dB
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::bold));
        g.setColour (isSoloed ? juce::Colour (0xff38bdf8) : juce::Colour (0xffcbd5e1));
        const juce::String deltaStr = ! hasRef ? "--.- dB"
                                      : (std::abs (delta) < 0.05f ? "0.0 dB"
                                      : (delta > 0.0f ? "+" : "") + juce::String (delta, 1) + " dB");
        g.drawFittedText (deltaStr,
                          card.withTrimmedTop (54).removeFromTop (18),
                          juce::Justification::centred, 1);
    }
}

void ZeroBiasAudioProcessorEditor::drawMonitorStrip (juce::Graphics& g)
{
    const int cardsBottom = getCardsBottomY();
    auto box = juce::Rectangle<int> (24, cardsBottom + 254, getWidth() - 48, 74);

    // Subtle horizontal divider inside the unified Monitoring card
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (box.getY(),
                          static_cast<float> (box.getX() + 12),
                          static_cast<float> (box.getRight() - 12));

    const int splitX = box.getX() + 236;
    g.drawVerticalLine (splitX,
                        static_cast<float> (box.getY() + 12),
                        static_cast<float> (box.getBottom() - 12));

    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.setColour (juce::Colour (0xff6b7280));
    g.drawFittedText ("MONITOR MATRIX",
                      juce::Rectangle<int> (box.getX() + 12, box.getY() + 10, 200, 14),
                      juce::Justification::centredLeft, 1);
    g.drawFittedText ("SPEAKER EMULATION",
                      juce::Rectangle<int> (splitX + 12, box.getY() + 10, 220, 14),
                      juce::Justification::centredLeft, 1);

    // Phase Correlation bar (-1.0 to +1.0)
    const float corr = isBlindMode ? 0.0f : audioProcessor.getPhaseCorrelation();
    const float corrNorm = juce::jlimit (0.0f, 1.0f, (corr + 1.0f) * 0.5f);
    auto corrTrack = juce::Rectangle<float> (static_cast<float> (box.getX() + 132),
                                             static_cast<float> (box.getY() + 14), 92.0f, 6.0f);
    g.setColour (juce::Colour (0xff222836));
    g.fillRoundedRectangle (corrTrack, 3.0f);

    const float phaseWarn = audioProcessor.getUserSettings().getPhaseWarnThreshold();
    const auto corrCol = (corr < phaseWarn) ? juce::Colour (0xfff43f5e)
                       : (corr < 0.20f)     ? juce::Colour (0xfff59e0b)
                                            : juce::Colour (0xff22c55e);
    const float corrCenterX = corrTrack.getCentreX();
    const float corrDotX = corrTrack.getX() + corrNorm * corrTrack.getWidth();
    const float fillX = std::min (corrCenterX, corrDotX);
    const float fillW = std::abs (corrDotX - corrCenterX);
    if (fillW > 1.0f)
    {
        g.setColour (corrCol);
        g.fillRoundedRectangle (fillX, corrTrack.getY(), fillW, corrTrack.getHeight(), 3.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawLine (corrCenterX, corrTrack.getY() - 1.5f, corrCenterX, corrTrack.getBottom() + 1.5f, 1.0f);

    // Streaming Penalty Preview row
    auto streamRow = juce::Rectangle<int> (24, cardsBottom + 328, getWidth() - 48, 56);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (streamRow.getY(),
                          static_cast<float> (streamRow.getX() + 12),
                          static_cast<float> (streamRow.getRight() - 12));

    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.setColour (juce::Colour (0xff6b7280));
    g.drawFittedText ("STREAMING PENALTY PREVIEW",
                      juce::Rectangle<int> (streamRow.getX() + 12, streamRow.getY() + 8, 220, 14),
                      juce::Justification::centredLeft, 1);

    const int streamMode = static_cast<int> (audioProcessor.apvts.getRawParameterValue (ParamIDs::streamMode)->load());
    const float penaltyDb = isBlindMode ? 0.0f : audioProcessor.getStreamPenaltyDb();

    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::bold));
    if (isBlindMode || streamMode == 0)
    {
        g.setColour (juce::Colour (0xff64748b));
        g.drawFittedText (isBlindMode ? "MASKED" : "BYPASSED",
                          juce::Rectangle<int> (streamRow.getRight() - 180, streamRow.getY() + 26, 168, 24),
                          juce::Justification::centredRight, 1);
    }
    else
    {
        const bool hasPenalty = (penaltyDb <= -0.1f);
        g.setColour (hasPenalty ? juce::Colour (0xfff59e0b) : juce::Colour (0xff22c55e));
        const juce::String penStr = hasPenalty
            ? ("PENALTY  " + juce::String (penaltyDb, 1) + " dB")
            : "0.0 dB  (NO PENALTY)";
        g.drawFittedText (penStr,
                          juce::Rectangle<int> (streamRow.getRight() - 190, streamRow.getY() + 26, 178, 24),
                          juce::Justification::centredRight, 1);
    }

    // Reference Trim label & live dB readout in toggle row
    const float trimDb = audioProcessor.apvts.getRawParameterValue (ParamIDs::refTrim)->load();
    auto trimArea = juce::Rectangle<int> (174, cardsBottom + 396, 272, 24);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.setColour (juce::Colour (0xff9aa3b2));
    g.drawFittedText ("REF TRIM", trimArea.removeFromLeft (60), juce::Justification::centredRight, 1);

    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::bold));
    g.setColour (std::abs (trimDb) > 0.05f ? juce::Colour (0xff38bdf8) : juce::Colour (0xff6b7280));
    const juce::String trimStr = (std::abs (trimDb) < 0.05f ? "0.0 dB"
                                  : (trimDb > 0.0f ? "+" : "") + juce::String (trimDb, 1) + " dB");
    g.drawFittedText (trimStr, trimArea.removeFromRight (56), juce::Justification::centredLeft, 1);
}

bool ZeroBiasAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".mp3")
            || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".aiff")
            || f.endsWithIgnoreCase (".m4a"))
            return true;
    return false;
}

void ZeroBiasAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int x, int y)
{
    hoveredDropSlot = getSlotIndexAt ({ x, y });
    repaint();
}

void ZeroBiasAudioProcessorEditor::fileDragMove (const juce::StringArray&, int x, int y)
{
    const int idx = getSlotIndexAt ({ x, y });
    if (idx != hoveredDropSlot)
    {
        hoveredDropSlot = idx;
        repaint();
    }
}

void ZeroBiasAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    hoveredDropSlot = -1;
    repaint();
}

void ZeroBiasAudioProcessorEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    hoveredDropSlot = -1;
    if (! files.isEmpty())
    {
        int targetSlot = getSlotIndexAt ({ x, y });
        if (targetSlot < 0)
            targetSlot = audioProcessor.getActiveSlot();

        audioProcessor.loadReferenceFile (targetSlot, juce::File (files[0]));
        updateLabels();
    }
    repaint();
}

void ZeroBiasAudioProcessorEditor::openFileChooserForSlot (int slotIndex)
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Select a Reference Track", juce::File{}, "*.wav;*.mp3;*.flac;*.aiff;*.m4a");

    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (flags, [this, slotIndex] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file.existsAsFile())
        {
            audioProcessor.loadReferenceFile (slotIndex, file);
            updateLabels();
        }
    });
}

void ZeroBiasAudioProcessorEditor::resized()
{
    addSlotButton.setBounds (getWidth() - 52, 15, 28, 26);
    settingsButton.setBounds (getWidth() - 86, 15, 28, 26);
    blindButton.setBounds (getWidth() - 126, 15, 68, 26);
    hintsButton.setBounds (getWidth() - 212, 15, 80, 26);

    const int vis = audioProcessor.getVisibleSlots();
    for (int i = 0; i < ZeroBiasAudioProcessor::kNumSlots; ++i)
    {
        const bool show = (i < vis);
        if (! show)
        {
            playPauseButtons[static_cast<size_t> (i)].setVisible (false);
            removeButtons[static_cast<size_t> (i)].setVisible (false);
            fileLabels[static_cast<size_t> (i)].setVisible (false);
            continue;
        }

        const bool isActive = (i == audioProcessor.getActiveSlot());
        auto dropArea = getSlotBounds (i);
        auto topBar = isActive ? dropArea.reduced (8, 5).removeFromTop (20)
                               : dropArea.reduced (8, 8);

        removeButtons[static_cast<size_t> (i)].setBounds (topBar.removeFromRight (20));
        topBar.removeFromRight (4);
        playPauseButtons[static_cast<size_t> (i)].setBounds (topBar.removeFromRight (20));

        const bool isLoaded = audioProcessor.isSlotLoaded (i);
        fileLabels[static_cast<size_t> (i)].setVisible (! isBlindMode);
        fileLabels[static_cast<size_t> (i)].setBounds (
            isActive ? (isLoaded ? dropArea.reduced (12, 5).withTrimmedRight (145)
                                 : dropArea.reduced (12, 5))
                     : dropArea.reduced (12, 4).withTrimmedRight (36));
    }

    const int cardsBottom = getCardsBottomY();

    // 1. Band Solo buttons inside the 4 cards + Reset Monitor button
    auto bandBox   = juce::Rectangle<int> (24, cardsBottom + 102, getWidth() - 48, 146);
    resetMonitorButton.setBounds (bandBox.getRight() - 88, bandBox.getY() + 6, 76, 18);

    auto bandInner = bandBox.reduced (12, 10).withTrimmedTop (22);
    const int bandGap = 10;
    const int bandW   = (bandInner.getWidth() - bandGap * 3) / 4;
    for (int i = 0; i < 4; ++i)
    {
        auto card = juce::Rectangle<int> (bandInner.getX() + i * (bandW + bandGap),
                                          bandInner.getY(), bandW, bandInner.getHeight());
        bandSoloButtons[static_cast<size_t> (i)].setBounds (card.reduced (10, 8).removeFromBottom (24));
    }

    // 2. Monitor Matrix & Speaker Emulation pills
    auto monBox = juce::Rectangle<int> (24, cardsBottom + 260, getWidth() - 48, 68);
    const int splitX = monBox.getX() + 236;
    const int pillY  = monBox.getY() + 28;
    const int pillH  = 28;

    const int stereoW = 68;
    for (int i = 0; i < 3; ++i)
        stereoButtons[static_cast<size_t> (i)].setBounds (monBox.getX() + 12 + i * (stereoW + 6), pillY, stereoW, pillH);

    const int spkW = 73;
    for (int i = 0; i < 4; ++i)
        speakerButtons[static_cast<size_t> (i)].setBounds (splitX + 12 + i * (spkW + 6), pillY, spkW, pillH);
    
    // 2b. Streaming Penalty Preview pills
    auto streamBox = juce::Rectangle<int> (24, cardsBottom + 328, getWidth() - 48, 56);
    const int streamW = 76;
    for (int i = 0; i < 4; ++i)
        streamButtons[static_cast<size_t> (i)].setBounds (streamBox.getX() + 12 + i * (streamW + 6),
                                                          streamBox.getY() + 24, streamW, 26);

    // 3. Bottom Toggles, Ref Trim & A/B Switch
    auto toggleRow = juce::Rectangle<int> (24, cardsBottom + 396, getWidth() - 48, 24);
    autoMatchToggle.setBounds (toggleRow.removeFromLeft (140));
    dawSyncToggle.setBounds (toggleRow.removeFromRight (136));
    refTrimSlider.setBounds (240, cardsBottom + 396, 144, 24);

    abButton.setBounds (24, cardsBottom + 434, getWidth() - 48, 56);

    if (settingsModal != nullptr)
        settingsModal->setBounds (getLocalBounds());
    
    if (hintsOverlay != nullptr)
        hintsOverlay->setBounds (getLocalBounds());
}

void ZeroBiasAudioProcessorEditor::updateLabels()
{
    const int vis = audioProcessor.getVisibleSlots();
    const int activeSlot = audioProcessor.getActiveSlot();
    const bool activeHasTrack = audioProcessor.hasReferenceLoaded();
    const bool isSynced = dawSyncToggle.getToggleState();
    const bool isB = abButton.getToggleState();

    addSlotButton.setVisible (! isBlindMode && vis < ZeroBiasAudioProcessor::kNumSlots);
    hintsButton.setVisible (! isBlindMode);
    blindButton.setEnabled (activeHasTrack || isBlindMode);
    abButton.setEnabled (activeHasTrack);

    for (int i = 0; i < ZeroBiasAudioProcessor::kNumSlots; ++i)
    {
        if (i >= vis)
            continue;

        const bool isLoaded = audioProcessor.isSlotLoaded (i);
        const bool isActive = (i == activeSlot);

        auto& rm = removeButtons[static_cast<size_t> (i)];
        rm.setVisible (! isBlindMode && (isLoaded || vis > 1));
        rm.setTooltip (isLoaded ? "Remove Reference Track" : "Remove Slot");

        auto& pp = playPauseButtons[static_cast<size_t> (i)];
        pp.setVisible (! isBlindMode && isLoaded && isActive && ! isSynced && isB);
        pp.setToggleState (audioProcessor.isRefPlaying(), juce::dontSendNotification);

        auto& lbl = fileLabels[static_cast<size_t> (i)];
        lbl.setVisible (! isBlindMode);
        if (isLoaded)
        {
            lbl.setJustificationType (isActive ? juce::Justification::topLeft
                                               : juce::Justification::centredLeft);
            lbl.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            lbl.setText (audioProcessor.getLoadedFileName (i), juce::dontSendNotification);
        }
        else
        {
            lbl.setJustificationType (juce::Justification::centred);
            lbl.setFont (juce::FontOptions (isActive ? 14.0f : 12.0f));
            lbl.setText ("Click or drop WAV / MP3 / FLAC reference track here", juce::dontSendNotification);
        }
    }

    resized();
}

float ZeroBiasAudioProcessorEditor::xToNorm (int slotIndex, int mouseX) const
{
    auto waveArea = getSlotBounds (slotIndex).withTrimmedTop (24).reduced (10, 6);
    return juce::jlimit (0.0f, 1.0f,
        static_cast<float> (mouseX - waveArea.getX()) / static_cast<float> (waveArea.getWidth()));
}

void ZeroBiasAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    if (isBlindMode)
        return;
    
    const int idx = getSlotIndexAt (e.getPosition());
    if (idx < 0)
        return;

    audioProcessor.selectSlot (idx);
    updateLabels();

    if (! audioProcessor.isSlotLoaded (idx))
    {
        openFileChooserForSlot (idx);
        return;
    }

    dragSlotIndex = idx;
    dragStartX = e.x;
    audioProcessor.seekToNormalizedPosition (xToNorm (idx, e.x));
}

void ZeroBiasAudioProcessorEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (isBlindMode)
        return;
    
    if (dragSlotIndex < 0 || ! audioProcessor.isSlotLoaded (dragSlotIndex))
        return;

    if (! getSlotBounds (dragSlotIndex).contains (e.getPosition()))
        return;

    if (std::abs (e.x - dragStartX) > 8)
    {
        isDraggingLoop = true;
        audioProcessor.setLoopRegion (xToNorm (dragSlotIndex, dragStartX),
                                      xToNorm (dragSlotIndex, e.x),
                                      false);
    }
    else
    {
        audioProcessor.seekToNormalizedPosition (xToNorm (dragSlotIndex, e.x));
    }
}

void ZeroBiasAudioProcessorEditor::mouseUp (const juce::MouseEvent&)
{
    if (isDraggingLoop && dragSlotIndex >= 0)
        audioProcessor.recomputeSlotMetrics (dragSlotIndex);

    isDraggingLoop = false;
    dragSlotIndex = -1;
}

void ZeroBiasAudioProcessorEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isBlindMode)
        return;
    
    const int idx = getSlotIndexAt (e.getPosition());
    if (idx >= 0 && audioProcessor.isSlotLoaded (idx))
    {
        audioProcessor.selectSlot (idx);
        audioProcessor.clearLoopRegion();
    }
}

int ZeroBiasAudioProcessorEditor::getSlotHeight (int slotIndex) const
{
    return (slotIndex == audioProcessor.getActiveSlot()) ? kActiveCardHeight : kCompactCardHeight;
}

int ZeroBiasAudioProcessorEditor::getCardsBottomY() const
{
    const int vis = audioProcessor.getVisibleSlots();
    int y = kCardsTopY;
    for (int i = 0; i < vis; ++i)
        y += getSlotHeight (i) + (i < vis - 1 ? kCardGap : 0);
    return y;
}