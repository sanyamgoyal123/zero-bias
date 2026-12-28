#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "analysis/HintTracker.h"
#include "core/UserSettings.h"
#include <functional>
#include <vector>

class HintsOverlay : public juce::Component
{
public:
    HintsOverlay (HintTracker& trackerRef, const UserSettings& settingsRef);
    ~HintsOverlay() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void setReferenceContext (bool hasActiveReference, const juce::String& refName, bool isLoopActive);

    std::function<void()> onCloseRequested;

private:
    class HintsListContent : public juce::Component
    {
    public:
        void setData (std::vector<HintTracker::TimelineHint> newTimeline,
                      std::vector<HintTracker::TonalHint> newTonal,
                      bool hasRef,
                      bool isLoop);
        void paint (juce::Graphics&) override;
        int getDesiredHeight() const;

    private:
        static constexpr int kSectionHeaderH = 22;
        static constexpr int kEmptyRowH      = 34;
        static constexpr int kRowHeight      = 52;
        static constexpr int kRowGap         = 8;

        std::vector<HintTracker::TimelineHint> timelineHints;
        std::vector<HintTracker::TonalHint> tonalHints;
        bool hasRefContext = false;
        bool isLoopContext = false;
    };

    HintTracker& tracker;
    const UserSettings& settings;

    juce::TextButton closeButton { "X" };
    juce::TextButton clearButton { "CLEAR ALL" };
    juce::Viewport viewport;
    HintsListContent listContent;

    bool hasRefContext = false;
    bool isLoopContext = false;
    juce::String refTrackName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HintsOverlay)
};