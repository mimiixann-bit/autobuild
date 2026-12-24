#pragma once

#include "Config.hpp"
#include <string>

namespace ab::audio {

// Resolves the current level's song file path (custom or official GD track).
std::string resolveLevelSongPath(
    LevelEditorLayer* lel,
    std::string& outSongName,
    float& outSongOffsetSec
);

// Decodes an audio file (MP3, WAV, OGG, FLAC) via FMOD and extracts BPM, beats, and onsets.
bool analyzeAudioFile(
    const std::string& filePath,
    bool fromUpload,
    float offsetSec,
    SongAnalysis& outAnalysis,
    std::string& outError
);

// Generates a clean BPM-locked beat grid when no audio file is available.
SongAnalysis generateBpmGrid(
    float bpm,
    float offsetSec,
    float durationSec,
    const std::string& label
);

} // namespace ab::audio
