#include "core/UserSettings.h"

namespace
{
    juce::PropertiesFile::Options makeOptions()
    {
        juce::PropertiesFile::Options opts;
        opts.applicationName     = "settings";
        opts.folderName          = "ZeroBias";
        opts.filenameSuffix      = ".xml";
        opts.osxLibrarySubFolder = "Application Support";
        return opts;
    }
}

UserSettings::UserSettings()
    : propsFile (std::make_unique<juce::PropertiesFile> (makeOptions()))
{
    loadFromDisk();
    if (propsFile != nullptr && ! propsFile->getFile().existsAsFile())
        saveToDisk();
}

void UserSettings::loadFromDisk()
{
    if (propsFile == nullptr)
        return;

    spotifyTargetLufs.store  (juce::jlimit (-24.0f, -6.0f, static_cast<float> (propsFile->getDoubleValue ("spotifyTargetLufs",  Defaults::spotifyTargetLufs))));
    appleTargetLufs.store    (juce::jlimit (-24.0f, -6.0f, static_cast<float> (propsFile->getDoubleValue ("appleTargetLufs",    Defaults::appleTargetLufs))));
    tiktokTargetLufs.store   (juce::jlimit (-24.0f, -6.0f, static_cast<float> (propsFile->getDoubleValue ("tiktokTargetLufs",   Defaults::tiktokTargetLufs))));

    const float sub = juce::jlimit (40.0f,       250.0f,   static_cast<float> (propsFile->getDoubleValue ("crossoverSubHz",    Defaults::crossoverSubHz)));
    const float lm  = juce::jlimit (sub + 50.0f, 1500.0f,  static_cast<float> (propsFile->getDoubleValue ("crossoverLowMidHz", Defaults::crossoverLowMidHz)));
    const float hi  = juce::jlimit (lm + 200.0f, 10000.0f, static_cast<float> (propsFile->getDoubleValue ("crossoverHighHz",   Defaults::crossoverHighHz)));
    crossoverSubHz.store (sub);
    crossoverLowMidHz.store (lm);
    crossoverHighHz.store (hi);

    clipCeilingDb.store      (juce::jlimit (-3.0f,  0.0f,  static_cast<float> (propsFile->getDoubleValue ("clipCeilingDb",      Defaults::clipCeilingDb))));
    clipHoldSec.store        (juce::jlimit (0.5f,   5.0f,  static_cast<float> (propsFile->getDoubleValue ("clipHoldSec",        Defaults::clipHoldSec))));
    phaseWarnThreshold.store (juce::jlimit (-0.5f,  0.2f,  static_cast<float> (propsFile->getDoubleValue ("phaseWarnThreshold", Defaults::phaseWarnThreshold))));
    hintBandDeadbandDb.store (juce::jlimit (1.0f,   6.0f,  static_cast<float> (propsFile->getDoubleValue ("hintBandDeadbandDb", Defaults::hintBandDeadbandDb))));
    abCrossfadeMs.store      (juce::jlimit (2.0f,   50.0f, static_cast<float> (propsFile->getDoubleValue ("abCrossfadeMs",      Defaults::abCrossfadeMs))));

    version.fetch_add (1);
}

void UserSettings::saveToDisk()
{
    if (propsFile == nullptr)
        return;

    propsFile->setValue ("spotifyTargetLufs",  static_cast<double> (spotifyTargetLufs.load()));
    propsFile->setValue ("appleTargetLufs",    static_cast<double> (appleTargetLufs.load()));
    propsFile->setValue ("tiktokTargetLufs",   static_cast<double> (tiktokTargetLufs.load()));
    propsFile->setValue ("crossoverSubHz",     static_cast<double> (crossoverSubHz.load()));
    propsFile->setValue ("crossoverLowMidHz",  static_cast<double> (crossoverLowMidHz.load()));
    propsFile->setValue ("crossoverHighHz",    static_cast<double> (crossoverHighHz.load()));
    propsFile->setValue ("clipCeilingDb",      static_cast<double> (clipCeilingDb.load()));
    propsFile->setValue ("clipHoldSec",        static_cast<double> (clipHoldSec.load()));
    propsFile->setValue ("phaseWarnThreshold", static_cast<double> (phaseWarnThreshold.load()));
    propsFile->setValue ("hintBandDeadbandDb", static_cast<double> (hintBandDeadbandDb.load()));
    propsFile->setValue ("abCrossfadeMs",      static_cast<double> (abCrossfadeMs.load()));
    propsFile->save();
}

void UserSettings::resetToDefaults()
{
    spotifyTargetLufs.store  (Defaults::spotifyTargetLufs);
    appleTargetLufs.store    (Defaults::appleTargetLufs);
    tiktokTargetLufs.store   (Defaults::tiktokTargetLufs);
    crossoverSubHz.store     (Defaults::crossoverSubHz);
    crossoverLowMidHz.store  (Defaults::crossoverLowMidHz);
    crossoverHighHz.store    (Defaults::crossoverHighHz);
    clipCeilingDb.store      (Defaults::clipCeilingDb);
    clipHoldSec.store        (Defaults::clipHoldSec);
    phaseWarnThreshold.store (Defaults::phaseWarnThreshold);
    hintBandDeadbandDb.store (Defaults::hintBandDeadbandDb);
    abCrossfadeMs.store      (Defaults::abCrossfadeMs);

    version.fetch_add (1);
    saveToDisk();
}

void UserSettings::setSpotifyTargetLufs (float v)  { spotifyTargetLufs.store  (juce::jlimit (-24.0f, -6.0f, v)); version.fetch_add (1); saveToDisk(); }
void UserSettings::setAppleTargetLufs (float v)    { appleTargetLufs.store    (juce::jlimit (-24.0f, -6.0f, v)); version.fetch_add (1); saveToDisk(); }
void UserSettings::setTiktokTargetLufs (float v)   { tiktokTargetLufs.store   (juce::jlimit (-24.0f, -6.0f, v)); version.fetch_add (1); saveToDisk(); }

void UserSettings::setCrossovers (float subHz, float lowMidHz, float highHz)
{
    const float sub = juce::jlimit (40.0f,       250.0f,   subHz);
    const float lm  = juce::jlimit (sub + 50.0f, 1500.0f,  lowMidHz);
    const float hi  = juce::jlimit (lm + 200.0f, 10000.0f, highHz);
    crossoverSubHz.store (sub);
    crossoverLowMidHz.store (lm);
    crossoverHighHz.store (hi);
    version.fetch_add (1);
    saveToDisk();
}

void UserSettings::setClipCeilingDb (float v)      { clipCeilingDb.store      (juce::jlimit (-3.0f,  0.0f,  v)); version.fetch_add (1); saveToDisk(); }
void UserSettings::setClipHoldSec (float v)        { clipHoldSec.store        (juce::jlimit (0.5f,   5.0f,  v)); version.fetch_add (1); saveToDisk(); }
void UserSettings::setPhaseWarnThreshold (float v) { phaseWarnThreshold.store (juce::jlimit (-0.5f,  0.2f,  v)); version.fetch_add (1); saveToDisk(); }
void UserSettings::setHintBandDeadbandDb (float v) { hintBandDeadbandDb.store (juce::jlimit (1.0f,   6.0f,  v)); version.fetch_add (1); saveToDisk(); }
void UserSettings::setAbCrossfadeMs (float v)      { abCrossfadeMs.store      (juce::jlimit (2.0f,   50.0f, v)); version.fetch_add (1); saveToDisk(); }