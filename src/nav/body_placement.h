// Ported from OpenBlood2 (D:\Blood2-src, src/engine/body_placement.h), Apache License 2.0; see NOTICE.md.
#pragma once
#include "nav/vec.h"
#include <cstdint>

namespace OpenBlood2
{
    struct PlacementAnchor
    {
        DVector center{}, half{};
    };
    enum class BodyPlacementResult
    {
        Unqueried,
        Placed,
        Adjusted,
        Blocked,
        Invalid,
        Unavailable
    };
    struct BodyPlacement
    {
        BodyPlacementResult result = BodyPlacementResult::Unqueried;
        DVector anchor{}, requested{}, candidate{};
        unsigned corrections = 0, candidates = 0;
        double distance = 0;
        bool touching_fit = false; // Bounded alternative-axis search used no extra clearance margin.
        bool source_sweep = false; // Center-side correction also requires swept original-body clearance.
        std::uint32_t polygon = UINT32_MAX;
    };
    inline bool placement_succeeded(const BodyPlacement& p)
    {
        return p.result == BodyPlacementResult::Placed || p.result == BodyPlacementResult::Adjusted;
    }
    const char* body_placement_name(BodyPlacementResult);
} // namespace OpenBlood2
