#include "core/PluginProcessor.h"
#include "ui/PluginEditor.h"
#include "core/ParameterIDs.h"

ZeroBiasAudioProcessor::ZeroBiasAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, StateIDs::root, createParameterLayout())
{
    for (auto& p : playheadProgressAtomics)
        p.store (0.0f);
    
    for (auto& d : bandDeltaDbAtomics)
        d.store (0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout ZeroBiasAudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::listenB, ParamIDs::kVersionHint }, "Listen to Reference (B)", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::autoMatch, ParamIDs::kVersionHint }, "Auto Volume Match", true));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::dawSync, ParamIDs::kVersionHint }, "Sync to DAW Transport", true));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::bandSolo, ParamIDs::kVersionHint }, "Band Solo",
        juce::StringArray { "Off", "Sub", "Low-Mid", "Mid", "High" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::stereoMode, ParamIDs::kVersionHint }, "Monitor Matrix",
        juce::StringArray { "Stereo", "Mono", "Side" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::speakerMode, ParamIDs::kVersionHint }, "Speaker Emulation",
        juce::StringArray { "Studio", "Phone", "Laptop", "Car" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::refTrim, ParamIDs::kVersionHint }, "Reference Trim",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::streamMode, ParamIDs::kVersionHint }, "Streaming Preview",
        juce::StringArray { "Off", "Spotify", "Apple", "TikTok" }, 0));
    return { params.begin(), params.end() };
}

void ZeroBiasAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock) {
    juce::ignoreUnused (samplesPerBlock);
    const double prevRate = currentSampleRate.exchange (sampleRate);
    abSwitcher.prepare (sampleRate);
    streamGain.reset (sampleRate, 0.030); // 30ms click-free streaming penalty ramp
    streamGain.setCurrentAndTargetValue (1.0f);
    mixLufsMeter.prepare (sampleRate);
    truePeakMeter.prepare (sampleRate, samplesPerBlock);
    monitorProcessor.prepare (sampleRate, samplesPerBlock);

    abSwitcher.setCrossfadeMs (sampleRate, userSettings.getAbCrossfadeMs());
    monitorProcessor.setCrossovers (userSettings.getCrossoverSubHz(),
                                    userSettings.getCrossoverLowMidHz(),
                                    userSettings.getCrossoverHighHz());
    lastSettingsVersion = userSettings.getVersion();

    if (sampleRate > 0.0 && std::abs (sampleRate - prevRate) > 1.0)
        triggerAsyncUpdate();
}

void ZeroBiasAudioProcessor::releaseResources() {}

void ZeroBiasAudioProcessor::handleAsyncUpdate() {
    const double targetRate = currentSampleRate.load();
    if (targetRate <= 0.0)
        return;

    for (int i = 0; i < kNumSlots; ++i)
    {
        juce::String path;
        double loadedRate = 0.0;
        float savedProgress = 0.0f;
        float savedLoopStart = 0.0f;
        float savedLoopEnd = 0.0f;

        {
            const juce::SpinLock::ScopedLockType lock (trackLock);
            const auto& slot = slots[static_cast<size_t> (i)];
            if (slot.track != nullptr)
            {
                path = slot.track->filePath;
                loadedRate = slot.track->sampleRate;
                if (slot.track->buffer.getNumSamples() > 0)
                    savedProgress = static_cast<float> (slot.playhead)
                                  / static_cast<float> (slot.track->buffer.getNumSamples());
                savedLoopStart = slot.loopStartNorm;
                savedLoopEnd   = slot.loopEndNorm;
            }
        }

        if (path.isNotEmpty() && std::abs (loadedRate - targetRate) > 1.0)
        {
            juce::File f (path);
            if (f.existsAsFile())
            {
                auto reloaded = referenceLoader.loadFile (f, targetRate,
                              userSettings.getCrossoverSubHz(),
                              userSettings.getCrossoverLowMidHz(),
                              userSettings.getCrossoverHighHz());
                if (reloaded != nullptr)
                {
                    std::shared_ptr<ReferenceTrackData> oldTrack;
                    {
                        const juce::SpinLock::ScopedLockType lock (trackLock);
                        auto& slot = slots[static_cast<size_t> (i)];
                        if (slot.track != nullptr && slot.track->filePath == path)
                        {
                            oldTrack = std::move (slot.track);
                            slot.track = std::move (reloaded);
                            slot.activeLufs = slot.track->integratedLufs;
                            slot.activeBandRelativeDb = slot.track->bandRelativeDb;
                            slot.playhead = static_cast<int> (
                                savedProgress * static_cast<float> (slot.track->buffer.getNumSamples() - 1));
                            slot.loopStartNorm = savedLoopStart;
                            slot.loopEndNorm   = savedLoopEnd;
                        }
                    }
                    trackVersionAtomic.fetch_add (1);
                }
            }
        }
    }
}

bool ZeroBiasAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

void ZeroBiasAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    // Export-Safe Monitoring: hard-bypass during offline DAW render/export
    if (isNonRealtime())
        return;

    const int sVer = userSettings.getVersion();
    if (sVer != lastSettingsVersion)
    {
        lastSettingsVersion = sVer;
        abSwitcher.setCrossfadeMs (currentSampleRate.load(), userSettings.getAbCrossfadeMs());
        monitorProcessor.setCrossovers (userSettings.getCrossoverSubHz(),
                                        userSettings.getCrossoverLowMidHz(),
                                        userSettings.getCrossoverHighHz());
    }

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const bool listenToB = apvts.getRawParameterValue (ParamIDs::listenB)->load() > 0.5f;
    const bool autoMatch = apvts.getRawParameterValue (ParamIDs::autoMatch)->load() > 0.5f;

    // Read DAW transport once per block & reset rolling LUFS/Penalty on playhead seek
    bool hasHostPlayhead = false;
    bool isDawPlaying = false;
    double dawTimeSec = -1.0;
    if (auto* ph = getPlayHead())
    {
        hasHostPlayhead = true;
        if (auto pos = ph->getPosition())
        {
            isDawPlaying = pos->getIsPlaying();
            if (auto t = pos->getTimeInSeconds())
                dawTimeSec = *t;
        }
    }

    const bool transportJumped = (dawTimeSec >= 0.0 && lastTransportTimeSec >= 0.0
                                  && std::abs (dawTimeSec - lastTransportTimeSec) > 0.25);

    if (transportJumped)
    {
        mixLufsMeter.reset();
        mixLufsAtomic.store (-70.0f);
        streamPenaltyDbAtomic.store (0.0f);
    }

    if (dawTimeSec >= 0.0)
        lastTransportTimeSec = dawTimeSec;

    // 1. Check if DAW is sending audio (> -60 dBFS)
    const float blockPeak = truePeakMeter.processBlock (buffer);
    smoothedMixPeakLinear = std::max (blockPeak, smoothedMixPeakLinear * 0.96f);
    mixPeakDbAtomic.store (juce::Decibels::gainToDecibels (smoothedMixPeakLinear, -70.0f));

    const float clipLinear = juce::Decibels::decibelsToGain (userSettings.getClipCeilingDb());
    if (blockPeak >= clipLinear)
        clipHoldSamples = static_cast<int> (currentSampleRate.load() * static_cast<double> (userSettings.getClipHoldSec()));
    else
        clipHoldSamples = juce::jmax (0, clipHoldSamples - buffer.getNumSamples());

    mixClippedAtomic.store (clipHoldSamples > 0);
    const bool isMixActive = (blockPeak > 0.001f);

    float liveMixLufs = mixLufsAtomic.load();
    if (isMixActive)
    {
        liveMixLufs = mixLufsMeter.processBlock (buffer);
        mixLufsAtomic.store (liveMixLufs);
        monitorProcessor.analyzeMixBlock (buffer, lastMixBandDb);
    }

    // 2. Safely access active reference slot
    const juce::SpinLock::ScopedTryLockType lock (trackLock);
    const int slotIdx = juce::jlimit (0, kNumSlots - 1, activeSlotAtomic.load());
    auto& slot = slots[static_cast<size_t> (slotIdx)];

    const bool hasRef = (lock.isLocked() && slot.track != nullptr);
    const juce::AudioBuffer<float>* refBuf = hasRef ? &slot.track->buffer : nullptr;
    const float refLufs = hasRef ? slot.activeLufs : -70.0f;
    refLufsAtomic.store (refLufs);

    // 3. Update Auto-Match offset while mix is active, or immediately when switching slots
    const bool slotChanged = (slotIdx != lastProcessedSlot);
    lastProcessedSlot = slotIdx;

    if (hasRef && (isMixActive || slotChanged) && liveMixLufs > -45.0f && refLufs > -55.0f)
        lastValidMatchDb = juce::jlimit (-24.0f, 12.0f, liveMixLufs - refLufs);
    else if (! hasRef)
        lastValidMatchDb = 0.0f;

    const float refTrimDb = apvts.getRawParameterValue (ParamIDs::refTrim)->load();
    const float matchDb = hasRef ? ((autoMatch ? lastValidMatchDb : 0.0f) + refTrimDb) : 0.0f;
    appliedMatchDbAtomic.store (matchDb);
    const float refGainLinear = juce::Decibels::decibelsToGain (matchDb);

    const bool dawSync = apvts.getRawParameterValue (ParamIDs::dawSync)->load() > 0.5f;

    if (resetRequested.exchange (false))
        slot.playhead = 0;

    const float seekReq = seekRequestAtomic.exchange (-1.0f);
    if (seekReq >= 0.0f && hasRef && refBuf->getNumSamples() > 0)
        slot.playhead = static_cast<int> (seekReq * static_cast<float> (refBuf->getNumSamples() - 1));

    const bool shouldPlayRef = dawSync ? isDawPlaying : (listenToB && refPlaying.load());

    int loopStartSample = 0;
    int loopEndSample = -1;
    if (hasRef && refBuf->getNumSamples() > 0)
    {
        const float ls = loopStartNormAtomic.load();
        const float le = loopEndNormAtomic.load();
        if (le > ls + 0.005f)
        {
            loopStartSample = static_cast<int> (ls * static_cast<float> (refBuf->getNumSamples() - 1));
            loopEndSample   = static_cast<int> (le * static_cast<float> (refBuf->getNumSamples()));

            // Always keep playhead inside active loop (even when paused)
            if (slot.playhead < loopStartSample || slot.playhead >= loopEndSample)
                slot.playhead = loopStartSample;
        }
    }

    abSwitcher.process (buffer, refBuf, slot.playhead, shouldPlayRef, listenToB, refGainLinear,
                        loopStartSample, loopEndSample);

    if (hasRef && isMixActive)
    {
        for (size_t b = 0; b < MonitorProcessor::kNumBands; ++b)
        {
            const float delta = juce::jlimit (-12.0f, 12.0f,
                lastMixBandDb[b] - slot.activeBandRelativeDb[b]);
            bandDeltaDbAtomics[b].store (delta);
        }
    }
    else if (! hasRef)
    {
        for (auto& d : bandDeltaDbAtomics)
            d.store (0.0f);
    }

    const auto bandSolo    = static_cast<MonitorProcessor::BandSolo> (
        static_cast<int> (apvts.getRawParameterValue (ParamIDs::bandSolo)->load()));
    const auto stereoMode  = static_cast<MonitorProcessor::StereoMode> (
        static_cast<int> (apvts.getRawParameterValue (ParamIDs::stereoMode)->load()));
    const auto speakerMode = static_cast<MonitorProcessor::SpeakerMode> (
        static_cast<int> (apvts.getRawParameterValue (ParamIDs::speakerMode)->load()));

    const float phaseCorr = monitorProcessor.analyzePhaseCorrelation (buffer);
    phaseCorrelationAtomic.store (phaseCorr);

    const int curTrackVer = getTrackVersion();
    if (curTrackVer != lastHintTrackVersion)
    {
        lastHintTrackVersion = curTrackVer;
        hintTracker.clearTonalHints();
    }

    if (! listenToB)
    {
        bool hintPlaying = isDawPlaying;
        double hintTimeSec = dawTimeSec;

        if (! hasHostPlayhead && isMixActive)
        {
            hintPlaying = true;
            hintTimeSec = fallbackPlayTimeSec;
            const double sr = currentSampleRate.load();
            if (sr > 0.0)
                fallbackPlayTimeSec += static_cast<double> (buffer.getNumSamples()) / sr;
        }

        if (hintPlaying && hintTimeSec >= 0.0)
        {
            const float blockPeakDb = isMixActive ? juce::Decibels::gainToDecibels (blockPeak, -70.0f) : -70.0f;
            const float effectivePhase = isMixActive ? phaseCorr : 1.0f;
            std::array<float, 4> currentDeltas {
                bandDeltaDbAtomics[0].load(),
                bandDeltaDbAtomics[1].load(),
                bandDeltaDbAtomics[2].load(),
                bandDeltaDbAtomics[3].load()
            };

            hintTracker.recordBlock (hintTimeSec,
                                     blockPeakDb,
                                     userSettings.getClipCeilingDb(),
                                     effectivePhase,
                                     userSettings.getPhaseWarnThreshold(),
                                     hasRef && isMixActive,
                                     currentDeltas,
                                     userSettings.getHintBandDeadbandDb());
        }
        else
        {
            hintTracker.flushPending();
        }
    }
    else
    {
        hintTracker.flushPending();
    }

    // 1-Click Streaming Penalty Preview (attenuates MY MIX A only; never boosts into clipping)
    const int streamMode = static_cast<int> (apvts.getRawParameterValue (ParamIDs::streamMode)->load());
    float penaltyDb = 0.0f;
    if (streamMode > 0 && liveMixLufs > -65.0f)
    {
        const float targetLufs = (streamMode == 1) ? userSettings.getSpotifyTargetLufs()
                               : (streamMode == 2) ? userSettings.getAppleTargetLufs()
                                                   : userSettings.getTiktokTargetLufs();
        penaltyDb = juce::jlimit (-24.0f, 0.0f, targetLufs - liveMixLufs);
    }
    streamPenaltyDbAtomic.store (penaltyDb);

    const float targetStreamLinear = (! listenToB && streamMode > 0)
                                         ? juce::Decibels::decibelsToGain (penaltyDb)
                                         : 1.0f;
    streamGain.setTargetValue (targetStreamLinear);

    if (streamGain.isSmoothing() || std::abs (targetStreamLinear - 1.0f) > 1e-4f)
    {
        const int numSamples  = buffer.getNumSamples();
        const int numChannels = juce::jmin (2, buffer.getNumChannels());
        for (int s = 0; s < numSamples; ++s)
        {
            const float g = streamGain.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.setSample (ch, s, buffer.getSample (ch, s) * g);
        }
    }

    monitorProcessor.process (buffer, bandSolo, stereoMode, speakerMode);

    if (hasRef && refBuf->getNumSamples() > 0)
        playheadProgressAtomics[static_cast<size_t> (slotIdx)].store (
            static_cast<float> (slot.playhead) / static_cast<float> (refBuf->getNumSamples()));
    else
        playheadProgressAtomics[static_cast<size_t> (slotIdx)].store (0.0f);
}

float ZeroBiasAudioProcessor::getBandDeltaDb (int bandIndex) const {
    if (bandIndex < 0 || bandIndex >= MonitorProcessor::kNumBands)
        return 0.0f;
    return bandDeltaDbAtomics[static_cast<size_t> (bandIndex)].load();
}

void ZeroBiasAudioProcessor::addSlot() {
    const int current = visibleSlotsAtomic.load();
    if (current < kNumSlots)
    {
        visibleSlotsAtomic.store (current + 1);
        trackVersionAtomic.fetch_add (1);
    }
}

void ZeroBiasAudioProcessor::selectSlot (int slotIndex) {
    const int maxIdx = juce::jmax (0, visibleSlotsAtomic.load() - 1);
    const int idx = juce::jlimit (0, maxIdx, slotIndex);
    activeSlotAtomic.store (idx);

    bool slotHasTrack = false;
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        const auto& slot = slots[static_cast<size_t> (idx)];
        slotHasTrack = (slot.track != nullptr);
        loopStartNormAtomic.store (slot.loopStartNorm);
        loopEndNormAtomic.store (slot.loopEndNorm);

        if (slotHasTrack && slot.track->buffer.getNumSamples() > 0)
        {
            playheadProgressAtomics[static_cast<size_t> (idx)].store (
                static_cast<float> (slot.playhead) / static_cast<float> (slot.track->buffer.getNumSamples()));
            refLufsAtomic.store (slot.activeLufs);
        }
        else
        {
            playheadProgressAtomics[static_cast<size_t> (idx)].store (0.0f);
            refLufsAtomic.store (-70.0f);
        }
    }

    if (! slotHasTrack)
    {
        refPlaying.store (false);
        if (auto* p = apvts.getParameter (ParamIDs::listenB))
            p->setValueNotifyingHost (0.0f);
    }

    trackVersionAtomic.fetch_add (1);
}

void ZeroBiasAudioProcessor::removeSlot (int slotIndex) {
    const int vis = visibleSlotsAtomic.load();
    if (vis <= 1 || slotIndex < 0 || slotIndex >= vis)
        return;

    int newActive = activeSlotAtomic.load();
    std::shared_ptr<ReferenceTrackData> oldTrack;
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        oldTrack = std::move (slots[static_cast<size_t> (slotIndex)].track);

        for (int i = slotIndex; i < vis - 1; ++i)
        {
            slots[static_cast<size_t> (i)] = std::move (slots[static_cast<size_t> (i + 1)]);
            playheadProgressAtomics[static_cast<size_t> (i)].store (
                playheadProgressAtomics[static_cast<size_t> (i + 1)].load());
        }

        slots[static_cast<size_t> (vis - 1)] = TrackSlot{};
        playheadProgressAtomics[static_cast<size_t> (vis - 1)].store (0.0f);
    }

    visibleSlotsAtomic.store (vis - 1);
    if (newActive >= vis - 1)
        newActive = vis - 2;
    else if (newActive > slotIndex)
        --newActive;

    selectSlot (newActive);
}

void ZeroBiasAudioProcessor::loadReferenceFile (int slotIndex, const juce::File& file) {
    auto loaded = referenceLoader.loadFile (file, currentSampleRate.load(),
                              userSettings.getCrossoverSubHz(),
                              userSettings.getCrossoverLowMidHz(),
                              userSettings.getCrossoverHighHz());
    if (loaded == nullptr)
        return;

    const int idx = juce::jlimit (0, kNumSlots - 1, slotIndex);
    if (idx >= visibleSlotsAtomic.load())
        visibleSlotsAtomic.store (idx + 1);

    std::shared_ptr<ReferenceTrackData> oldTrack;
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        auto& slot = slots[static_cast<size_t> (idx)];
        oldTrack = std::move (slot.track);
        slot.track = std::move (loaded);
        slot.activeLufs = slot.track->integratedLufs;
        slot.activeBandRelativeDb = slot.track->bandRelativeDb;
        slot.playhead = 0;
        slot.loopStartNorm = 0.0f;
        slot.loopEndNorm = 0.0f;
    }

    playheadProgressAtomics[static_cast<size_t> (idx)].store (0.0f);
    selectSlot (idx);
}

void ZeroBiasAudioProcessor::clearReferenceFile (int slotIndex) {
    const int idx = juce::jlimit (0, kNumSlots - 1, slotIndex);
    std::shared_ptr<ReferenceTrackData> oldTrack;
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        auto& slot = slots[static_cast<size_t> (idx)];
        oldTrack = std::move (slot.track);
        slot.playhead = 0;
        slot.loopStartNorm = 0.0f;
        slot.loopEndNorm = 0.0f;
    }

    playheadProgressAtomics[static_cast<size_t> (idx)].store (0.0f);

    if (idx == activeSlotAtomic.load())
    {
        lastValidMatchDb = 0.0f;
        refPlaying.store (false);
        loopStartNormAtomic.store (0.0f);
        loopEndNormAtomic.store (0.0f);
        appliedMatchDbAtomic.store (0.0f);
        refLufsAtomic.store (-70.0f);

        if (auto* p = apvts.getParameter (ParamIDs::listenB))
            p->setValueNotifyingHost (0.0f);
    }

    trackVersionAtomic.fetch_add (1);
}

bool ZeroBiasAudioProcessor::isSlotLoaded (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return false;
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return slots[static_cast<size_t> (slotIndex)].track != nullptr;
}

void ZeroBiasAudioProcessor::setLoopRegion (float startNorm, float endNorm, bool recomputeMetrics) {
    const float s = juce::jlimit (0.0f, 1.0f, std::min (startNorm, endNorm));
    const float e = juce::jlimit (0.0f, 1.0f, std::max (startNorm, endNorm));
    if (e - s < 0.01f)
    {
        clearLoopRegion();
        return;
    }

    const int idx = juce::jlimit (0, kNumSlots - 1, activeSlotAtomic.load());
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        slots[static_cast<size_t> (idx)].loopStartNorm = s;
        slots[static_cast<size_t> (idx)].loopEndNorm = e;
    }
    loopStartNormAtomic.store (s);
    loopEndNormAtomic.store (e);

    if (recomputeMetrics)
        recomputeSlotMetrics (idx);
}

void ZeroBiasAudioProcessor::clearLoopRegion() {
    const int idx = juce::jlimit (0, kNumSlots - 1, activeSlotAtomic.load());
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        auto& slot = slots[static_cast<size_t> (idx)];
        slot.loopStartNorm = 0.0f;
        slot.loopEndNorm = 0.0f;
        if (slot.track != nullptr)
        {
            slot.activeLufs = slot.track->integratedLufs;
            slot.activeBandRelativeDb = slot.track->bandRelativeDb;
            refLufsAtomic.store (slot.activeLufs);
        }
    }
    loopStartNormAtomic.store (0.0f);
    loopEndNormAtomic.store (0.0f);
    hintTracker.clearTonalHints();
}

void ZeroBiasAudioProcessor::recomputeSlotMetrics (int slotIndex) {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return;

    std::shared_ptr<ReferenceTrackData> trackCopy;
    float ls = 0.0f, le = 0.0f;
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        const auto& slot = slots[static_cast<size_t> (slotIndex)];
        trackCopy = slot.track;
        ls = slot.loopStartNorm;
        le = slot.loopEndNorm;
    }

    if (trackCopy == nullptr || trackCopy->buffer.getNumSamples() <= 0)
        return;

    const float subHz = userSettings.getCrossoverSubHz();
    const float lmHz  = userSettings.getCrossoverLowMidHz();
    const float hiHz  = userSettings.getCrossoverHighHz();

    float newLufs = trackCopy->integratedLufs;
    std::array<float, MonitorProcessor::kNumBands> newBands;

    if (le > ls + 0.005f)
    {
        const int total = trackCopy->buffer.getNumSamples();
        const int startSmp = static_cast<int> (ls * static_cast<float> (total - 1));
        const int lenSmp   = juce::jmax (1, static_cast<int> ((le - ls) * static_cast<float> (total)));
        newLufs  = LufsMeter::measureIntegratedLufs (trackCopy->buffer, trackCopy->sampleRate, startSmp, lenSmp);
        newBands = MonitorProcessor::measureTrackBandProfile (trackCopy->buffer, trackCopy->sampleRate, startSmp, lenSmp, subHz, lmHz, hiHz);
    }
    else
    {
        newBands = MonitorProcessor::measureTrackBandProfile (trackCopy->buffer, trackCopy->sampleRate, 0, -1, subHz, lmHz, hiHz);
    }

    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        auto& slot = slots[static_cast<size_t> (slotIndex)];
        if (slot.track == trackCopy)
        {
            slot.activeLufs = newLufs;
            slot.activeBandRelativeDb = newBands;
            if (slotIndex == activeSlotAtomic.load())
            {
                refLufsAtomic.store (newLufs);
                hintTracker.clearTonalHints();
            }
        }
    }
}

juce::String ZeroBiasAudioProcessor::getLoadedFileName (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return {};
    const juce::SpinLock::ScopedLockType lock (trackLock);
    const auto& slot = slots[static_cast<size_t> (slotIndex)];
    return slot.track != nullptr ? slot.track->fileName : "No reference loaded";
}

std::vector<float> ZeroBiasAudioProcessor::getWaveformPeaks (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return {};
    const juce::SpinLock::ScopedLockType lock (trackLock);
    const auto& slot = slots[static_cast<size_t> (slotIndex)];
    return slot.track != nullptr ? slot.track->waveformPeaks : std::vector<float>{};
}

double ZeroBiasAudioProcessor::getTrackDurationSeconds (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return 0.0;
    const juce::SpinLock::ScopedLockType lock (trackLock);
    const auto& slot = slots[static_cast<size_t> (slotIndex)];
    if (slot.track != nullptr && slot.track->sampleRate > 0.0)
        return static_cast<double> (slot.track->buffer.getNumSamples()) / slot.track->sampleRate;
    return 0.0;
}

float ZeroBiasAudioProcessor::getPlayheadProgress (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return 0.0f;
    return playheadProgressAtomics[static_cast<size_t> (slotIndex)].load();
}

float ZeroBiasAudioProcessor::getLoopStartNorm (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return 0.0f;
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return slots[static_cast<size_t> (slotIndex)].loopStartNorm;
}

float ZeroBiasAudioProcessor::getLoopEndNorm (int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= kNumSlots)
        return 0.0f;
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return slots[static_cast<size_t> (slotIndex)].loopEndNorm;
}

void ZeroBiasAudioProcessor::getStateInformation (juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.setProperty (StateIDs::schemaVersion, StateIDs::kCurrentSchemaVersion, nullptr);
    state.setProperty (StateIDs::visibleSlots, visibleSlotsAtomic.load(), nullptr);
    state.setProperty (StateIDs::activeSlot, activeSlotAtomic.load(), nullptr);
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        for (int i = 0; i < kNumSlots; ++i)
        {
            const auto& slot = slots[static_cast<size_t> (i)];
            const juce::String prefix = juce::String (StateIDs::slotPrefix) + juce::String (i) + "_";
            state.setProperty (prefix + StateIDs::slotPathSuffix, slot.track != nullptr ? slot.track->filePath : "", nullptr);
            state.setProperty (prefix + StateIDs::slotLoopStartSuffix, slot.loopStartNorm, nullptr);
            state.setProperty (prefix + StateIDs::slotLoopEndSuffix,   slot.loopEndNorm, nullptr);
        }
    }
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ZeroBiasAudioProcessor::setStateInformation (const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (tree);

    const int schemaVer = static_cast<int> (tree.getProperty (StateIDs::schemaVersion, 1));
    if (schemaVer < 2)
    {
        visibleSlotsAtomic.store (1);
        const juce::String savedPath = tree.getProperty (StateIDs::legacyRefFilePath).toString();
        if (savedPath.isNotEmpty() && juce::File (savedPath).existsAsFile())
            loadReferenceFile (0, juce::File (savedPath));

        const float ls = static_cast<float> (tree.getProperty (StateIDs::legacyLoopStart, 0.0));
        const float le = static_cast<float> (tree.getProperty (StateIDs::legacyLoopEnd, 0.0));
        if (le > ls)
            setLoopRegion (ls, le);
        return;
    }

    const int savedVis = juce::jlimit (1, kNumSlots, static_cast<int> (tree.getProperty (StateIDs::visibleSlots, 1)));
    visibleSlotsAtomic.store (savedVis);

    for (int i = 0; i < kNumSlots; ++i)
    {
        const juce::String prefix = juce::String (StateIDs::slotPrefix) + juce::String (i) + "_";
        const juce::String path = tree.getProperty (prefix + StateIDs::slotPathSuffix).toString();
        const float ls = static_cast<float> (tree.getProperty (prefix + StateIDs::slotLoopStartSuffix, 0.0));
        const float le = static_cast<float> (tree.getProperty (prefix + StateIDs::slotLoopEndSuffix, 0.0));

        if (i < savedVis && path.isNotEmpty() && juce::File (path).existsAsFile())
            loadReferenceFile (i, juce::File (path));
        else
            clearReferenceFile (i);

        if (le > ls && i < savedVis)
        {
            selectSlot (i);
            setLoopRegion (ls, le);
        }
    }

    selectSlot (static_cast<int> (tree.getProperty (StateIDs::activeSlot, 0)));
}

juce::AudioProcessorEditor* ZeroBiasAudioProcessor::createEditor() {
    return new ZeroBiasAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new ZeroBiasAudioProcessor();
}

void ZeroBiasAudioProcessor::recomputeAllSlotMetrics()
{
    for (int i = 0; i < kNumSlots; ++i)
        recomputeSlotMetrics (i);
}