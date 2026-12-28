#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ABSwitcher.h"
#include "dsp/LufsMeter.h"
#include "dsp/TruePeakMeter.h"
#include "dsp/MonitorProcessor.h"
#include "analysis/ReferenceLoader.h"
#include "analysis/HintTracker.h"
#include "core/UserSettings.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

class ZeroBiasAudioProcessor : public juce::AudioProcessor, private juce::AsyncUpdater {
public:
    static constexpr int kNumSlots = 4;

    ZeroBiasAudioProcessor();
    ~ZeroBiasAudioProcessor() override { cancelPendingUpdate();}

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

    // Multi-slot management (UI thread)
    int getVisibleSlots() const { return visibleSlotsAtomic.load(); }
    void addSlot();
    void removeSlot (int slotIndex);
    void selectSlot (int slotIndex);
    int getActiveSlot() const { return activeSlotAtomic.load(); }

    void loadReferenceFile (int slotIndex, const juce::File& file);
    void clearReferenceFile (int slotIndex);
    bool isSlotLoaded (int slotIndex) const;
    bool hasReferenceLoaded() const { return isSlotLoaded (activeSlotAtomic.load()); }

    juce::String getLoadedFileName (int slotIndex) const;
    std::vector<float> getWaveformPeaks (int slotIndex) const;
    double getTrackDurationSeconds (int slotIndex) const;
    float getPlayheadProgress (int slotIndex) const;
    float getLoopStartNorm (int slotIndex) const;
    float getLoopEndNorm (int slotIndex) const;

    void setRefPlaying (bool shouldPlay) { refPlaying.store (shouldPlay); }
    bool isRefPlaying() const { return refPlaying.load(); }
    void resetRefPlayhead() { resetRequested.store (true); }

    float getMixLufs() const { return mixLufsAtomic.load(); }
    float getRefLufs() const { return refLufsAtomic.load(); }
    float getAppliedMatchDb() const { return appliedMatchDbAtomic.load(); }
    void seekToNormalizedPosition (float normPos) { seekRequestAtomic.store (juce::jlimit (0.0f, 1.0f, normPos)); }
    void clearLoopRegion();
    int getTrackVersion() const { return trackVersionAtomic.load(); }
    float getBandDeltaDb (int bandIndex) const;
    float getMixPeakDb() const { return mixPeakDbAtomic.load(); }
    float getPhaseCorrelation() const { return phaseCorrelationAtomic.load(); }
    void setLoopRegion (float startNorm, float endNorm, bool recomputeMetrics = true);
    void recomputeSlotMetrics (int slotIndex);
    bool isMixClipping() const { return mixClippedAtomic.load(); }
    float getStreamPenaltyDb() const { return streamPenaltyDbAtomic.load(); }

    UserSettings& getUserSettings() { return userSettings; }
    const UserSettings& getUserSettings() const { return userSettings; }

    HintTracker& getHintTracker() { return hintTracker; }
    const HintTracker& getHintTracker() const { return hintTracker; }
    void recomputeAllSlotMetrics();

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void handleAsyncUpdate() override;

    struct TrackSlot
    {
        std::shared_ptr<ReferenceTrackData> track;
        int playhead = 0;
        float loopStartNorm = 0.0f;
        float loopEndNorm = 0.0f;
        float activeLufs = -70.0f;
        std::array<float, MonitorProcessor::kNumBands> activeBandRelativeDb { 0.0f, 0.0f, 0.0f, 0.0f };
    };

    ABSwitcher abSwitcher;
    ReferenceLoader referenceLoader;

    mutable juce::SpinLock trackLock;
    std::array<TrackSlot, kNumSlots> slots;

    std::atomic<int> visibleSlotsAtomic { 1 };
    std::atomic<int> activeSlotAtomic { 0 };
    int lastProcessedSlot = -1;

    std::atomic<double> currentSampleRate { 44100.0 };
    std::atomic<bool> refPlaying { false };
    std::atomic<bool> resetRequested { false };

    LufsMeter mixLufsMeter;
    std::atomic<float> mixLufsAtomic { -70.0f };
    std::atomic<float> refLufsAtomic { -70.0f };
    std::atomic<float> appliedMatchDbAtomic { 0.0f };
    float lastValidMatchDb = 0.0f;

    TruePeakMeter truePeakMeter;

    std::array<std::atomic<float>, kNumSlots> playheadProgressAtomics {};
    std::atomic<float> seekRequestAtomic { -1.0f };
    std::atomic<int> trackVersionAtomic { 0 };
    std::atomic<float> loopStartNormAtomic { 0.0f };
    std::atomic<float> loopEndNormAtomic { 0.0f };

    MonitorProcessor monitorProcessor;
    std::array<float, MonitorProcessor::kNumBands> lastMixBandDb { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<std::atomic<float>, MonitorProcessor::kNumBands> bandDeltaDbAtomics {};

    float smoothedMixPeakLinear = 0.0f;
    std::atomic<float> mixPeakDbAtomic { -70.0f };
    std::atomic<float> phaseCorrelationAtomic { 1.0f };
    int clipHoldSamples = 0;
    std::atomic<bool> mixClippedAtomic { false };

    UserSettings userSettings;
    int lastSettingsVersion = -1;

    HintTracker hintTracker;
    double fallbackPlayTimeSec = 0.0;
    int lastHintTrackVersion = -1;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> streamGain;
    std::atomic<float> streamPenaltyDbAtomic { 0.0f };
    double lastTransportTimeSec = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZeroBiasAudioProcessor)
};