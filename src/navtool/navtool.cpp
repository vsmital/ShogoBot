// shogobot-nav.exe: builds the navigation graph of one Shogo world offline and reports it.
//   shogobot-nav.exe <game dir> <world, e.g. worlds/multi/OF_NIGHT.dat> [half_x half_y step jump_speed]
#include "nav/shogoworld.h"
#include "nav/navigation.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <map>
#include <windows.h>

int wmain(int argc, wchar_t **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: shogobot-nav <game dir> <world.dat> [half_x half_y step jump_speed]\n");
        return 2;
    }
    const std::wstring dir = argv[1];
    char world_path[260];
    WideCharToMultiByte(CP_ACP, 0, argv[2], -1, world_path, sizeof world_path, nullptr, nullptr);
    const auto sources = shogo::rez_sources(L"", dir);
    std::vector<std::uint8_t> bytes;
    std::wstring from;
    if (!shogo::rez_read(sources, world_path, bytes, &from)) {
        std::fprintf(stderr, "%s: not found\n", world_path);
        return 1;
    }
    shogo::World world;
    std::string error;
    if (!shogo::read_world(bytes, world, error)) {
        std::fprintf(stderr, "%s: %s\n", world_path, error.c_str());
        return 1;
    }
    auto &m = world.main.model;
    std::printf("%s from %ls: v%u, %zu objects, main BSP %zu polygons %zu points, %zu world models\n", world_path,
                from.c_str(), world.version, world.objects.size(), m.polygons.size(), m.points.size(),
                world.models.size());
    OpenBlood2::CollisionWorld collision;
    if (!collision.build(m, error)) {
        std::fprintf(stderr, "collision: %s\n", error.c_str());
        return 1;
    }
    OpenBlood2::NavigationAgent agent;
    // Player body (-20,-46,-20)..(20,46,20) plus half a unit, run 400, jump 380, gravity 1200 (movement.md).
    const float hx = argc > 3 ? float(_wtof(argv[3])) : 20.5f;
    agent.half = {hx, argc > 4 ? float(_wtof(argv[4])) : 46.5f, hx};
    agent.step = argc > 5 ? float(_wtof(argv[5])) : 23.f;
    agent.gravity = 1200;
    agent.jump_speed = argc > 6 ? float(_wtof(argv[6])) : 380.f;
    agent.run = 400;
    agent.jump = agent.jump_speed * agent.jump_speed / (2 * agent.gravity);
    OpenBlood2::NavigationGraph graph;
    if (!graph.build(collision, agent, error)) {
        std::fprintf(stderr, "graph: %s\n", error.c_str());
        return 1;
    }
    const auto &rep = graph.report();
    std::printf("collision: %zu triangles\n", collision.triangles());
    std::printf("graph: %zu nodes, %zu edges (walk %llu drop %llu jump %llu), %llu components, largest %llu, %.2f s\n",
                graph.nodes().size(), graph.edges().size(), rep.walks, rep.drops, rep.jumps, rep.components,
                rep.largest_component, rep.seconds);
    std::map<std::uint32_t, unsigned> size;
    for (auto &n : graph.nodes())
        ++size[n.component];
    unsigned starts = 0, placed = 0, in_largest = 0;
    for (auto &o : world.objects) {
        if (!o.has_pos || (o.class_name != "PlayerStart" && o.class_name != "GameStartPoint"))
            continue;
        ++starts;
        DVector p = o.pos;
        auto n = graph.nearest(p);
        if (n == UINT32_MAX) {
            p.y -= agent.half.y; // a start point may sit above the floor
            n = graph.nearest(p);
        }
        if (n != UINT32_MAX) {
            ++placed;
            in_largest += size[graph.nodes()[n].component] == rep.largest_component;
        }
        std::printf("  %s (%.0f %.0f %.0f): node %d component size %u\n", o.class_name.c_str(), o.pos.x, o.pos.y,
                    o.pos.z, n == UINT32_MAX ? -1 : int(n), n == UINT32_MAX ? 0 : size[graph.nodes()[n].component]);
    }
    std::printf("start points: %u, on the graph %u, in the largest component %u\n", starts, placed, in_largest);
    std::map<std::string, unsigned> classes;
    for (auto &o : world.objects)
        ++classes[o.class_name];
    for (auto &[name, n] : classes)
        std::printf("  class %s: %u\n", name.c_str(), n);
    for (auto &wm : world.models)
        if (wm.model.name.find("Water") != std::string::npos || wm.model.name.find("water") != std::string::npos)
            std::printf("  model %s: (%.0f %.0f %.0f)..(%.0f %.0f %.0f)\n", wm.model.name.c_str(), wm.min.x, wm.min.y,
                        wm.min.z, wm.max.x, wm.max.y, wm.max.z);
    return 0;
}
