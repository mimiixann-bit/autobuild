#include "AudioAnalyzer.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>
#include <vector>

using namespace geode::prelude;

namespace ab::audio {

namespace {

float readSampleAsFloat(const uint8_t* data, FMOD_SOUND_FORMAT fmt) {
    switch (fmt) {
        case FMOD_SOUND_FORMAT_PCM8: {
            int8_t v = static_cast<int8_t>(data[0]);
            return static_cast<float>(v) / 128.0f;
        }
        case FMOD_SOUND_FORMAT_PCM16: {
            int16_t v = *reinterpret_cast<const int16_t*>(data);
            return static_cast<float>(v) / 32768.0f;
        }
        case FMOD_SOUND_FORMAT_PCM24: {
            int32_t v = (data[0]) | (data[1] << 8) | (static_cast<int8_t>(data[2]) << 16);
            return static_cast<float>(v) / 8388608.0f;
        }
        case FMOD_SOUND_FORMAT_PCM32: {
            int32_t v = *reinterpret_cast<const int32_t*>(data);
            return static_cast<float>(v) / 2147483648.0f;
        }
        case FMOD_SOUND_FORMAT_PCMFLOAT: {
            return *reinterpret_cast<const float*>(data);
        }
        default:
            return 0.0f;
    }
}

float estimateBpmFromFlux(const std::vector<float>& flux, float frameRate) {
    if (flux.size() < 40) return 128.0f;

    // Test BPMs from 75 to 195
    float bestBpm = 128.0f;
    double bestScore = -1.0;

    // Use up to first 60 seconds for fast, accurate BPM estimation
    const size_t maxFrames = std::min<size_t>(flux.size(), static_cast<size_t>(frameRate * 60.0f));

    for (int bpm = 75; bpm <= 195; ++bpm) {
        float periodFrames = (60.0f / static_cast<float>(bpm)) * frameRate;
        int lag = static_cast<int>(std::lround(periodFrames));
        if (lag <= 1 || static_cast<size_t>(lag) >= maxFrames) continue;

        double corr = 0.0;
        size_t count = maxFrames - lag;
        for (size_t i = 0; i < count; ++i) {
            corr += static_cast<double>(flux[i]) * static_cast<double>(flux[i + lag]);
        }
        corr /= static_cast<double>(count);

        // Slight preference for common EDM/GD tempos (115-165 BPM) to avoid half/double-time errors
        double weight = 1.0;
        if (bpm >= 110 && bpm <= 170) weight = 1.08;
        if (corr * weight > bestScore) {
            bestScore = corr * weight;
            bestBpm = static_cast<float>(bpm);
        }
    }

    return bestBpm;
}

} // namespace

std::string resolveLevelSongPath(
    LevelEditorLayer* lel,
    std::string& outSongName,
    float& outSongOffsetSec
) {
    outSongName = "Unknown Song";
    outSongOffsetSec = 0.0f;
    if (!lel) return {};

    if (lel->m_levelSettings) {
        outSongOffsetSec = lel->m_levelSettings->m_songOffset;
    }

    auto* level = lel->m_level;
    if (!level) return {};

    if (level->m_songID > 0) {
        outSongName = fmt::format("Song #{}", level->m_songID);
        if (auto* mdm = MusicDownloadManager::sharedState()) {
            std::string p = mdm->pathForSong(level->m_songID);
            if (!p.empty() && std::filesystem::exists(p)) {
                return p;
            }
        }
    } else {
        std::string fname = LevelTools::getAudioFileName(level->m_audioTrack);
        outSongName = LevelTools::getAudioTitle(level->m_audioTrack);
        if (!fname.empty()) {
            std::string full = CCFileUtils::sharedFileUtils()->fullPathForFilename(fname.c_str(), false);
            #ifdef GEODE_IS_ANDROID
            if (full.starts_with("assets/")) return "file:///android_asset/" + full.substr(7);
#endif
            if (!full.empty() && std::filesystem::exists(full)) {
                return full;
            }
        }
    }

    return {};
}

bool analyzeAudioFile(
    const std::string& filePath,
    bool fromUpload,
    float offsetSec,
    SongAnalysis& outAnalysis,
    std::string& outError
) {
    bool isAsset = filePath.starts_with("file:///android_asset/");
    if (filePath.empty() || (!isAsset && !std::filesystem::exists(filePath))) {
        outError = tr("File lagu tidak ditemukan.", "Song file not found.");
        return false;
    }

    auto* engine = FMODAudioEngine::sharedEngine();
    if (!engine || !engine->m_system) {
        outError = tr("FMOD Audio Engine tidak tersedia.", "FMOD Audio Engine unavailable.");
        return false;
    }

    FMOD::Sound* sound = nullptr;
    FMOD_RESULT res = engine->m_system->createSound(
        filePath.c_str(),
        FMOD_CREATESAMPLE,
        nullptr,
        &sound
    );
    if (res != FMOD_OK || !sound) {
        outError = tr("Gagal membaca file audio (format tidak didukung).", "Failed to decode audio file.");
        return false;
    }

    FMOD_SOUND_TYPE sType = FMOD_SOUND_TYPE_UNKNOWN;
    FMOD_SOUND_FORMAT sFmt = FMOD_SOUND_FORMAT_NONE;
    int channels = 0;
    int bits = 0;
    unsigned int pcmLen = 0;
    unsigned int byteLen = 0;
    float sampleRate = 44100.0f;

    sound->getFormat(&sType, &sFmt, &channels, &bits);
    sound->getLength(&pcmLen, FMOD_TIMEUNIT_PCM);
    sound->getLength(&byteLen, FMOD_TIMEUNIT_PCMBYTES);
    sound->getDefaults(&sampleRate, nullptr);

    if (channels <= 0 || bits <= 0 || pcmLen == 0 || byteLen == 0 || sampleRate <= 100.0f) {
        sound->release();
        outError = tr("Metadata audio tidak valid.", "Invalid audio metadata.");
        return false;
    }

    void* ptr1 = nullptr;
    void* ptr2 = nullptr;
    unsigned int len1 = 0;
    unsigned int len2 = 0;
    res = sound->lock(0, byteLen, &ptr1, &ptr2, &len1, &len2);
    if (res != FMOD_OK || !ptr1) {
        sound->release();
        outError = tr("Gagal mengunci buffer PCM audio.", "Failed to lock audio PCM buffer.");
        return false;
    }

    const int bytesPerSample = bits / 8;
    const int frameBytes = bytesPerSample * channels;
    const size_t totalFrames = len1 / static_cast<size_t>(frameBytes);

    // 20ms analysis window (50 Hz)
    const size_t hop = std::max<size_t>(1, static_cast<size_t>(sampleRate * 0.02f));
    const float frameRate = sampleRate / static_cast<float>(hop);
    const uint8_t* raw = static_cast<const uint8_t*>(ptr1);

    std::vector<float> rms;
    rms.reserve(totalFrames / hop + 1);

    for (size_t i = 0; i + hop <= totalFrames; i += hop) {
        double sumSq = 0.0;
        for (size_t j = 0; j < hop; ++j) {
            size_t base = (i + j) * static_cast<size_t>(frameBytes);
            float mono = 0.0f;
            for (int c = 0; c < channels; ++c) {
                mono += readSampleAsFloat(raw + base + static_cast<size_t>(c * bytesPerSample), sFmt);
            }
            mono /= static_cast<float>(channels);
            sumSq += static_cast<double>(mono) * static_cast<double>(mono);
        }
        float val = static_cast<float>(std::sqrt(sumSq / static_cast<double>(hop)));
        rms.push_back(std::log1p(val * 25.0f));
    }

    sound->unlock(ptr1, ptr2, len1, len2);
    sound->release();

    if (rms.size() < 10) {
        outError = tr("Durasi lagu terlalu pendek.", "Song duration is too short.");
        return false;
    }

    // Compute positive energy flux
    std::vector<float> flux(rms.size(), 0.0f);
    for (size_t i = 1; i < rms.size(); ++i) {
        flux[i] = std::max(0.0f, rms[i] - rms[i - 1]);
    }

    // Adaptive local threshold onset detection (1.0s sliding window, min 120ms spacing)
    const int winHalf = static_cast<int>(frameRate * 0.5f);
    const float minGapSec = 0.12f;
    float lastOnset = -1.0f;

    outAnalysis = SongAnalysis{};
    outAnalysis.loaded = true;
    outAnalysis.fromUpload = fromUpload;
    outAnalysis.songPath = filePath;
    outAnalysis.songName = std::filesystem::path(filePath).filename().string();
    outAnalysis.durationSec = static_cast<float>(pcmLen) / sampleRate;
    outAnalysis.offsetSec = offsetSec;
    outAnalysis.bpm = estimateBpmFromFlux(flux, frameRate);

    for (size_t i = 2; i + 2 < flux.size(); ++i) {
        // Local peak check
        if (flux[i] < flux[i - 1] || flux[i] < flux[i + 1]) continue;

        size_t s0 = (i > static_cast<size_t>(winHalf)) ? i - winHalf : 0;
        size_t s1 = std::min(flux.size(), i + winHalf + 1);
        double mean = 0.0;
        for (size_t k = s0; k < s1; ++k) mean += flux[k];
        mean /= static_cast<double>(s1 - s0);

        double var = 0.0;
        for (size_t k = s0; k < s1; ++k) {
            double d = flux[k] - mean;
            var += d * d;
        }
        double stddev = std::sqrt(var / static_cast<double>(s1 - s0));
        double thresh = mean + 1.25 * stddev + 0.015;

        if (flux[i] > thresh) {
            float t = static_cast<float>(i) / frameRate;
            if (lastOnset < 0.0f || (t - lastOnset) >= minGapSec) {
                outAnalysis.onsetTimes.push_back(t);
                outAnalysis.onsetEnergies.push_back(std::clamp(rms[i] / 2.5f, 0.2f, 1.0f));
                lastOnset = t;
            }
        }
    }

    // Build regular beat grid aligned to estimated BPM & strongest initial transient
    float beatPeriod = 60.0f / outAnalysis.bpm;
    float phase = offsetSec;
    if (!outAnalysis.onsetTimes.empty() && outAnalysis.onsetTimes[0] < 4.0f) {
        phase = std::fmod(outAnalysis.onsetTimes[0], beatPeriod);
    }
    for (float t = phase; t < outAnalysis.durationSec; t += beatPeriod) {
        if (t >= 0.0f) {
            outAnalysis.beatTimes.push_back(t);
        }
    }

    return true;
}

SongAnalysis generateBpmGrid(
    float bpm,
    float offsetSec,
    float durationSec,
    const std::string& label
) {
    SongAnalysis res;
    res.loaded = true;
    res.fromUpload = false;
    res.songName = label;
    res.bpm = std::clamp(bpm, 40.0f, 300.0f);
    res.offsetSec = offsetSec;
    res.durationSec = std::max(10.0f, durationSec);

    float period = 60.0f / res.bpm;
    for (float t = std::max(0.0f, offsetSec); t < res.durationSec; t += period) {
        res.beatTimes.push_back(t);
        res.onsetTimes.push_back(t);
        res.onsetEnergies.push_back(0.75f);
    }
    return res;
}

} // namespace ab::audio
