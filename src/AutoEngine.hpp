#pragma once

#include "Config.hpp"
#include <string>

namespace ab::engine {

struct BuildResult {
    bool ok = false;
    int createdCount = 0;
    std::string message;
};

// Returns true if the current editor has at least one selected object.
bool hasSelection(EditorUI* ui);

// Returns the number of currently selected objects.
int selectionCount(EditorUI* ui);

// Smart edge-detection Auto Deco on currently selected solid blocks (12 styles + 3D + BG + patterns).
BuildResult decorateSelection(EditorUI* ui, const DecoOptions& opt, uint32_t seed);

// Fills the bounding area of selected objects with base + auto-deco (Smart Fill).
BuildResult smartFillSelection(EditorUI* ui, const DecoOptions& opt, uint32_t seed);

// Generates a clean playable layout (NO deco) synced to SongAnalysis or BPM grid.
BuildResult generateLayout(
    EditorUI* ui,
    const LayoutOptions& opt,
    const SongAnalysis& song,
    uint32_t seed
);

// Generates a song-synced playable layout AND immediately decorates its solid blocks.
BuildResult generateDecoratedSection(
    EditorUI* ui,
    const LayoutOptions& layoutOpt,
    const DecoOptions& decoOpt,
    const SongAnalysis& song,
    uint32_t seed
);

// EdiTool-inspired One-Click Gradient across selection or current camera viewport.
BuildResult createOneClickGradient(EditorUI* ui, const DecoOptions& opt);

// Safely removes all objects tagged with the Auto Deco group ID.
BuildResult removeAutoDeco(EditorUI* ui);

// Safely removes all objects tagged with the Auto Layout group ID.
BuildResult removeAutoLayout(EditorUI* ui);

// Deletes the last batch of objects created by Auto Build.
BuildResult undoLastBatch(EditorUI* ui);

} // namespace ab::engine
