#include "AutoEngine.hpp"
#include "AudioAnalyzer.hpp"
#include "LayoutPlan.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <random>
#include <sstream>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace ab::engine {

namespace {

constexpr float kGrid = 30.0f;

// Verified standard GD 2.2 object IDs
namespace ObjID {
    constexpr int BlockDefault  = 1;
    constexpr int BlockWhite    = 211;
    constexpr int Spike         = 8;
    constexpr int MiniSpike     = 39;
    constexpr int HalfBlock     = 40;
    constexpr int PadYellow     = 35;
    constexpr int OrbYellow     = 36;
    constexpr int PadBlue       = 67;
    constexpr int OrbBlue       = 84;
    constexpr int PadPink       = 140;
    constexpr int OrbPink       = 141;
    constexpr int OrbGreen      = 1022;
    constexpr int PortalCube    = 12;
    constexpr int PortalShip    = 13;
    constexpr int PortalBall    = 47;
    constexpr int PortalUFO     = 111;
    constexpr int PortalWave    = 660;
    constexpr int PortalRobot   = 745;
    constexpr int PortalSpider  = 1331;
    constexpr int SpeedSlow     = 200;
    constexpr int SpeedNormal   = 201;
    constexpr int SpeedFast     = 202;
    constexpr int SpeedFaster   = 203;
    constexpr int SpeedFastest  = 1334;
    constexpr int GlowDot       = 1764;
}

struct GridPos {
    int x = 0;
    int y = 0;
    bool operator==(const GridPos& o) const {
        return x == o.x && y == o.y;
    }
};

struct GridPosHash {
    size_t operator()(const GridPos& p) const noexcept {
        uint64_t a = static_cast<uint32_t>(p.x);
        uint64_t b = static_cast<uint32_t>(p.y);
        return std::hash<uint64_t>{}((a << 32) | b);
    }
};

using GridSet = std::unordered_set<GridPos, GridPosHash>;

inline GridPos worldToGrid(CCPoint pos) {
    return {
        static_cast<int>(std::lround((pos.x - 15.0f) / kGrid)),
        static_cast<int>(std::lround((pos.y - 15.0f) / kGrid))
    };
}

inline CCPoint gridToWorld(int gx, int gy) {
    return ccp(gx * kGrid + 15.0f, gy * kGrid + 15.0f);
}

inline float speedPxPerSec(SpeedMode speed) {
    switch (speed) {
        case SpeedMode::Slow:    return 251.16f;
        case SpeedMode::Normal:  return 311.58f;
        case SpeedMode::Fast:    return 387.42f;
        case SpeedMode::Faster:  return 468.00f;
        case SpeedMode::Fastest: return 576.00f;
    }
    return 311.58f;
}

inline int portalForGamemode(Gamemode mode) {
    switch (mode) {
        case Gamemode::Cube:   return ObjID::PortalCube;
        case Gamemode::Ship:   return ObjID::PortalShip;
        case Gamemode::Ball:   return ObjID::PortalBall;
        case Gamemode::Wave:   return ObjID::PortalWave;
        case Gamemode::UFO:    return ObjID::PortalUFO;
        case Gamemode::Robot:  return ObjID::PortalRobot;
        case Gamemode::Spider: return ObjID::PortalSpider;
        default:               return ObjID::PortalCube;
    }
}

inline int portalForSpeed(SpeedMode speed) {
    switch (speed) {
        case SpeedMode::Slow:    return ObjID::SpeedSlow;
        case SpeedMode::Normal:  return ObjID::SpeedNormal;
        case SpeedMode::Fast:    return ObjID::SpeedFast;
        case SpeedMode::Faster:  return ObjID::SpeedFaster;
        case SpeedMode::Fastest: return ObjID::SpeedFastest;
    }
    return ObjID::SpeedNormal;
}

class LevelStringBuilder {
public:
    void add(
        int id,
        float x,
        float y,
        int baseColor = 0,
        int zLayer = 1,
        int zOrder = 2,
        int editorLayer = 0,
        float scaleX = 1.0f,
        float scaleY = 1.0f,
        float rotation = 0.0f,
        int groupID = 0,
        bool noTouch = false
    ) {
        m_ss << "1," << id
             << ",2," << fmt(x)
             << ",3," << fmt(y);
        if (std::abs(rotation) > 0.01f) {
            m_ss << ",6," << fmt(rotation);
        }
        if (editorLayer > 0) {
            m_ss << ",20," << editorLayer;
        }
        if (baseColor > 0) {
            m_ss << ",21," << baseColor;
        }
        m_ss << ",24," << zLayer
             << ",25," << zOrder;
        if (std::abs(scaleX - 1.0f) > 0.001f || std::abs(scaleY - 1.0f) > 0.001f) {
            m_ss << ",128," << fmt(scaleX)
                 << ",129," << fmt(scaleY);
        }
        if (groupID > 0) {
            m_ss << ",57," << groupID;
        }
        if (noTouch || (groupID > 0 && groupID == getDecoGroupID())) {
            m_ss << ",121,1";
        }
        m_ss << ";";
        ++m_count;
    }

    int count() const { return m_count; }
    std::string str() const { return m_ss.str(); }

private:
    static std::string fmt(float v) {
        std::ostringstream o;
        o << std::fixed << std::setprecision(2) << v;
        return o.str();
    }

    std::ostringstream m_ss;
    int m_count = 0;
};

int commitObjects(EditorUI* ui, const LevelStringBuilder& builder, bool recordBatch = true) {
    if (!ui || !ui->m_editorLayer || builder.count() == 0) return 0;
    auto* lel = ui->m_editorLayer;
    std::string data = builder.str();

    // EditorUI::pasteObjects is the safest way in GD 2.2 to spawn objects with full section/undo registration
    CCArray* arr = ui->pasteObjects(data, false, false);
    if (!arr || arr->count() == 0) {
        arr = lel->createObjectsFromString(data, false, true);
    }
    if (!arr) return 0;

    int created = static_cast<int>(arr->count());
    if (recordBatch) {
        auto& batch = BuildState::get().lastBatch;
        batch.clear();
        batch.reserve(arr->count());
        for (auto* obj : CCArrayExt<GameObject*>(arr)) {
            if (obj) batch.emplace_back(obj);
        }
    }

    ui->deselectAll();
    lel->updateOptions();
    ui->updateButtons();
    return created;
}

void applyCustomColorIfEnabled(EditorUI* ui, const DecoOptions& opt) {
    if (!opt.useCustomColor || !ui || !ui->m_editorLayer || !ui->m_editorLayer->m_levelSettings) {
        return;
    }
    auto* fx = ui->m_editorLayer->m_levelSettings->m_effectManager;
    if (!fx) return;

    int targetCh = std::clamp(opt.glowColor, 1, 999);
    if (auto* ca = fx->getColorAction(targetCh)) {
        ccColor3B c {
            static_cast<GLubyte>(std::clamp(opt.customR, 0, 255)),
            static_cast<GLubyte>(std::clamp(opt.customG, 0, 255)),
            static_cast<GLubyte>(std::clamp(opt.customB, 0, 255))
        };
        ca->m_fromColor = c;
        ca->m_color = c;
    }
}

std::vector<GameObject*> getSelectedObjects(EditorUI* ui) {
    std::vector<GameObject*> result;
    if (!ui) return result;
    if (auto* arr = ui->getSelectedObjects()) {
        for (auto* obj : CCArrayExt<GameObject*>(arr)) {
            if (obj) result.push_back(obj);
        }
    }
    return result;
}

bool objectHasGroup(GameObject* obj, int groupID) {
    if (!obj || !obj->m_groups) return false;
    for (int i = 0; i < obj->m_groupCount; ++i) {
        if (obj->m_groups->at(i) == groupID) return true;
    }
    return false;
}

float getCameraStartGridX(EditorUI* ui) {
    if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objectLayer) {
        return 10.0f;
    }
    auto* objLayer = ui->m_editorLayer->m_objectLayer;
    auto winSize = CCDirector::get()->getWinSize();
    auto worldPt = objLayer->convertToNodeSpace(ccp(winSize.width * 0.25f, winSize.height * 0.5f));
    int gx = static_cast<int>(std::floor(worldPt.x / kGrid));
    return static_cast<float>(std::max(4, gx));
}

float levelStartSpeed(EditorUI* ui) {
    auto* ls = ui->m_editorLayer->m_levelSettings;
    if (!ls) return 311.58f;
    switch (static_cast<int>(ls->m_startSpeed)) {
        case 1: return 251.16f;
        case 2: return 387.42f;
        case 3: return 468.0f;
        case 4: return 576.0f;
        default: return 311.58f;
    }
}

float levelSongOffset(EditorUI* ui) {
    auto* ls = ui->m_editorLayer->m_levelSettings;
    return ls ? ls->m_songOffset : 0.0f;
}

InteriorPattern resolvePattern(const DecoOptions& opt) {
    if (opt.pattern != InteriorPattern::Auto) return opt.pattern;
    switch (opt.style) {
        case DecoStyle::Modern:
        case DecoStyle::Frost:
        case DecoStyle::Skyline:   return InteriorPattern::Clean;
        case DecoStyle::Tech:
        case DecoStyle::Reactor:   return InteriorPattern::Corners;
        case DecoStyle::Neon:
        case DecoStyle::CyberGlow:
        case DecoStyle::Void:      return InteriorPattern::Focal;
        case DecoStyle::Hell:
        case DecoStyle::Inferno:   return InteriorPattern::Stripes;
        case DecoStyle::Brick:
        case DecoStyle::Gilded:    return InteriorPattern::Grid;
    }
    return InteriorPattern::Clean;
}

void buildDecoForCells(
    LevelStringBuilder& out,
    const GridSet& cells,
    const DecoOptions& opt,
    uint32_t seed
) {
    if (cells.empty()) return;

    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> f01(0.0f, 1.0f);
    std::uniform_int_distribution<int> d4(0, 3);

    const int decoGrp = getDecoGroupID();
    const int baseCol = opt.baseColor;
    const int detCol  = opt.detailColor;
    const int glowCol = opt.glowColor;
    const int zBase   = opt.zOrder;
    const int layer   = opt.editorLayer;
    const InteriorPattern pat = resolvePattern(opt);

    auto has = [&](int x, int y) {
        return cells.find({ x, y }) != cells.end();
    };

    // Bounding box for BG variation
    int minX = 999999, maxX = -999999, minY = 999999, maxY = -999999;
    for (const auto& c : cells) {
        minX = std::min(minX, c.x);
        maxX = std::max(maxX, c.x);
        minY = std::min(minY, c.y);
        maxY = std::max(maxY, c.y);
    }

    // 0. Background Variation Layer behind structure
    if (opt.bgStyle != BgVariation::None) {
        for (int x = minX; x <= maxX; x += 2) {
            for (int y = minY; y <= maxY; y += 2) {
                auto wc = gridToWorld(x, y);
                if (opt.bgStyle == BgVariation::Grid || opt.bgStyle == BgVariation::Patterned) {
                    out.add(ObjID::BlockWhite, wc.x + 15.0f, wc.y + 15.0f, baseCol, -3, -12, layer, 1.85f, 1.85f, 0.0f, decoGrp);
                    out.add(ObjID::BlockWhite, wc.x + 15.0f, wc.y + 15.0f, glowCol, -3, -11, layer, 0.10f, 1.85f, 0.0f, decoGrp);
                } else if (opt.bgStyle == BgVariation::Layered || opt.bgStyle == BgVariation::Style) {
                    out.add(ObjID::GlowDot, wc.x + 15.0f, wc.y + 15.0f, glowCol, -3, -12, layer, 2.2f, 2.2f, 0.0f, decoGrp);
                } else if (opt.bgStyle == BgVariation::Minimal && ((x + y) & 2) == 0) {
                    out.add(ObjID::BlockWhite, wc.x + 15.0f, wc.y + 15.0f, detCol, -3, -12, layer, 0.35f, 0.35f, 45.0f, decoGrp);
                }
            }
        }
    }

    for (const auto& cell : cells) {
        const CCPoint c = gridToWorld(cell.x, cell.y);
        const bool topOpen    = !has(cell.x, cell.y + 1);
        const bool bottomOpen = !has(cell.x, cell.y - 1);
        const bool leftOpen   = !has(cell.x - 1, cell.y);
        const bool rightOpen  = !has(cell.x + 1, cell.y);

        // 1. 3D Isometric Depth Extrusion
        if (opt.enable3D) {
            if (topOpen) {
                out.add(ObjID::BlockWhite, c.x + 6.0f, c.y + 18.0f, baseCol, -1, zBase - 4, layer, 1.0f, 0.28f, 0.0f, decoGrp);
                out.add(ObjID::BlockWhite, c.x + 6.0f, c.y + 21.5f, detCol, -1, zBase - 3, layer, 1.0f, 0.06f, 0.0f, decoGrp);
            }
            if (rightOpen) {
                out.add(ObjID::BlockWhite, c.x + 18.0f, c.y + 4.0f, baseCol, -1, zBase - 4, layer, 0.28f, 1.0f, 0.0f, decoGrp);
                out.add(ObjID::BlockWhite, c.x + 21.5f, c.y + 4.0f, glowCol, -1, zBase - 3, layer, 0.06f, 1.0f, 0.0f, decoGrp);
            }
        }

        // 2. Backing Shadow
        if (opt.shadow) {
            float sx = (opt.style == DecoStyle::Neon || opt.style == DecoStyle::CyberGlow) ? 1.16f : 1.0f;
            float sy = sx;
            float ox = (opt.style == DecoStyle::Modern || opt.style == DecoStyle::Brick) ? 4.0f : 0.0f;
            float oy = (opt.style == DecoStyle::Modern || opt.style == DecoStyle::Brick) ? -4.0f : 0.0f;
            out.add(ObjID::BlockWhite, c.x + ox, c.y + oy, baseCol, -1, zBase - 2, layer, sx, sy, 0.0f, decoGrp);
        }

        // 3. Inner Fill + Style Signature
        if (opt.innerFill) {
            out.add(ObjID::BlockWhite, c.x, c.y, baseCol, 1, zBase, layer, 1.0f, 1.0f, 0.0f, decoGrp);

            if (opt.style == DecoStyle::CyberGlow || opt.style == DecoStyle::Neon) {
                out.add(ObjID::BlockWhite, c.x, c.y, glowCol, 1, zBase + 1, layer, 0.84f, 0.04f, 0.0f, decoGrp);
                out.add(ObjID::BlockWhite, c.x, c.y, glowCol, 1, zBase + 1, layer, 0.04f, 0.84f, 0.0f, decoGrp);
            } else if (opt.style == DecoStyle::Hell || opt.style == DecoStyle::Inferno) {
                out.add(ObjID::BlockWhite, c.x, c.y, glowCol, 1, zBase + 1, layer, 0.86f, 0.08f, 45.0f, decoGrp);
                out.add(ObjID::BlockWhite, c.x, c.y, detCol, 1, zBase + 1, layer, 0.46f, 0.05f, -45.0f, decoGrp);
            } else if (opt.style == DecoStyle::Void) {
                out.add(ObjID::GlowDot, c.x, c.y, glowCol, 3, zBase + 1, layer, 0.55f, 0.55f, 0.0f, decoGrp);
            } else if (opt.style == DecoStyle::Frost) {
                out.add(ObjID::BlockWhite, c.x, c.y, detCol, 1, zBase + 1, layer, 0.42f, 0.42f, 45.0f, decoGrp);
            } else if (opt.style == DecoStyle::Gilded) {
                out.add(ObjID::BlockWhite, c.x, c.y, glowCol, 1, zBase + 1, layer, 0.78f, 0.78f, 0.0f, decoGrp);
                out.add(ObjID::BlockWhite, c.x, c.y, baseCol, 1, zBase + 2, layer, 0.62f, 0.62f, 0.0f, decoGrp);
            } else if (opt.style == DecoStyle::Reactor) {
                out.add(ObjID::BlockWhite, c.x, c.y, glowCol, 1, zBase + 1, layer, 0.52f, 0.52f, 45.0f, decoGrp);
                out.add(ObjID::GlowDot, c.x, c.y, glowCol, 3, zBase + 2, layer, 0.60f, 0.60f, 0.0f, decoGrp);
            } else if (opt.style == DecoStyle::Skyline) {
                out.add(ObjID::BlockWhite, c.x - 6.0f, c.y, detCol, 1, zBase + 1, layer, 0.16f, 0.78f, 0.0f, decoGrp);
                out.add(ObjID::BlockWhite, c.x + 6.0f, c.y, glowCol, 1, zBase + 1, layer, 0.16f, 0.55f, 0.0f, decoGrp);
            }
        }

        // Bevel: light from above, shade below
        if (opt.innerFill) {
            out.add(ObjID::BlockWhite, c.x, c.y + 9.0f, detCol, 1, zBase + 2, layer, 0.72f, 0.05f, 0.0f, decoGrp);
            out.add(ObjID::BlockWhite, c.x, c.y - 9.0f, glowCol, 1, zBase + 2, layer, 0.72f, 0.09f, 0.0f, decoGrp);
        }

        // 4. Interior Pattern Layer
        if (opt.details && pat != InteriorPattern::Clean) {
            float chance = opt.randomizeVariation ? f01(rng) : 0.75f;
            float threshold = (opt.detailDensity == 3) ? 0.10f : (opt.detailDensity == 2 ? 0.30f : 0.55f);
            if (chance > threshold) {
                switch (pat) {
                    case InteriorPattern::Focal:
                        out.add(ObjID::BlockWhite, c.x, c.y, detCol, 1, zBase + 3, layer, 0.24f, 0.24f, 45.0f, decoGrp);
                        out.add(ObjID::GlowDot, c.x, c.y, glowCol, 3, zBase + 4, layer, 0.45f, 0.45f, 0.0f, decoGrp);
                        break;
                    case InteriorPattern::Corners: {
                        constexpr float r = 9.5f;
                        out.add(ObjID::BlockWhite, c.x - r, c.y + r, detCol, 1, zBase + 3, layer, 0.09f, 0.09f, 0.0f, decoGrp);
                        out.add(ObjID::BlockWhite, c.x + r, c.y + r, detCol, 1, zBase + 3, layer, 0.09f, 0.09f, 0.0f, decoGrp);
                        out.add(ObjID::BlockWhite, c.x - r, c.y - r, detCol, 1, zBase + 3, layer, 0.09f, 0.09f, 0.0f, decoGrp);
                        out.add(ObjID::BlockWhite, c.x + r, c.y - r, detCol, 1, zBase + 3, layer, 0.09f, 0.09f, 0.0f, decoGrp);
                        break;
                    }
                    case InteriorPattern::Stripes:
                        out.add(ObjID::BlockWhite, c.x, c.y + 5.0f, detCol, 1, zBase + 3, layer, 0.85f, 0.06f, 0.0f, decoGrp);
                        out.add(ObjID::BlockWhite, c.x, c.y - 5.0f, glowCol, 1, zBase + 3, layer, 0.85f, 0.06f, 0.0f, decoGrp);
                        break;
                    case InteriorPattern::Grid:
                        out.add(ObjID::BlockWhite, c.x, c.y, detCol, 1, zBase + 3, layer, 0.94f, 0.05f, 0.0f, decoGrp);
                        out.add(ObjID::BlockWhite, c.x, c.y, detCol, 1, zBase + 3, layer, 0.05f, 0.94f, 0.0f, decoGrp);
                        break;
                    default: {
                        int corner = opt.randomizeVariation ? d4(rng) : 0;
                        float dx = (corner & 1) ? 6.0f : -6.0f;
                        float dy = (corner & 2) ? 6.0f : -6.0f;
                        out.add(ObjID::BlockWhite, c.x + dx, c.y + dy, detCol, 1, zBase + 3, layer, 0.16f, 0.08f, 0.0f, decoGrp);
                        break;
                    }
                }
            }
        }

        // 5. Smart Exposed-Edge Outlines
        if (opt.outlines) {
            const float thick = ((opt.style == DecoStyle::Neon || opt.style == DecoStyle::CyberGlow) ? 0.14f : 0.10f) * (opt.outlinePct / 100.0f);
            const int edgeCol = (opt.style == DecoStyle::Neon || opt.style == DecoStyle::CyberGlow || opt.style == DecoStyle::Gilded)
                ? glowCol
                : detCol;
            const float off = 15.0f - (thick * 15.0f);

            if (topOpen)    out.add(ObjID::BlockWhite, c.x, c.y + off, edgeCol, 1, zBase + 5, layer, 1.02f, thick, 0.0f, decoGrp);
            if (bottomOpen) out.add(ObjID::BlockWhite, c.x, c.y - off, edgeCol, 1, zBase + 5, layer, 1.02f, thick, 0.0f, decoGrp);
            if (leftOpen)   out.add(ObjID::BlockWhite, c.x - off, c.y, edgeCol, 1, zBase + 5, layer, thick, 1.02f, 0.0f, decoGrp);
            if (rightOpen)  out.add(ObjID::BlockWhite, c.x + off, c.y, edgeCol, 1, zBase + 5, layer, thick, 1.02f, 0.0f, decoGrp);

            if (topOpen && leftOpen) {
                out.add(ObjID::BlockWhite, c.x - 11.5f, c.y + 11.5f, glowCol, 1, zBase + 6, layer, 0.18f, 0.18f, 45.0f, decoGrp);
            }
            if (topOpen && rightOpen) {
                out.add(ObjID::BlockWhite, c.x + 11.5f, c.y + 11.5f, glowCol, 1, zBase + 6, layer, 0.18f, 0.18f, 45.0f, decoGrp);
            }
        }

        // 6. Glow Trim
        if (opt.glowTrim) {
            if (topOpen) {
                out.add(ObjID::GlowDot, c.x, c.y + 15.0f, glowCol, 3, zBase + 7, layer, 1.15f, 0.36f * (opt.glowPct / 100.0f), 0.0f, decoGrp);
            }
            if (bottomOpen && (opt.style == DecoStyle::Neon || opt.style == DecoStyle::CyberGlow || opt.style == DecoStyle::Inferno)) {
                out.add(ObjID::GlowDot, c.x, c.y - 15.0f, glowCol, 3, zBase + 7, layer, 0.95f, 0.28f, 0.0f, decoGrp);
            }
            if (leftOpen && (opt.style == DecoStyle::Neon || opt.style == DecoStyle::Reactor)) {
                out.add(ObjID::GlowDot, c.x - 15.0f, c.y, glowCol, 3, zBase + 7, layer, 0.35f, 1.05f, 0.0f, decoGrp);
            }
            if (rightOpen && (opt.style == DecoStyle::Neon || opt.style == DecoStyle::Reactor)) {
                out.add(ObjID::GlowDot, c.x + 15.0f, c.y, glowCol, 3, zBase + 7, layer, 0.35f, 1.05f, 0.0f, decoGrp);
            }
        }
    }
}

// Candidate action moments (song seconds).
std::vector<float> songTimes(const LayoutOptions& opt, const SongAnalysis& song, float until) {
    std::vector<float> out;
    const float off = opt.songOffsetMs / 1000.0f;
    const bool useSong = opt.useSongAudio && song.loaded;
    const float bpm = useSong && song.bpm > 1.0f ? song.bpm : static_cast<float>(std::clamp(opt.manualBpm, 40, 300));
    const float period = 60.0f / bpm;
    if (opt.syncToBeat && useSong) {
        for (float t : song.onsetTimes) out.push_back(t + off);
        for (float t : song.beatTimes) {
            float bt = t + off;
            bool taken = std::any_of(out.begin(), out.end(), [&](float o) { return std::abs(o - bt) < period * 0.5f; });
            if (!taken) out.push_back(bt);
            if (opt.beatSubdivision == 2) out.push_back(bt + period * 0.5f);
        }
    } else {
        const float step = period / (opt.beatSubdivision == 2 ? 2.0f : 1.0f);
        for (float t = std::fmod(off, step); t <= until; t += step) out.push_back(t);
    }
    return out;
}

void buildLayoutObjects(
    LevelStringBuilder& out,
    GridSet& outSolidCells,
    EditorUI* ui,
    const LayoutOptions& opt,
    const SongAnalysis& song,
    int startGX,
    uint32_t seed
) {
    const int grp = getLayoutGroupID();
    plan::Params p;
    p.startX = startGX * kGrid;
    p.endX = p.startX + std::clamp(opt.lengthBlocks, 20, 320) * kGrid;
    p.levelSpeed = levelStartSpeed(ui);
    p.songOffset = levelSongOffset(ui);
    p.speed = speedPxPerSec(opt.speed);
    p.portals = opt.addPortals;
    p.pads = opt.addOrbsPads;
    p.markers = opt.beatMarkers;
    p.mode = static_cast<int>(opt.gamemode);
    p.diff = static_cast<int>(opt.difficulty);
    p.seed = seed;

    // Replace an earlier auto layout in this range and read the other speed portals.
    std::vector<GameObject*> old;
    for (auto* obj : CCArrayExt<GameObject*>(ui->m_editorLayer->m_objects)) {
        if (!obj) continue;
        const float x = obj->getPositionX();
        if (objectHasGroup(obj, grp) && x >= p.startX && x <= p.endX) {
            old.push_back(obj);
            continue;
        }
        const int id = obj->m_objectID;
        SpeedMode m;
        if (id == ObjID::SpeedSlow) m = SpeedMode::Slow;
        else if (id == ObjID::SpeedNormal) m = SpeedMode::Normal;
        else if (id == ObjID::SpeedFast) m = SpeedMode::Fast;
        else if (id == ObjID::SpeedFaster) m = SpeedMode::Faster;
        else if (id == ObjID::SpeedFastest) m = SpeedMode::Fastest;
        else continue;
        p.before.push_back({ x, speedPxPerSec(m) });
    }
    for (auto* obj : old) ui->m_editorLayer->removeObject(obj, true);
    std::sort(p.before.begin(), p.before.end(), [](auto const& a, auto const& b) { return a.x < b.x; });

    if (!p.portals) {
        // Keep whatever speed is active at the start point.
        p.speed = p.levelSpeed;
        for (auto const& seg : p.before) if (seg.x < p.startX) p.speed = seg.speed;
    }

    const float until = plan::timeAt(p.startX, p) + (p.endX - p.startX) / p.speed + 2.0f;
    const int layer = opt.editorLayer;
    if (p.portals) out.add(portalForSpeed(opt.speed), p.startX + 15.0f, 45.0f, 0, 1, 3, layer, 1.0f, 1.0f, 0.0f, grp);

    for (auto const& it : plan::build(p, songTimes(opt, song, until))) {
        const float rot = it.flipped ? 180.0f : 0.0f;
        switch (it.kind) {
            case plan::Kind::Block:
                outSolidCells.insert(worldToGrid(ccp(it.x, it.y)));
                out.add(ObjID::BlockDefault, it.x, it.y, 0, 1, 2, layer, 1.0f, 1.0f, 0.0f, grp);
                break;
            case plan::Kind::Spike:
                out.add(ObjID::Spike, it.x, it.y, 0, 1, 3, layer, 1.0f, 1.0f, rot, grp);
                break;
            case plan::Kind::Pad:
                out.add(ObjID::PadYellow, it.x, it.y, 0, 1, 3, layer, 1.0f, 1.0f, 0.0f, grp);
                break;
            case plan::Kind::Portal:
                out.add(portalForGamemode(static_cast<Gamemode>(it.mode)), it.x, it.y, 0, 1, 3, layer, 1.0f, 1.0f, 0.0f, grp);
                break;
            case plan::Kind::Marker: // jump/tap here; never collides
                out.add(ObjID::BlockWhite, it.x, it.y, 1011, 3, 20, layer, 0.08f, 0.5f, 0.0f, grp, true);
                break;
        }
    }
}

} // namespace

bool hasSelection(EditorUI* ui) {
    return !getSelectedObjects(ui).empty();
}

int selectionCount(EditorUI* ui) {
    return static_cast<int>(getSelectedObjects(ui).size());
}

BuildResult decorateSelection(EditorUI* ui, const DecoOptions& opt, uint32_t seed) {
    auto selected = getSelectedObjects(ui);
    if (selected.empty()) {
        return { false, 0, tr("Pilih blok dulu di editor!", "Select some blocks in the editor first!") };
    }

    applyCustomColorIfEnabled(ui, opt);

    GridSet cells;
    for (auto* obj : selected) {
        if (!obj || obj->m_objectType != GameObjectType::Solid) continue;
        if (objectHasGroup(obj, getDecoGroupID())) continue;
        cells.insert(worldToGrid(obj->getPosition()));
    }

    LevelStringBuilder builder;
    buildDecoForCells(builder, cells, opt, seed);

    int created = commitObjects(ui, builder);
    std::string msg = isIndonesian()
        ? fmt::format("Auto Deco selesai: {} objek ({})", created, styleName(opt.style))
        : fmt::format("Auto Deco done: {} objects ({})", created, styleName(opt.style));
    return { created > 0, created, msg };
}

BuildResult smartFillSelection(EditorUI* ui, const DecoOptions& opt, uint32_t seed) {
    auto selected = getSelectedObjects(ui);
    if (selected.size() < 2) {
        return { false, 0, tr("Pilih minimal 2 blok untuk Smart Fill!", "Select at least 2 blocks for Smart Fill!") };
    }

    applyCustomColorIfEnabled(ui, opt);

    int minX = 999999, maxX = -999999;
    int minY = 999999, maxY = -999999;
    for (auto* obj : selected) {
        auto g = worldToGrid(obj->getPosition());
        minX = std::min(minX, g.x);
        maxX = std::max(maxX, g.x);
        minY = std::min(minY, g.y);
        maxY = std::max(maxY, g.y);
    }

    const int width = maxX - minX + 1;
    const int height = maxY - minY + 1;
    if (width * height > 300) {
        return { false, 0, tr("Area terlalu besar (maks 300 blok).", "Area too large (max 300 blocks).") };
    }

    GridSet cells;
    for (int x = minX; x <= maxX; ++x) {
        for (int y = minY; y <= maxY; ++y) {
            cells.insert({ x, y });
        }
    }

    LevelStringBuilder builder;
    for (const auto& c : cells) {
        auto p = gridToWorld(c.x, c.y);
        builder.add(ObjID::BlockDefault, p.x, p.y, 0, 1, 2, opt.editorLayer, 1.0f, 1.0f, 0.0f, getLayoutGroupID() + 1);
    }
    buildDecoForCells(builder, cells, opt, seed);
    int created = commitObjects(ui, builder);

    std::string msg = isIndonesian()
        ? fmt::format("Smart Fill selesai: {} blok -> {} objek", width * height, created)
        : fmt::format("Smart Fill done: {} blocks -> {} objects", width * height, created);
    return { created > 0, created, msg };
}

BuildResult generateLayout(
    EditorUI* ui,
    const LayoutOptions& opt,
    const SongAnalysis& song,
    uint32_t seed
) {
    if (!ui || !ui->m_editorLayer) {
        return { false, 0, tr("Editor tidak tersedia.", "Editor not available.") };
    }

    int startGX = opt.startAtCamera ? static_cast<int>(getCameraStartGridX(ui)) : 10;
    LevelStringBuilder builder;
    GridSet solidCells;
    buildLayoutObjects(builder, solidCells, ui, opt, song, startGX, seed);

    int created = commitObjects(ui, builder);
    std::string syncInfo = (opt.useSongAudio && song.loaded)
        ? fmt::format("{} ({:.0f} BPM)", song.songName, song.bpm)
        : fmt::format("{} BPM", opt.manualBpm);

    std::string msg = isIndonesian()
        ? fmt::format("Auto Layout ({}): {} objek dibuat!", syncInfo, created)
        : fmt::format("Auto Layout ({}): {} objects created!", syncInfo, created);
    return { created > 0, created, msg };
}

BuildResult generateDecoratedSection(
    EditorUI* ui,
    const LayoutOptions& layoutOpt,
    const DecoOptions& decoOpt,
    const SongAnalysis& song,
    uint32_t seed
) {
    if (!ui || !ui->m_editorLayer) {
        return { false, 0, tr("Editor tidak tersedia.", "Editor not available.") };
    }

    applyCustomColorIfEnabled(ui, decoOpt);

    int startGX = layoutOpt.startAtCamera ? static_cast<int>(getCameraStartGridX(ui)) : 10;
    LevelStringBuilder builder;
    GridSet solidCells;
    buildLayoutObjects(builder, solidCells, ui, layoutOpt, song, startGX, seed);
    buildDecoForCells(builder, solidCells, decoOpt, seed + 7);

    int created = commitObjects(ui, builder);
    std::string msg = isIndonesian()
        ? fmt::format("Layout + Deco ({}): {} objek dibuat!", styleName(decoOpt.style), created)
        : fmt::format("Layout + Deco ({}): {} objects created!", styleName(decoOpt.style), created);
    return { created > 0, created, msg };
}

BuildResult createOneClickGradient(EditorUI* ui, const DecoOptions& opt) {
    if (!ui || !ui->m_editorLayer) {
        return { false, 0, tr("Editor tidak tersedia.", "Editor not available.") };
    }

    applyCustomColorIfEnabled(ui, opt);

    float startX = getCameraStartGridX(ui) * kGrid;
    float baseY = 120.0f;
    float width = 300.0f;

    auto selected = getSelectedObjects(ui);
    if (selected.size() >= 2) {
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f;
        for (auto* obj : selected) {
            auto p = obj->getPosition();
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y);
        }
        startX = minX;
        baseY = minY;
        width = std::max(90.0f, maxX - minX + kGrid);
    }

    LevelStringBuilder builder;
    const int grp = getDecoGroupID();
    const int steps = 10;
    const float stripW = width / static_cast<float>(steps);

    for (int i = 0; i < steps; ++i) {
        float x = startX + stripW * (i + 0.5f);
        int col = (i % 2 == 0) ? opt.glowColor : opt.detailColor;
        float h = 1.6f + (static_cast<float>(i) / steps) * 1.5f;
        builder.add(ObjID::GlowDot, x, baseY + 60.0f, col, -3, -5 + i, opt.editorLayer, stripW / 18.0f, h, 0.0f, grp);
    }

    int created = commitObjects(ui, builder);
    return {
        created > 0,
        created,
        tr("One-Click Gradient berhasil dibuat!", "One-Click Gradient created!")
    };
}

BuildResult removeAutoDeco(EditorUI* ui) {
    if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
        return { false, 0, tr("Editor tidak tersedia.", "Editor not available.") };
    }

    const int decoGrp = getDecoGroupID();
    std::vector<GameObject*> toRemove;
    for (auto* obj : CCArrayExt<GameObject*>(ui->m_editorLayer->m_objects)) {
        if (objectHasGroup(obj, decoGrp)) {
            toRemove.push_back(obj);
        }
    }

    if (toRemove.empty()) {
        return { false, 0, tr("Tidak ada objek Auto Deco yang ditemukan.", "No Auto Deco objects found.") };
    }

    for (auto* obj : toRemove) {
        ui->m_editorLayer->removeObject(obj, true);
    }
    ui->deselectAll();
    ui->updateButtons();

    std::string msg = isIndonesian()
        ? fmt::format("{} objek Auto Deco dihapus.", toRemove.size())
        : fmt::format("Removed {} Auto Deco objects.", toRemove.size());
    return { true, static_cast<int>(toRemove.size()), msg };
}

BuildResult removeAutoLayout(EditorUI* ui) {
    if (!ui || !ui->m_editorLayer || !ui->m_editorLayer->m_objects) {
        return { false, 0, tr("Editor tidak tersedia.", "Editor not available.") };
    }

    const int layoutGrp = getLayoutGroupID();
    std::vector<GameObject*> toRemove;
    for (auto* obj : CCArrayExt<GameObject*>(ui->m_editorLayer->m_objects)) {
        if (objectHasGroup(obj, layoutGrp) || objectHasGroup(obj, layoutGrp + 1)) {
            toRemove.push_back(obj);
        }
    }

    if (toRemove.empty()) {
        return { false, 0, tr("Tidak ada objek Auto Layout yang ditemukan.", "No Auto Layout objects found.") };
    }

    for (auto* obj : toRemove) {
        ui->m_editorLayer->removeObject(obj, true);
    }
    ui->deselectAll();
    ui->updateButtons();

    std::string msg = isIndonesian()
        ? fmt::format("{} objek Auto Layout dihapus.", toRemove.size())
        : fmt::format("Removed {} Auto Layout objects.", toRemove.size());
    return { true, static_cast<int>(toRemove.size()), msg };
}

BuildResult undoLastBatch(EditorUI* ui) {
    if (!ui || !ui->m_editorLayer) {
        return { false, 0, tr("Editor tidak tersedia.", "Editor not available.") };
    }

    auto& batch = BuildState::get().lastBatch;
    if (batch.empty()) {
        return { false, 0, tr("Belum ada build terakhir untuk di-undo.", "No recent build batch to undo.") };
    }

    int removed = 0;
    for (auto& ref : batch) {
        if (ref.data() && ref->getParent()) {
            ui->m_editorLayer->removeObject(ref.data(), true);
            ++removed;
        }
    }
    batch.clear();
    ui->deselectAll();
    ui->updateButtons();

    std::string msg = isIndonesian()
        ? fmt::format("Undo selesai: {} objek dihapus.", removed)
        : fmt::format("Undo complete: {} objects removed.", removed);
    return { removed > 0, removed, msg };
}

} // namespace ab::engine
