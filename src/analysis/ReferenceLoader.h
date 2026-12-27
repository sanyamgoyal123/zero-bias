#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>
#include <array>

struct ReferenceTrackData
{
    juce::AudioBuffer<float> buffer;
    juce::String fileName;
    juce::String filePath;
    double sampleRate = 44100.0;
    float integratedLufs = -14.0f;
    std::vector<float> waveformPeaks; // 400 bars for UI drawing
    std::array<float, 4> bandRelativeDb { 0.0f, 0.0f, 0.0f, 0.0f };
};

class ReferenceLoader {
public:
    ReferenceLoader();

    std::shared_ptr<ReferenceTrackData> loadFile (const juce::File& file,
                                                  double targetSampleRate,
                                                  float subHz = 120.0f,
                                                  float lowMidHz = 500.0f,
                                                  float highHz = 4000.0f);

private:
    juce::AudioFormatManager formatManager;
};