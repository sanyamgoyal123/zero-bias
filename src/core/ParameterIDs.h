#pragma once

// ============================================================================
// LOCKED BACKWARD-COMPATIBILITY IDENTIFIERS (v1.0+)
// ============================================================================
// DO NOT rename, delete, or change the string values below after release.
// DAWs (FL Studio, Logic, Reaper, Ableton) bind saved automation lanes and
// project state directly to these exact strings.
//
// For future v2.0+ parameters, ONLY append new constants here.
// ============================================================================

namespace ParamIDs
{
    inline constexpr int kVersionHint = 1;

    inline constexpr const char* listenB     = "listen_b";
    inline constexpr const char* autoMatch   = "auto_match";
    inline constexpr const char* dawSync     = "daw_sync";
    inline constexpr const char* bandSolo    = "band_solo";
    inline constexpr const char* stereoMode  = "stereo_mode";
    inline constexpr const char* speakerMode = "speaker_mode";
    inline constexpr const char* refTrim     = "ref_trim";
    inline constexpr const char* streamMode  = "stream_mode";
}

namespace StateIDs
{
    inline constexpr int kCurrentSchemaVersion = 2;

    inline constexpr const char* root          = "ZeroBiasState";
    inline constexpr const char* schemaVersion = "schemaVersion";
    inline constexpr const char* visibleSlots  = "visibleSlots";
    inline constexpr const char* activeSlot    = "activeSlot";

    // Per-slot property suffixes ("slot0_path", "slot0_loopStart", etc.)
    inline constexpr const char* slotPrefix          = "slot";
    inline constexpr const char* slotPathSuffix      = "path";
    inline constexpr const char* slotLoopStartSuffix = "loopStart";
    inline constexpr const char* slotLoopEndSuffix   = "loopEnd";

    // Legacy v1 state keys (kept for v1 -> v2 project migration)
    inline constexpr const char* legacyRefFilePath = "refFilePath";
    inline constexpr const char* legacyLoopStart   = "loopStart";
    inline constexpr const char* legacyLoopEnd     = "loopEnd";
}