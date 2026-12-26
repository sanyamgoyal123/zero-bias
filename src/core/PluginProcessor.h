#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ABSwitcher.h"
#include "analysis/ReferenceLoader.h"
#include "dsp/LufsMeter.h"
#include <atomic>
#include <memory>
#include <vector>

class ZeroBiasAudioProcessor : public juce::AudioProcessor {
public:
    ZeroBiasAudioProcessor();
    ~ZeroBiasAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int index) override { juce::ignoreUnused (index); }
    const juce::String getProgramName (int index) override { juce::ignoreUnused (index); return {}; }
    void changeProgramName (int index, const juce::String& newName) override { juce::ignoreUnused (index, newName); }

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Called from UI thread
    void loadReferenceFile (const juce::File& file);
    void clearReferenceFile();
    juce::String getLoadedFileName() const;
    void setRefPlaying (bool shouldPlay) { refPlaying.store (shouldPlay); }
    bool isRefPlaying() const { return refPlaying.load(); }
    bool hasReferenceLoaded() const;
    void resetRefPlayhead() { resetRequested.store (true); }

    float getMixLufs() const { return mixLufsAtomic.load(); }
    float getRefLufs() const { return refLufsAtomic.load(); }
    float getAppliedMatchDb() const { return appliedMatchDbAtomic.load(); }
    float getPlayheadProgress() const { return playheadProgressAtomic.load(); }
    void seekToNormalizedPosition (float normPos) { seekRequestAtomic.store (juce::jlimit (0.0f, 1.0f, normPos)); }
    void setLoopRegion (float startNorm, float endNorm);
    void clearLoopRegion();
    float getLoopStartNorm() const { return loopStartNormAtomic.load(); }
    float getLoopEndNorm() const   { return loopEndNormAtomic.load(); }
    int getTrackVersion() const { return trackVersionAtomic.load(); }
    std::vector<float> getWaveformPeaks() const;
    double getTrackDurationSeconds() const;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    ABSwitcher abSwitcher;
    ReferenceLoader referenceLoader;

    // Safe handoff between UI thread and Audio thread
    mutable juce::SpinLock trackLock;
    std::shared_ptr<ReferenceTrackData> currentTrack;
    std::vector<std::shared_ptr<ReferenceTrackData>> retiredTracks;

    int refPlayhead = 0;
    double currentSampleRate = 44100.0;
    std::atomic<bool> refPlaying { false };
    std::atomic<bool> resetRequested { false };

    LufsMeter mixLufsMeter;
    std::atomic<float> mixLufsAtomic { -70.0f };
    std::atomic<float> refLufsAtomic { -70.0f };
    std::atomic<float> appliedMatchDbAtomic { 0.0f };
    float lastValidMatchDb = 0.0f;
    std::atomic<float> playheadProgressAtomic { 0.0f };
    std::atomic<float> seekRequestAtomic { -1.0f };
    std::atomic<int> trackVersionAtomic { 0 };
    std::atomic<float> loopStartNormAtomic { 0.0f };
    std::atomic<float> loopEndNormAtomic { 0.0f }; // 0.0 == no loop active

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZeroBiasAudioProcessor)
};