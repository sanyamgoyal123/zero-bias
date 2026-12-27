#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <memory>

class UserSettings
{
public:
    struct Defaults
    {
        static constexpr float spotifyTargetLufs  = -14.0f;
        static constexpr float appleTargetLufs    = -16.0f;
        static constexpr float tiktokTargetLufs   = -14.0f;

        static constexpr float crossoverSubHz     = 120.0f;
        static constexpr float crossoverLowMidHz  = 500.0f;
        static constexpr float crossoverHighHz    = 4000.0f;

        static constexpr float clipCeilingDb      = -0.1f;
        static constexpr float clipHoldSec        = 2.0f;
        static constexpr float phaseWarnThreshold = -0.15f;

        static constexpr float hintBandDeadbandDb = 3.0f;
        static constexpr float abCrossfadeMs      = 10.0f;
    };

    UserSettings();
    ~UserSettings() = default;

    void loadFromDisk();
    void saveToDisk();
    void resetToDefaults();

    // Lock-free getters (safe on Audio & UI threads)
    float getSpotifyTargetLufs()  const { return spotifyTargetLufs.load(); }
    float getAppleTargetLufs()    const { return appleTargetLufs.load(); }
    float getTiktokTargetLufs()   const { return tiktokTargetLufs.load(); }

    float getCrossoverSubHz()     const { return crossoverSubHz.load(); }
    float getCrossoverLowMidHz()  const { return crossoverLowMidHz.load(); }
    float getCrossoverHighHz()    const { return crossoverHighHz.load(); }

    float getClipCeilingDb()      const { return clipCeilingDb.load(); }
    float getClipHoldSec()        const { return clipHoldSec.load(); }
    float getPhaseWarnThreshold() const { return phaseWarnThreshold.load(); }

    float getHintBandDeadbandDb() const { return hintBandDeadbandDb.load(); }
    float getAbCrossfadeMs()      const { return abCrossfadeMs.load(); }

    int   getVersion()            const { return version.load(); }

    // Setters (UI thread only; clamps, bumps version, saves to settings.xml)
    void setSpotifyTargetLufs  (float v);
    void setAppleTargetLufs    (float v);
    void setTiktokTargetLufs   (float v);

    void setCrossovers         (float subHz, float lowMidHz, float highHz);

    void setClipCeilingDb      (float v);
    void setClipHoldSec        (float v);
    void setPhaseWarnThreshold (float v);

    void setHintBandDeadbandDb (float v);
    void setAbCrossfadeMs      (float v);

private:
    std::unique_ptr<juce::PropertiesFile> propsFile;

    std::atomic<float> spotifyTargetLufs  { Defaults::spotifyTargetLufs };
    std::atomic<float> appleTargetLufs    { Defaults::appleTargetLufs };
    std::atomic<float> tiktokTargetLufs   { Defaults::tiktokTargetLufs };

    std::atomic<float> crossoverSubHz     { Defaults::crossoverSubHz };
    std::atomic<float> crossoverLowMidHz  { Defaults::crossoverLowMidHz };
    std::atomic<float> crossoverHighHz    { Defaults::crossoverHighHz };

    std::atomic<float> clipCeilingDb      { Defaults::clipCeilingDb };
    std::atomic<float> clipHoldSec        { Defaults::clipHoldSec };
    std::atomic<float> phaseWarnThreshold { Defaults::phaseWarnThreshold };

    std::atomic<float> hintBandDeadbandDb { Defaults::hintBandDeadbandDb };
    std::atomic<float> abCrossfadeMs      { Defaults::abCrossfadeMs };

    std::atomic<int>   version            { 0 };
};