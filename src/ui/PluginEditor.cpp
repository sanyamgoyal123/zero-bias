#include "ui/PluginEditor.h"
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
}

ZeroBiasAudioProcessorEditor::ZeroBiasAudioProcessorEditor (ZeroBiasAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&customLookAndFeel);
    setSize (560, 392);

    // Segmented A/B Switch
    abButton.setComponentID ("ab_switch");
    abButton.setClickingTogglesState (true);
    abButton.onClick = [this] {
        if (abButton.getToggleState())
            audioProcessor.setRefPlaying (true);
        updateLabels();
    };
    addAndMakeVisible (abButton);

    abAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "listen_b", abButton);

    // Pill Toggles
    autoMatchToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff22c55e));
    addAndMakeVisible (autoMatchToggle);
    autoMatchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "auto_match", autoMatchToggle);

    dawSyncToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff38bdf8));
    dawSyncToggle.onClick = [this] { updateLabels(); };
    addAndMakeVisible (dawSyncToggle);

    dawSyncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "daw_sync", dawSyncToggle);

    playPauseButton.setComponentID ("play_pause_btn");
    playPauseButton.setTooltip ("Play / Pause Reference");
    playPauseButton.onClick = [this]
    {
        audioProcessor.setRefPlaying (! audioProcessor.isRefPlaying());
        updateLabels();
    };
    addAndMakeVisible (playPauseButton);

    removeButton.setComponentID ("remove_btn");
    removeButton.setTooltip ("Remove Reference Track");
    removeButton.onClick = [this]
    {
        audioProcessor.clearReferenceFile();
        updateLabels();
    };
    addAndMakeVisible (removeButton);

    // File Status Label
    fileLabel.setColour (juce::Label::textColourId, juce::Colour (0xffb0b8c8));
    fileLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (fileLabel);

    updateLabels();
    startTimerHz (30); // Smooth 30 FPS playhead & meters
}

ZeroBiasAudioProcessorEditor::~ZeroBiasAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void ZeroBiasAudioProcessorEditor::timerCallback()
{
    const int ver = audioProcessor.getTrackVersion();
    if (ver != lastTrackVersion)
    {
        lastTrackVersion = ver;
        cachedPeaks = audioProcessor.getWaveformPeaks();
        updateLabels();
    }
    repaint();
}

void ZeroBiasAudioProcessorEditor::paint (juce::Graphics& g) {
    // 1. Subtle radial studio background
    juce::ColourGradient bgGrad (juce::Colour (0xff171b26),
                                 static_cast<float> (getWidth()) * 0.5f, 0.0f,
                                 juce::Colour (0xff0b0d13),
                                 static_cast<float> (getWidth()) * 0.5f, static_cast<float> (getHeight()),
                                 true);
    g.setGradientFill (bgGrad);
    g.fillAll();

    // 2. Header: ZeroBias + subtle v1.0 pill
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawFittedText ("ZeroBias", juce::Rectangle<int> (24, 14, 110, 30),
                      juce::Justification::centredLeft, 1);

    auto badge = juce::Rectangle<float> (120.0f, 20.0f, 36.0f, 18.0f);
    g.setColour (juce::Colour (0xff1e2433));
    g.fillRoundedRectangle (badge, 4.0f);
    g.setColour (juce::Colour (0xff64748b));
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawFittedText ("v1.0", badge.toNearestInt(), juce::Justification::centred, 1);

    // 3. Waveform Card
    auto dropArea = getWaveformBounds();
    g.setColour (juce::Colour (0xff11141d));
    g.fillRoundedRectangle (dropArea.toFloat(), 10.0f);

    // Top-edge highlight + drag-over glow
    g.setColour (isDraggingFile ? juce::Colour (0xff38bdf8) : juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (dropArea.toFloat().reduced (0.5f), 10.0f, isDraggingFile ? 2.0f : 1.0f);

    if (! cachedPeaks.empty())
    {
        const float progress = audioProcessor.getPlayheadProgress();
        const double totalSec = audioProcessor.getTrackDurationSeconds();

        // Live timestamp top-right of waveform card (shifted left of icons)
        g.setColour (juce::Colour (0xff7c8598));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::plain));
        const juce::String timeStr = formatTime (progress * totalSec) + " / " + formatTime (totalSec);
        const int rightPad = playPauseButton.isVisible() ? 52 : 28;
        g.drawFittedText (timeStr,
                          dropArea.reduced (12, 6).withTrimmedRight (rightPad).removeFromTop (18),
                          juce::Justification::centredRight, 1);

        auto waveArea = dropArea.withTrimmedTop (26).reduced (10, 8);
        const float barW = static_cast<float> (waveArea.getWidth()) / static_cast<float> (cachedPeaks.size());
        const float midY = static_cast<float> (waveArea.getCentreY());
        const float maxH = static_cast<float> (waveArea.getHeight()) * 0.46f;

        // Subtle center axis line
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine (static_cast<int> (midY),
                              static_cast<float> (waveArea.getX()),
                              static_cast<float> (waveArea.getRight()));

        juce::ColourGradient activeGrad (juce::Colour (0xfffb7185), 0.0f, midY - maxH,
                                         juce::Colour (0xffe11d48), 0.0f, midY + maxH, false);

        for (size_t i = 0; i < cachedPeaks.size(); ++i)
        {
            const float normX = static_cast<float> (i) / static_cast<float> (cachedPeaks.size());
            const float x = static_cast<float> (waveArea.getX()) + static_cast<float> (i) * barW;
            const float h = juce::jmax (1.5f, cachedPeaks[i] * maxH);

            if (normX <= progress)
                g.setGradientFill (activeGrad);
            else
                g.setColour (juce::Colour (0xff2e3546));

            g.fillRect (x, midY - h, juce::jmax (1.0f, barW - 0.6f), h * 2.0f);
        }

        // Loop Region Highlight (if active)
        const float loopS = audioProcessor.getLoopStartNorm();
        const float loopE = audioProcessor.getLoopEndNorm();
        if (loopE > loopS + 0.005f)
        {
            const float lx1 = static_cast<float> (waveArea.getX()) + loopS * static_cast<float> (waveArea.getWidth());
            const float lx2 = static_cast<float> (waveArea.getX()) + loopE * static_cast<float> (waveArea.getWidth());
            auto loopRect = juce::Rectangle<float> (lx1, static_cast<float> (waveArea.getY()),
                                                    lx2 - lx1, static_cast<float> (waveArea.getHeight()));

            g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.16f));
            g.fillRect (loopRect);
            g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.85f));
            g.drawLine (lx1, loopRect.getY(), lx1, loopRect.getBottom(), 1.8f);
            g.drawLine (lx2, loopRect.getY(), lx2, loopRect.getBottom(), 1.8f);
        }

        // Glowing White Playhead
        const float playheadX = static_cast<float> (waveArea.getX()) + progress * static_cast<float> (waveArea.getWidth());
        g.setColour (juce::Colour (0xfff43f5e).withAlpha (0.35f));
        g.drawLine (playheadX, static_cast<float> (waveArea.getY()),
                    playheadX, static_cast<float> (waveArea.getBottom()), 5.0f);
        g.setColour (juce::Colours::white);
        g.drawLine (playheadX, static_cast<float> (waveArea.getY()),
                    playheadX, static_cast<float> (waveArea.getBottom()), 1.8f);
    }

    // 4. Live LUFS Telemetry Card
    auto meterBox = juce::Rectangle<int> (24, 184, getWidth() - 48, 76);
    g.setColour (juce::Colour (0xff131722));
    g.fillRoundedRectangle (meterBox.toFloat(), 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (meterBox.toFloat().reduced (0.5f), 10.0f, 1.0f);

    const float mixLufs = audioProcessor.getMixLufs();
    const float refLufs = audioProcessor.getRefLufs();
    const float matchDb = audioProcessor.getAppliedMatchDb();
    const bool hasRef   = audioProcessor.hasReferenceLoaded();

    auto formatLufs = [] (float v) { return (v <= -65.0f) ? "--.-" : juce::String (v, 1); };
    auto lufsToNorm = [] (float v) { return juce::jlimit (0.0f, 1.0f, (v + 42.0f) / 42.0f); };

    const int colW = meterBox.getWidth() / 3;
    auto col1 = meterBox.removeFromLeft (colW);
    auto col2 = meterBox.removeFromLeft (colW);
    auto col3 = meterBox;

    // Vertical subtle dividers between columns
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawVerticalLine (col1.getRight(), static_cast<float> (col1.getY() + 12), static_cast<float> (col1.getBottom() - 12));
    g.drawVerticalLine (col2.getRight(), static_cast<float> (col2.getY() + 12), static_cast<float> (col2.getBottom() - 12));

    // Column Headers
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.setColour (juce::Colour (0xff6b7280));
    g.drawFittedText ("MY MIX (LUFS)",    col1.removeFromTop (24), juce::Justification::centredBottom, 1);
    g.drawFittedText ("REFERENCE (LUFS)", col2.removeFromTop (24), juce::Justification::centredBottom, 1);
    g.drawFittedText ("AUTO OFFSET",      col3.removeFromTop (24), juce::Justification::centredBottom, 1);

    // Monospace Values (zero horizontal jitter)
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 20.0f, juce::Font::bold));

    g.setColour (juce::Colour (0xff60a5fa));
    g.drawFittedText (formatLufs (mixLufs), col1.removeFromTop (28), juce::Justification::centred, 1);

    g.setColour (juce::Colour (0xfff43f5e));
    g.drawFittedText (hasRef ? formatLufs (refLufs) : "--.-", col2.removeFromTop (28), juce::Justification::centred, 1);

    g.setColour (autoMatchToggle.getToggleState() ? juce::Colour (0xff22c55e) : juce::Colour (0xff6b7280));
    const juce::String offsetText = (std::abs (matchDb) < 0.05f ? "0.0 dB"
                                     : (matchDb > 0.0f ? "+" : "") + juce::String (matchDb, 1) + " dB");
    g.drawFittedText (hasRef ? offsetText : "0.0 dB", col3.removeFromTop (28), juce::Justification::centred, 1);

    // Slim glowing level bars under Mix & Reference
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

bool ZeroBiasAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".mp3")
            || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".aiff")
            || f.endsWithIgnoreCase (".m4a"))
            return true;
    return false;
}

void ZeroBiasAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    isDraggingFile = true;
    repaint();
}

void ZeroBiasAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    isDraggingFile = false;
    repaint();
}

void ZeroBiasAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    isDraggingFile = false;
    if (! files.isEmpty())
    {
        audioProcessor.loadReferenceFile (juce::File (files[0]));
        updateLabels();
    }
    repaint();
}

void ZeroBiasAudioProcessorEditor::openFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Select a Reference Track", juce::File{}, "*.wav;*.mp3;*.flac;*.aiff;*.m4a");

    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file.existsAsFile())
        {
            audioProcessor.loadReferenceFile (file);
            updateLabels();
        }
    });
}

void ZeroBiasAudioProcessorEditor::resized()
{
    auto dropArea = getWaveformBounds();
    auto topBar = dropArea.reduced (8, 5).removeFromTop (20);

    removeButton.setBounds (topBar.removeFromRight (20));
    topBar.removeFromRight (4);
    playPauseButton.setBounds (topBar.removeFromRight (20));

    // Leave room on the right for timestamp + icons when loaded
    fileLabel.setBounds (audioProcessor.hasReferenceLoaded()
                             ? dropArea.reduced (12, 6).withTrimmedRight (145)
                             : dropArea.reduced (12, 6));

    auto toggleRow = juce::Rectangle<int> (24, 274, getWidth() - 48, 24);
    autoMatchToggle.setBounds (toggleRow.removeFromLeft (140));
    dawSyncToggle.setBounds (toggleRow.removeFromRight (136));

    abButton.setBounds (24, 312, getWidth() - 48, 56);
}

void ZeroBiasAudioProcessorEditor::updateLabels()
{
    const bool hasTrack = audioProcessor.hasReferenceLoaded();
    const bool isSynced = dawSyncToggle.getToggleState();

    abButton.setEnabled (hasTrack);
    removeButton.setVisible (hasTrack);
    const bool isB = abButton.getToggleState();
    playPauseButton.setVisible (hasTrack && ! isSynced && isB);
    playPauseButton.setToggleState (audioProcessor.isRefPlaying(), juce::dontSendNotification);

    if (hasTrack)
    {
        fileLabel.setJustificationType (juce::Justification::topLeft);
        fileLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        fileLabel.setText (audioProcessor.getLoadedFileName(), juce::dontSendNotification);
    }
    else
    {
        fileLabel.setJustificationType (juce::Justification::centred);
        fileLabel.setFont (juce::FontOptions (14.5f));
        fileLabel.setText ("Click or drop WAV / MP3 / FLAC reference track here", juce::dontSendNotification);
    }

    resized();
}

float ZeroBiasAudioProcessorEditor::xToNorm (int mouseX) const
{
    auto waveArea = getWaveformBounds().withTrimmedTop (26).reduced (10, 8);
    return juce::jlimit (0.0f, 1.0f,
        static_cast<float> (mouseX - waveArea.getX()) / static_cast<float> (waveArea.getWidth()));
}

void ZeroBiasAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    if (! getWaveformBounds().contains (e.getPosition()))
        return;

    if (! audioProcessor.hasReferenceLoaded())
    {
        openFileChooser();
        return;
    }

    dragStartX = e.x;
    audioProcessor.seekToNormalizedPosition (xToNorm (e.x));
}

void ZeroBiasAudioProcessorEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (! audioProcessor.hasReferenceLoaded() || ! getWaveformBounds().contains (e.getPosition()))
        return;

    if (std::abs (e.x - dragStartX) > 8)
        audioProcessor.setLoopRegion (xToNorm (dragStartX), xToNorm (e.x));
    else
        audioProcessor.seekToNormalizedPosition (xToNorm (e.x));
}

void ZeroBiasAudioProcessorEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (getWaveformBounds().contains (e.getPosition()))
        audioProcessor.clearLoopRegion();
}