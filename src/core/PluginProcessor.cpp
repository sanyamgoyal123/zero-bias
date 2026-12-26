#include "core/PluginProcessor.h"
#include "ui/PluginEditor.h"

ZeroBiasAudioProcessor::ZeroBiasAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ZeroBiasState", createParameterLayout()) {
}

juce::AudioProcessorValueTreeState::ParameterLayout ZeroBiasAudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "listen_b", 1 }, "Listen to Reference (B)", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "auto_match", 1 }, "Auto Volume Match", true));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "daw_sync", 1 }, "Sync to DAW Transport", true));
    return { params.begin(), params.end() };
}

void ZeroBiasAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock) {
    juce::ignoreUnused (samplesPerBlock);
    currentSampleRate = sampleRate;
    abSwitcher.prepare (sampleRate);
    mixLufsMeter.prepare (sampleRate);
}

void ZeroBiasAudioProcessor::releaseResources() {}

bool ZeroBiasAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

void ZeroBiasAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer& midiMessages) {
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const bool listenToB = apvts.getRawParameterValue ("listen_b")->load() > 0.5f;
    const bool autoMatch = apvts.getRawParameterValue ("auto_match")->load() > 0.5f;

    // 1. Check if FL Studio is actually sending audio (> -60 dBFS)
    const float blockPeak = buffer.getMagnitude (0, buffer.getNumSamples());
    const bool isMixActive = (blockPeak > 0.001f);

    float liveMixLufs = mixLufsAtomic.load();
    if (isMixActive)
    {
        liveMixLufs = mixLufsMeter.processBlock (buffer);
        mixLufsAtomic.store (liveMixLufs);
    }

    // 2. Safely access reference track
    const juce::SpinLock::ScopedTryLockType lock (trackLock);
    const bool hasRef = (lock.isLocked() && currentTrack != nullptr);
    const juce::AudioBuffer<float>* refBuf = hasRef ? &currentTrack->buffer : nullptr;
    const float refLufs = hasRef ? currentTrack->integratedLufs : -70.0f;
    refLufsAtomic.store (refLufs);

    // 3. Update Auto-Match offset ONLY while mix is active; otherwise hold last valid offset
    if (hasRef && isMixActive && liveMixLufs > -45.0f && refLufs > -55.0f)
        lastValidMatchDb = juce::jlimit (-24.0f, 12.0f, liveMixLufs - refLufs);

    const float matchDb = (autoMatch && hasRef) ? lastValidMatchDb : 0.0f;
    appliedMatchDbAtomic.store (matchDb);
    const float refGainLinear = juce::Decibels::decibelsToGain (matchDb);

    const bool dawSync = apvts.getRawParameterValue ("daw_sync")->load() > 0.5f;

    // Handle Reset or Click-to-Scrub requests safely on the audio thread
    if (resetRequested.exchange (false))
        refPlayhead = 0;

    const float seekReq = seekRequestAtomic.exchange (-1.0f);
    if (seekReq >= 0.0f && hasRef && refBuf->getNumSamples() > 0)
    {
        const float ls = loopStartNormAtomic.load();
        const float le = loopEndNormAtomic.load();
        float targetNorm = seekReq;
        if (le > ls + 0.005f && (seekReq < ls || seekReq >= le))
            targetNorm = ls;

        refPlayhead = static_cast<int> (targetNorm * static_cast<float> (refBuf->getNumSamples() - 1));
    }

    // Free mode: play only while on B and not manually paused.
    // Sync mode: follow FL Studio's Play/Stop transport.
    bool shouldPlayRef = listenToB && refPlaying.load();
    if (dawSync)
    {
        shouldPlayRef = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                shouldPlayRef = pos->getIsPlaying();
    }
    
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
            if (refPlayhead < loopStartSample || refPlayhead >= loopEndSample)
                refPlayhead = loopStartSample;
        }
    }

    abSwitcher.process (buffer, refBuf, refPlayhead, shouldPlayRef, listenToB, refGainLinear,
                        loopStartSample, loopEndSample);

    // Publish playhead position (0.0 to 1.0) for the UI
    if (hasRef && refBuf->getNumSamples() > 0)
        playheadProgressAtomic.store (static_cast<float> (refPlayhead) / static_cast<float> (refBuf->getNumSamples()));
    else
        playheadProgressAtomic.store (0.0f);
}

void ZeroBiasAudioProcessor::loadReferenceFile (const juce::File& file) {
    auto loaded = referenceLoader.loadFile (file, currentSampleRate);
    if (loaded == nullptr)
        return;

    // Swap pointer quickly; keep old track alive in retiredTracks so audio thread never frees memory
    const juce::SpinLock::ScopedLockType lock (trackLock);
    if (currentTrack != nullptr)
        retiredTracks.push_back (currentTrack);
    currentTrack = std::move (loaded);
    refPlayhead = 0;
    clearLoopRegion();
    trackVersionAtomic.fetch_add (1);
}

void ZeroBiasAudioProcessor::clearReferenceFile() {
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        if (currentTrack != nullptr)
            retiredTracks.push_back (currentTrack);
        currentTrack = nullptr;
        refPlayhead = 0;
        lastValidMatchDb = 0.0f;
    }

    clearLoopRegion();
    refPlaying.store (false);
    playheadProgressAtomic.store (0.0f);
    appliedMatchDbAtomic.store (0.0f);
    refLufsAtomic.store (-70.0f);

    if (auto* p = apvts.getParameter ("listen_b"))
        p->setValueNotifyingHost (0.0f);

    trackVersionAtomic.fetch_add (1);
}

void ZeroBiasAudioProcessor::setLoopRegion (float startNorm, float endNorm) {
    const float s = juce::jlimit (0.0f, 1.0f, std::min (startNorm, endNorm));
    const float e = juce::jlimit (0.0f, 1.0f, std::max (startNorm, endNorm));
    if (e - s < 0.01f)
    {
        clearLoopRegion();
        return;
    }
    loopStartNormAtomic.store (s);
    loopEndNormAtomic.store (e);
}

void ZeroBiasAudioProcessor::clearLoopRegion() {
    loopStartNormAtomic.store (0.0f);
    loopEndNormAtomic.store (0.0f);
}

juce::String ZeroBiasAudioProcessor::getLoadedFileName() const {
    return currentTrack != nullptr ? currentTrack->fileName : "No reference loaded";
}

bool ZeroBiasAudioProcessor::hasReferenceLoaded() const {
    return currentTrack != nullptr;
}

std::vector<float> ZeroBiasAudioProcessor::getWaveformPeaks() const {
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return currentTrack != nullptr ? currentTrack->waveformPeaks : std::vector<float>{};
}

double ZeroBiasAudioProcessor::getTrackDurationSeconds() const {
    const juce::SpinLock::ScopedLockType lock (trackLock);
    if (currentTrack != nullptr && currentTrack->sampleRate > 0.0)
        return static_cast<double> (currentTrack->buffer.getNumSamples()) / currentTrack->sampleRate;
    return 0.0;
}

void ZeroBiasAudioProcessor::getStateInformation (juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.setProperty ("schemaVersion", 1, nullptr);
    state.setProperty ("loopStart", loopStartNormAtomic.load(), nullptr);
    state.setProperty ("loopEnd",   loopEndNormAtomic.load(), nullptr);
    {
        const juce::SpinLock::ScopedLockType lock (trackLock);
        if (currentTrack != nullptr)
            state.setProperty ("refFilePath", currentTrack->filePath, nullptr);
    }
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ZeroBiasAudioProcessor::setStateInformation (const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        apvts.replaceState (tree);

        const juce::String savedPath = tree.getProperty ("refFilePath").toString();
        if (savedPath.isNotEmpty())
        {
            juce::File f (savedPath);
            if (f.existsAsFile())
                loadReferenceFile (f);
        }

        const float ls = static_cast<float> (tree.getProperty ("loopStart", 0.0));
        const float le = static_cast<float> (tree.getProperty ("loopEnd", 0.0));
        if (le > ls)
            setLoopRegion (ls, le);
    }
}

juce::AudioProcessorEditor* ZeroBiasAudioProcessor::createEditor() {
    return new ZeroBiasAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new ZeroBiasAudioProcessor();
}