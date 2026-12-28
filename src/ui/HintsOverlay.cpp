#include "ui/HintsOverlay.h"

namespace
{
    juce::String formatSec (int sec)
    {
        const int s = juce::jmax (0, sec);
        return juce::String::formatted ("%02d:%02d", s / 60, s % 60);
    }

    juce::String formatRange (int startSec, int endSec)
    {
        if (endSec <= startSec)
            return formatSec (startSec);
        return formatSec (startSec) + " - " + formatSec (endSec);
    }
}

void HintsOverlay::HintsListContent::setData (std::vector<HintTracker::TimelineHint> newTimeline,
                                              std::vector<HintTracker::TonalHint> newTonal,
                                              bool hasRef,
                                              bool isLoop)
{
    timelineHints = std::move (newTimeline);
    tonalHints    = std::move (newTonal);
    hasRefContext = hasRef;
    isLoopContext = isLoop;
    setSize (getWidth(), juce::jmax (160, getDesiredHeight()));
    repaint();
}

int HintsOverlay::HintsListContent::getDesiredHeight() const
{
    int h = kSectionHeaderH + 4;
    if (timelineHints.empty())
        h += kEmptyRowH;
    else
        h += static_cast<int> (timelineHints.size()) * (kRowHeight + kRowGap);

    h += 14 + kSectionHeaderH + 4;
    if (hasRefContext && ! isLoopContext)
        h += 22;

    if (! hasRefContext || tonalHints.empty())
        h += kEmptyRowH;
    else
        h += static_cast<int> (tonalHints.size()) * (kRowHeight + kRowGap);

    return h + 12;
}

void HintsOverlay::HintsListContent::paint (juce::Graphics& g)
{
    int y = 0;

    auto drawSectionTitle = [&] (const juce::String& title)
    {
        g.setColour (juce::Colour (0xff64748b));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawFittedText (title, juce::Rectangle<int> (2, y, getWidth() - 4, kSectionHeaderH),
                          juce::Justification::centredLeft, 1);
        y += kSectionHeaderH + 4;
    };

    auto drawEmptyRow = [&] (const juce::String& text)
    {
        auto row = juce::Rectangle<int> (0, y, getWidth(), kEmptyRowH);
        g.setColour (juce::Colour (0xff141824));
        g.fillRoundedRectangle (row.toFloat(), 6.0f);
        g.setColour (juce::Colour (0xff64748b));
        g.setFont (juce::FontOptions (11.5f));
        g.drawFittedText (text, row.reduced (12, 0), juce::Justification::centredLeft, 1);
        y += kEmptyRowH;
    };

    auto drawCard = [&] (const juce::String& badge,
                         const juce::String& tag,
                         const juce::String& message,
                         juce::Colour accent,
                         juce::Colour tagCol)
    {
        auto row = juce::Rectangle<int> (0, y, getWidth(), kRowHeight);

        g.setColour (juce::Colour (0xff161b27));
        g.fillRoundedRectangle (row.toFloat(), 8.0f);
        g.setColour (accent.withAlpha (0.40f));
        g.drawRoundedRectangle (row.toFloat().reduced (0.5f), 8.0f, 1.0f);

        g.setColour (accent);
        g.fillRoundedRectangle (static_cast<float> (row.getX()),
                                static_cast<float> (row.getY() + 8),
                                3.0f,
                                static_cast<float> (row.getHeight() - 16), 1.5f);

        auto top = row.reduced (14, 7).removeFromTop (18);
        auto badgeRect = top.removeFromLeft (78).toFloat();
        g.setColour (accent.withAlpha (0.18f));
        g.fillRoundedRectangle (badgeRect, 4.0f);
        g.setColour (accent);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawFittedText (badge, badgeRect.toNearestInt(), juce::Justification::centred, 1);

        g.setColour (tagCol);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::bold));
        g.drawFittedText (tag, top.withTrimmedLeft (10), juce::Justification::centredLeft, 1);

        auto msgArea = row.reduced (14, 6).removeFromBottom (18);
        g.setColour (juce::Colour (0xffe2e8f0));
        g.setFont (juce::FontOptions (11.5f));
        g.drawFittedText (message, msgArea, juce::Justification::centredLeft, 1);

        y += kRowHeight + kRowGap;
    };

    // Section 1: Objective Timeline Issues
    drawSectionTitle ("TIMELINE ISSUES  (CLIP & PHASE)");
    if (timelineHints.empty())
    {
        drawEmptyRow ("No clipping or phase issues logged on MY MIX (A).");
    }
    else
    {
        for (const auto& h : timelineHints)
            drawCard (h.badge, formatRange (h.startSec, h.endSec), h.message,
                      juce::Colour (0xfff43f5e), juce::Colour (0xff38bdf8));
    }

    y += 14;

    // Section 2: Session Tonal Balance vs Reference
    drawSectionTitle ("SESSION TONAL BALANCE  (VS ACTIVE REFERENCE)");
    if (hasRefContext && ! isLoopContext)
    {
        g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.85f));
        g.setFont (juce::FontOptions (10.5f));
        g.drawFittedText ("Tip: Drag on the reference waveform to loop a matching hook/drop for fairer tonal hints.",
                          juce::Rectangle<int> (2, y, getWidth() - 4, 18),
                          juce::Justification::centredLeft, 1);
        y += 22;
    }

    if (! hasRefContext)
    {
        drawEmptyRow ("Load a reference track to enable 4-band tonal balance hints.");
    }
    else if (tonalHints.empty())
    {
        drawEmptyRow ("4-band tonal balance is within target deadband vs reference.");
    }
    else
    {
        for (const auto& h : tonalHints)
            drawCard (h.badge, "SESSION AVG", h.message,
                      juce::Colour (0xfff59e0b), juce::Colour (0xff94a3b8));
    }
}

HintsOverlay::HintsOverlay (HintTracker& trackerRef, const UserSettings& settingsRef)
    : tracker (trackerRef), settings (settingsRef)
{
    setInterceptsMouseClicks (true, true);

    closeButton.setComponentID ("remove_btn");
    closeButton.onClick = [this]
    {
        if (onCloseRequested)
            onCloseRequested();
    };
    addAndMakeVisible (closeButton);

    clearButton.setComponentID ("reset_mon_btn");
    clearButton.onClick = [this]
    {
        tracker.clear();
        refresh();
    };
    addAndMakeVisible (clearButton);

    viewport.setViewedComponent (&listContent, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    refresh();
}

void HintsOverlay::refresh()
{
    auto timeline = tracker.buildTimelineHints();
    auto tonal    = tracker.buildTonalHints (settings.getCrossoverSubHz(),
                                             settings.getCrossoverLowMidHz(),
                                             settings.getCrossoverHighHz(),
                                             settings.getHintBandDeadbandDb());
    listContent.setData (std::move (timeline), std::move (tonal), hasRefContext, isLoopContext);
    resized();
    repaint();
}

void HintsOverlay::setReferenceContext (bool hasActiveReference, const juce::String& refName, bool isLoopActive)
{
    if (hasRefContext != hasActiveReference || refTrackName != refName || isLoopContext != isLoopActive)
    {
        hasRefContext = hasActiveReference;
        refTrackName  = refName;
        isLoopContext = isLoopActive;
        refresh();
    }
}

void HintsOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.72f));

    auto panel = getLocalBounds().reduced (28, 24).toFloat();
    g.setColour (juce::Colour (0xff111520));
    g.fillRoundedRectangle (panel, 12.0f);
    g.setColour (juce::Colour (0xff38bdf8).withAlpha (0.55f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 12.0f, 1.2f);

    auto header = panel.toNearestInt().reduced (18, 12).removeFromTop (36);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawFittedText ("Mix Support Hints", header.removeFromTop (20),
                      juce::Justification::centredLeft, 1);

    g.setColour (juce::Colour (0xff64748b));
    g.setFont (juce::FontOptions (10.5f));
    const juce::String subText = hasRefContext
        ? ("Analyzing: MY MIX (A)  |  Ref: " + refTrackName + (isLoopContext ? " (Loop)" : " (Full Track)"))
        : "Analyzing: MY MIX (A)  |  No Reference loaded (Clip & Phase only)";
    g.drawFittedText (subText, header.withTrimmedRight (120), juce::Justification::centredLeft, 1);
}

void HintsOverlay::resized()
{
    auto panel = getLocalBounds().reduced (28, 24);
    auto header = panel.removeFromTop (54).reduced (16, 12);

    closeButton.setBounds (header.removeFromRight (28));
    header.removeFromRight (8);
    clearButton.setBounds (header.removeFromRight (82));

    auto body = panel.reduced (16, 8);
    viewport.setBounds (body);
    listContent.setSize (juce::jmax (100, body.getWidth() - 12),
                         juce::jmax (body.getHeight(), listContent.getDesiredHeight()));
}