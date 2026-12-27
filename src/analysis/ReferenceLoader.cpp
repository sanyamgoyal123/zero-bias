#include "analysis/ReferenceLoader.h"
#include "dsp/LufsMeter.h"
#include "dsp/MonitorProcessor.h"

ReferenceLoader::ReferenceLoader() {
    // Registers WAV, AIFF, FLAC, OGG, and macOS CoreAudio (MP3/M4A)
    formatManager.registerBasicFormats();
}

std::shared_ptr<ReferenceTrackData> ReferenceLoader::loadFile (const juce::File& file,
                                                               double targetSampleRate,
                                                                float subHz,
                                                                float lowMidHz,
                                                                float highHz) {
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return nullptr;

    const int numChannels = juce::jmin (2, static_cast<int> (reader->numChannels));
    const int srcSamples  = static_cast<int> (reader->lengthInSamples);

    juce::AudioBuffer<float> rawBuffer (numChannels, srcSamples);
    reader->read (&rawBuffer, 0, srcSamples, 0, true, true);

    auto data = std::make_shared<ReferenceTrackData>();
    data->fileName = file.getFileName();
    data->filePath = file.getFullPathName();
    data->sampleRate = targetSampleRate;

    // Resample offline if the file's sample rate doesn't match the DAW
    if (std::abs (reader->sampleRate - targetSampleRate) > 1.0 && targetSampleRate > 0.0) {
        const double ratio = reader->sampleRate / targetSampleRate;
        const int outSamples = static_cast<int> (std::ceil (srcSamples / ratio));
        data->buffer.setSize (numChannels, outSamples);

        for (int ch = 0; ch < numChannels; ++ch) {
            juce::LagrangeInterpolator resampler;
            resampler.process (ratio,
                               rawBuffer.getReadPointer (ch),
                               data->buffer.getWritePointer (ch),
                               outSamples);
        }
    } else {
        data->buffer = std::move (rawBuffer);
    }

    data->integratedLufs = LufsMeter::measureIntegratedLufs (data->buffer, targetSampleRate);
    data->bandRelativeDb = MonitorProcessor::measureTrackBandProfile (data->buffer, targetSampleRate, 0, -1, subHz, lowMidHz, highHz);
    // Build 400 normalized peak bars for the UI waveform display
    constexpr int numBins = 400;
    data->waveformPeaks.assign (numBins, 0.0f);
    const int totalSamples = data->buffer.getNumSamples();
    const int binSize = juce::jmax (1, totalSamples / numBins);

    for (int b = 0; b < numBins; ++b) {
        const int start = b * binSize;
        const int len = juce::jmin (binSize, totalSamples - start);
        if (len > 0)
            data->waveformPeaks[static_cast<size_t> (b)] = data->buffer.getMagnitude (start, len);
    }
    return data;
}