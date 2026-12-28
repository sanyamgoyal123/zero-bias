#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

class HintTracker
{
public:
    static constexpr int kMaxSeconds = 600; // 10-minute timeline

    enum IssueFlag : uint32_t
    {
        kNone  = 0,
        kClip  = 1u << 0,
        kPhase = 1u << 1
    };

    enum class Severity { Critical, Warning };

    struct TimelineHint
    {
        IssueFlag flag = kNone;
        Severity severity = Severity::Critical;
        int startSec = 0;
        int endSec = 0;
        float worstValue = 0.0f;
        juce::String badge;
        juce::String message;
    };

    struct TonalHint
    {
        int bandIndex = 0; // 0=Sub, 1=Low-Mid, 2=Mid, 3=High
        bool isHot = false;
        float avgDeltaDb = 0.0f;
        juce::String badge;
        juce::String message;
    };

    HintTracker();

    // Real-time safe (Audio thread only)
    void recordBlock (double timeSec,
                      float mixPeakDb,
                      float clipCeilingDb,
                      float phaseCorr,
                      float phaseWarnThreshold,
                      bool hasRef,
                      const std::array<float, 4>& bandDeltasDb,
                      float bandDeadbandDb);
    void flushPending() noexcept;
    void clearTonalHints() noexcept;

    // UI thread safe
    void clear();
    std::vector<TimelineHint> buildTimelineHints() const;
    std::vector<TonalHint> buildTonalHints (float subHz, float lowMidHz, float highHz, float bandDeadbandDb) const;
    int getActiveIssueCount (float bandDeadbandDb) const;
    int getVersion() const { return version.load (std::memory_order_relaxed); }

private:
    struct AtomicBucket
    {
        std::atomic<uint32_t> flags { 0 };
        std::atomic<float> maxPeakDb { -70.0f };
        std::atomic<float> minPhase { 1.0f };

        void reset() noexcept;
    };

    struct PendingBucket
    {
        int sec = -1;
        bool enteredSequentially = false;
        uint32_t flags = 0;
        float maxPeakDb = -70.0f;
        float minPhase = 1.0f;

        std::array<double, 4> bandSum { 0.0, 0.0, 0.0, 0.0 };
        int bandBlocks = 0;
        float lastDeadbandDb = 3.0f;

        void reset (int newSec = -1, bool sequential = false) noexcept;
    };

    void commitPending() noexcept;
    void mergePending() noexcept;
    void commitPendingTonal() noexcept;

    std::array<AtomicBucket, kMaxSeconds> buckets;
    PendingBucket pending;

    // Session-level smoothed 4-band tonal balance (1 Hz update + hysteresis)
    std::array<std::atomic<float>, 4> sessionBandDelta {};
    std::array<std::atomic<int>, 4> tonalLatchState {}; // 0 = off, +1 = hot, -1 = weak
    std::atomic<bool> hasTonalData { false };

    std::atomic<bool> clearPendingRequested { false };
    std::atomic<bool> clearTonalRequested { false };
    std::atomic<int> version { 0 };
};