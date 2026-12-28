#include "analysis/HintTracker.h"
#include <cmath>
#include <algorithm>

namespace
{
    juce::String formatHzShort (float hz)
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

void HintTracker::AtomicBucket::reset() noexcept
{
    flags.store (0, std::memory_order_relaxed);
    maxPeakDb.store (-70.0f, std::memory_order_relaxed);
    minPhase.store (1.0f, std::memory_order_relaxed);
}

void HintTracker::PendingBucket::reset (int newSec, bool sequential) noexcept
{
    sec = newSec;
    enteredSequentially = sequential;
    flags = 0;
    maxPeakDb = -70.0f;
    minPhase = 1.0f;
    bandSum = { 0.0, 0.0, 0.0, 0.0 };
    bandBlocks = 0;
}

HintTracker::HintTracker()
{
    clear();
}

void HintTracker::clear()
{
    for (auto& b : buckets)
        b.reset();

    for (size_t i = 0; i < 4; ++i)
    {
        sessionBandDelta[i].store (0.0f, std::memory_order_relaxed);
        tonalLatchState[i].store (0, std::memory_order_relaxed);
    }

    hasTonalData.store (false, std::memory_order_relaxed);
    clearPendingRequested.store (true, std::memory_order_release);
    clearTonalRequested.store (true, std::memory_order_release);
    version.fetch_add (1, std::memory_order_relaxed);
}

void HintTracker::clearTonalHints() noexcept
{
    for (size_t i = 0; i < 4; ++i)
    {
        sessionBandDelta[i].store (0.0f, std::memory_order_relaxed);
        tonalLatchState[i].store (0, std::memory_order_relaxed);
    }

    hasTonalData.store (false, std::memory_order_relaxed);
    clearTonalRequested.store (true, std::memory_order_release);
    version.fetch_add (1, std::memory_order_relaxed);
}

void HintTracker::commitPendingTonal() noexcept
{
    if (pending.bandBlocks <= 0)
        return;

    const bool firstSample = ! hasTonalData.load (std::memory_order_relaxed);
    constexpr float alpha = 0.20f; // ~5-second smoothing at 1 Hz
    const float enterThresh = pending.lastDeadbandDb;
    const float exitThresh  = juce::jmax (0.5f, enterThresh - 0.6f); // 0.6 dB hysteresis

    bool anyActiveOrChanged = false;

    for (size_t i = 0; i < 4; ++i)
    {
        const float secAvg = static_cast<float> (pending.bandSum[i] / static_cast<double> (pending.bandBlocks));
        const float prev   = sessionBandDelta[i].load (std::memory_order_relaxed);
        const float next   = firstSample ? secAvg : (prev + alpha * (secAvg - prev));
        sessionBandDelta[i].store (next, std::memory_order_relaxed);

        const int prevState = tonalLatchState[i].load (std::memory_order_relaxed);
        int nextState = prevState;

        if (prevState == 0)
        {
            if (next >= enterThresh)       nextState = 1;
            else if (next <= -enterThresh) nextState = -1;
        }
        else if (prevState == 1)
        {
            if (next <= -enterThresh)      nextState = -1;
            else if (next < exitThresh)    nextState = 0;
        }
        else // prevState == -1
        {
            if (next >= enterThresh)       nextState = 1;
            else if (next > -exitThresh)   nextState = 0;
        }

        tonalLatchState[i].store (nextState, std::memory_order_relaxed);

        if (nextState != prevState || nextState != 0)
            anyActiveOrChanged = true;
    }

    if (firstSample)
        hasTonalData.store (true, std::memory_order_relaxed);

    if (anyActiveOrChanged)
        version.fetch_add (1, std::memory_order_relaxed);
}

void HintTracker::commitPending() noexcept
{
    if (pending.sec < 0 || pending.sec >= kMaxSeconds)
        return;

    commitPendingTonal();

    auto& b = buckets[static_cast<size_t> (pending.sec)];
    const uint32_t prevFlags = b.flags.load (std::memory_order_relaxed);
    const bool changed = (prevFlags != pending.flags) || (pending.flags != 0);

    b.maxPeakDb.store (pending.maxPeakDb, std::memory_order_relaxed);
    b.minPhase.store (pending.minPhase, std::memory_order_relaxed);
    b.flags.store (pending.flags, std::memory_order_relaxed);

    if (changed)
        version.fetch_add (1, std::memory_order_relaxed);

    pending.reset (-1);
}

void HintTracker::mergePending() noexcept
{
    if (pending.sec < 0 || pending.sec >= kMaxSeconds)
        return;

    commitPendingTonal();

    if (pending.flags != 0)
    {
        auto& b = buckets[static_cast<size_t> (pending.sec)];
        const uint32_t prev = b.flags.load (std::memory_order_relaxed);
        const uint32_t merged = prev | pending.flags;

        if ((pending.flags & kClip) != 0)
        {
            const float curMax = b.maxPeakDb.load (std::memory_order_relaxed);
            if (pending.maxPeakDb > curMax)
                b.maxPeakDb.store (pending.maxPeakDb, std::memory_order_relaxed);
        }

        if ((pending.flags & kPhase) != 0)
        {
            const float curMin = b.minPhase.load (std::memory_order_relaxed);
            if (pending.minPhase < curMin)
                b.minPhase.store (pending.minPhase, std::memory_order_relaxed);
        }

        b.flags.store (merged, std::memory_order_relaxed);
        version.fetch_add (1, std::memory_order_relaxed);
    }

    pending.reset (-1);
}

void HintTracker::flushPending() noexcept
{
    if (clearPendingRequested.exchange (false, std::memory_order_acquire))
    {
        pending.reset (-1);
        return;
    }

    mergePending();
}

void HintTracker::recordBlock (double timeSec,
                               float mixPeakDb,
                               float clipCeilingDb,
                               float phaseCorr,
                               float phaseWarnThreshold,
                               bool hasRef,
                               const std::array<float, 4>& bandDeltasDb,
                               float bandDeadbandDb)
{
    if (clearPendingRequested.exchange (false, std::memory_order_acquire))
        pending.reset (-1);

    if (clearTonalRequested.exchange (false, std::memory_order_acquire))
    {
        pending.bandSum = { 0.0, 0.0, 0.0, 0.0 };
        pending.bandBlocks = 0;
    }

    if (timeSec < 0.0)
        return;

    const int secIdx = juce::jlimit (0, kMaxSeconds - 1, static_cast<int> (std::floor (timeSec)));

    if (secIdx != pending.sec)
    {
        const bool isNextSec  = (pending.sec >= 0 && secIdx == pending.sec + 1);
        const bool isLoopWrap = (pending.sec >= 0 && secIdx < pending.sec && pending.enteredSequentially);

        if (isNextSec || isLoopWrap)
            commitPending();
        else
            mergePending();

        pending.reset (secIdx, isNextSec);
    }

    // 1. Objective Timeline Issue: Clipping
    if (mixPeakDb >= clipCeilingDb)
    {
        pending.flags |= kClip;
        if (mixPeakDb > pending.maxPeakDb)
            pending.maxPeakDb = mixPeakDb;
    }

    // 2. Objective Timeline Issue: Phase Cancellation
    if (phaseCorr < phaseWarnThreshold)
    {
        pending.flags |= kPhase;
        if (phaseCorr < pending.minPhase)
            pending.minPhase = phaseCorr;
    }

    // 3. Accumulate 4-Band Tonal Balance (committed at 1 Hz in commitPendingTonal)
    if (hasRef)
    {
        for (size_t i = 0; i < 4; ++i)
            pending.bandSum[i] += static_cast<double> (bandDeltasDb[i]);
        ++pending.bandBlocks;
        pending.lastDeadbandDb = bandDeadbandDb;
    }
}

int HintTracker::getActiveIssueCount (float) const
{
    int count = 0;
    for (auto flag : { kClip, kPhase })
    {
        const int minRunLen = (flag == kClip) ? 1 : 2;
        int runLen = 0;

        for (int s = 0; s < kMaxSeconds; ++s)
        {
            const bool active = (buckets[static_cast<size_t> (s)].flags.load (std::memory_order_relaxed) & flag) != 0;
            if (active)
            {
                ++runLen;
            }
            else
            {
                if (runLen >= minRunLen)
                    ++count;
                runLen = 0;
            }
        }
        if (runLen >= minRunLen)
            ++count;
    }

    if (hasTonalData.load (std::memory_order_relaxed))
    {
        for (size_t i = 0; i < 4; ++i)
            if (tonalLatchState[i].load (std::memory_order_relaxed) != 0)
                ++count;
    }

    return count;
}

std::vector<HintTracker::TimelineHint> HintTracker::buildTimelineHints() const
{
    std::vector<TimelineHint> result;

    auto scanFlag = [&] (IssueFlag flag, bool pickMin, const juce::String& badge,
                         auto extractVal, auto formatMsg)
    {
        int runStart = -1;
        float worstVal = 0.0f;

        auto flushRun = [&] (int runEnd)
        {
            if (runStart < 0)
                return;

            const int minRunLen = (flag == kClip) ? 1 : 2;
            if ((runEnd - runStart + 1) < minRunLen)
            {
                runStart = -1;
                return;
            }

            TimelineHint h;
            h.flag       = flag;
            h.severity   = Severity::Critical;
            h.startSec   = runStart;
            h.endSec     = runEnd;
            h.worstValue = worstVal;
            h.badge      = badge;
            h.message    = formatMsg (worstVal);
            result.push_back (std::move (h));
            runStart = -1;
        };

        for (int s = 0; s < kMaxSeconds; ++s)
        {
            const auto& b = buckets[static_cast<size_t> (s)];
            const bool active = (b.flags.load (std::memory_order_relaxed) & flag) != 0;

            if (active)
            {
                const float v = extractVal (b);
                if (runStart < 0)
                {
                    runStart = s;
                    worstVal = v;
                }
                else if (pickMin ? (v < worstVal) : (v > worstVal))
                {
                    worstVal = v;
                }
            }
            else if (runStart >= 0)
            {
                flushRun (s - 1);
            }
        }
        flushRun (kMaxSeconds - 1);
    };

    scanFlag (kClip, false, "CLIP",
              [] (const AtomicBucket& b) { return b.maxPeakDb.load (std::memory_order_relaxed); },
              [] (float v) { return "Master True Peak hit " + juce::String (v, 1) + " dBTP - pull back limiter ceiling or gain."; });

    scanFlag (kPhase, true, "PHASE",
              [] (const AtomicBucket& b) { return b.minPhase.load (std::memory_order_relaxed); },
              [] (float v) { return "Phase correlation dipped to " + juce::String (v, 2) + " - check wide synths/stereo wideners in MONO."; });

    std::sort (result.begin(), result.end(), [] (const TimelineHint& a, const TimelineHint& b)
    {
        return a.startSec < b.startSec;
    });

    return result;
}

std::vector<HintTracker::TonalHint> HintTracker::buildTonalHints (float subHz,
                                                                  float lowMidHz,
                                                                  float highHz,
                                                                  float) const
{
    std::vector<TonalHint> result;
    if (! hasTonalData.load (std::memory_order_relaxed))
        return result;

    const juce::String sSub = formatHzShort (subHz);
    const juce::String sLm  = formatHzShort (lowMidHz);
    const juce::String sHi  = formatHzShort (highHz);

    for (int i = 0; i < 4; ++i)
    {
        const int latch = tonalLatchState[static_cast<size_t> (i)].load (std::memory_order_relaxed);
        if (latch == 0)
            continue;

        const float v = sessionBandDelta[static_cast<size_t> (i)].load (std::memory_order_relaxed);

        TonalHint h;
        h.bandIndex  = i;
        h.isHot      = (latch > 0);
        h.avgDeltaDb = v;

        if (i == 0)
        {
            h.badge   = h.isHot ? "SUB +" : "SUB -";
            h.message = h.isHot
                ? "Sub (< " + sSub + ") averages +" + juce::String (v, 1) + " dB heavier than ref - tighten 808/kick low end."
                : "Sub (< " + sSub + ") averages " + juce::String (v, 1) + " dB thinner than ref - check kick/bass weight.";
        }
        else if (i == 1)
        {
            h.badge   = h.isHot ? "LOW-MID +" : "LOW-MID -";
            h.message = h.isHot
                ? "Low-Mid (" + sSub + "-" + sLm + ") averages +" + juce::String (v, 1) + " dB muddy vs ref - cut boxiness."
                : "Low-Mid (" + sSub + "-" + sLm + ") averages " + juce::String (v, 1) + " dB hollow vs ref - add body/warmth.";
        }
        else if (i == 2)
        {
            h.badge   = h.isHot ? "MID +" : "MID -";
            h.message = h.isHot
                ? "Mid (" + sLm + "-" + sHi + ") averages +" + juce::String (v, 1) + " dB forward vs ref - tame harshness."
                : "Mid (" + sLm + "-" + sHi + ") averages " + juce::String (v, 1) + " dB recessed vs ref - bring vocals/leads up.";
        }
        else
        {
            h.badge   = h.isHot ? "HIGH +" : "HIGH -";
            h.message = h.isHot
                ? "High (> " + sHi + ") averages +" + juce::String (v, 1) + " dB brighter than ref - watch sibilance/hats."
                : "High (> " + sHi + ") averages " + juce::String (v, 1) + " dB darker than ref - add top-end air.";
        }

        result.push_back (std::move (h));
    }

    return result;
}