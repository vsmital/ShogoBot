// The part of OpenBlood2's WorldModel (src/engine/world.h, Apache License 2.0) that CollisionWorld reads:
// points, planes, surfaces (plane, flags bit 1 = solid, material flags) and polygons. shogobot fills it
// from Shogo's world (Documentation/engine/world.md).
#pragma once
#include "nav/vec.h"
#include <cstdint>
#include <string>
#include <vector>

namespace OpenBlood2
{
    struct Plane
    {
        DVector normal;
        float distance = 0;
    };
    struct Surface
    {
        std::uint32_t plane = 0, flags = 0;
        std::uint16_t texture_flags = 0;
    };
    struct Polygon
    {
        std::uint32_t surface = 0;
        std::vector<std::uint16_t> points;
    };
    struct WorldModel
    {
        std::string name;
        std::vector<DVector> points;
        std::vector<Plane> planes;
        std::vector<Surface> surfaces;
        std::vector<Polygon> polygons;
    };
} // namespace OpenBlood2
