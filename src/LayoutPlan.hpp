// Pure layout planner (no Geode types) so it can be tested on its own.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace ab::plan {

// Modes: 0 Cube, 1 Ship, 2 Ball, 3 Wave, 4 UFO, 5 Robot, 6 Spider, 7 Mixed
enum class Kind { Block, Spike, Pad, Portal, Marker };
struct Item { Kind kind; float x, y; bool flipped = false; int mode = 0; };
struct Segment { float x, speed; };   // speed applies from x onward

struct Params {
    float startX = 300, endX = 2700, speed = 311.58f;
    float levelSpeed = 311.58f, songOffset = 0;
    std::vector<Segment> before;      // existing speed portals, sorted by x
    bool portals = true, pads = true, markers = true;
    int mode = 0, diff = 1;
    uint32_t seed = 1;
};

// Song time at which the player reaches x, honouring earlier speed portals.
inline float timeAt(float x, Params const& p) {
    float t = p.songOffset, at = 0, v = p.levelSpeed;
    for (auto const& s : p.before) {
        if (s.x >= x) break;
        t += std::max(0.f, s.x - at) / v;
        at = std::max(at, s.x);
        v = s.speed;
    }
    return t + (x - at) / v;
}

inline std::vector<float> spaced(std::vector<float> src, float from, float to, float gap) {
    std::sort(src.begin(), src.end());
    std::vector<float> out;
    for (float t : src) {
        if (t >= from && t <= to && (out.empty() || t - out.back() >= gap)) out.push_back(t);
    }
    return out;
}

// times = candidate action moments in song seconds.
inline std::vector<Item> build(Params const& p, std::vector<float> const& times) {
    std::mt19937 rng(p.seed);
    auto roll = [&](int n) { return static_cast<int>(rng() % n); };
    std::vector<Item> out;
    const float gaps[] = { 1.0f, 0.75f, 0.62f, 0.54f, 0.48f };
    const int pool[] = { 0, 1, 2, 0, 3, 4, 5, 6 };
    const float v = p.speed, t0 = timeAt(p.startX, p);
    auto timeToX = [&](float t) { return p.startX + (t - t0) * v; };
    const int wanted = (!p.portals && p.mode == 7) ? 0 : p.mode;
    const float section = wanted == 7 ? v * 6.0f : p.endX - p.startX;

    int index = 0;
    for (float secX = p.startX + 60; secX < p.endX - 150; secX += section, ++index) {
        int mode = wanted == 7 ? pool[index % 8] : wanted;
        float secEnd = std::min(secX + section, p.endX);
        bool flying = mode == 1 || mode == 3 || mode == 4;
        bool flip = mode == 2 || mode == 6;
        if (p.portals && (index == 0 || wanted == 7)) {
            for (int k = 0; k < 4; ++k) out.push_back({ Kind::Portal, secX, 45.f + k * 90, false, mode });
        }
        float from = t0 + (secX - p.startX) / v + 0.8f;
        float to = t0 + (secEnd - p.startX) / v - 0.8f;
        float gap = gaps[std::clamp(p.diff, 0, 4)];
        if (flying) gap += 0.1f;
        if (flip) gap = std::max(gap, 0.6f);
        auto hits = spaced(times, from, to, gap);
        if (flip && hits.size() % 2) hits.pop_back();   // finish on the floor

        if (flip) {
            for (float x = std::floor((secX + 90) / 30) * 30 + 15; x < secEnd - 60; x += 30) {
                out.push_back({ Kind::Block, x, 195 });
            }
        }
        bool top = false;
        for (size_t i = 0; i < hits.size(); ++i) {
            float x = timeToX(hits[i]);
            if (p.markers) out.push_back({ Kind::Marker, x, 2 });
            if (flip) {
                out.push_back({ Kind::Spike, x + v * 0.25f, top ? 165.f : 15.f, top });
                top = !top;
            } else if (flying) {
                float cx = std::floor(x / 30) * 30 + 15;
                int height = 1 + roll(std::min(3, 1 + p.diff));
                for (int k = 0; k < height; ++k) {
                    out.push_back({ Kind::Block, cx, (top ? 9 - k : k) * 30 + 15.f });
                }
                out.push_back({ Kind::Spike, cx, (top ? 9 - height : height) * 30 + 15.f, top });
                top = !top;
            } else {
                float room = i + 1 < hits.size() ? hits[i + 1] - hits[i] : 1.0f;
                if (p.pads && mode == 0 && room >= 0.7f && roll(4) == 0) {
                    out.push_back({ Kind::Pad, x, 4 });
                    out.push_back({ Kind::Spike, x + v * 0.27f, 15 });
                    continue;
                }
                int count = 1;
                if (mode == 0 && v >= 300) {
                    if (p.diff >= 2 && roll(2) == 0) count = 2;
                    if (p.diff == 4 && roll(3) == 0) count = 3;
                }
                for (int k = 0; k < count; ++k) {
                    out.push_back({ Kind::Spike, x + v * 0.216f + (k - (count - 1) * 0.5f) * 30, 15 });
                }
            }
        }
    }
    return out;
}

} // namespace ab::plan
