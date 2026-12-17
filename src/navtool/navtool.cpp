// shogobot-nav.exe: builds the navigation graph of one Shogo world offline and reports it.
//   shogobot-nav.exe <game dir> <world, e.g. worlds/multi/OF_NIGHT.dat> [step]
#include "nav/shogonav.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <map>
#include <windows.h>

int wmain(int argc, wchar_t **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: shogobot-nav <game dir> <world.dat> [step]\n");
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
    shogo::Navigation nav;
    auto &world = nav.world;
    auto &graph = nav.graph;
    std::string error;
    if (!shogo::read_world(bytes, world, error)) {
        std::fprintf(stderr, "%s: %s\n", world_path, error.c_str());
        return 1;
    }
    auto &m = world.main.model;
    std::printf("%s from %ls: v%u, %zu objects, main BSP %zu polygons %zu points, %zu world models\n", world_path,
                from.c_str(), world.version, world.objects.size(), m.polygons.size(), m.points.size(),
                world.models.size());
    auto agent = shogo::on_foot_agent();
    if (argc > 3)
        agent.step = float(_wtof(argv[3]));
    if (!shogo::build_collision(nav, error) || !graph.build(nav.graph_collision, agent, error) ||
        !shogo::link_movers(nav, error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    const auto &rep = graph.report();
    std::printf("collision: %zu triangles, %zu fixed brushes, %zu doors left out, %zu breakable, %zu hops, %zu harmful edges, %zu wet nodes, %zu swims\n",
                nav.collision.triangles(), nav.fixed, nav.doors.size(), nav.breakables.size(), nav.hops, nav.harmful.size(),
                std::size_t(std::count(nav.wet.begin(), nav.wet.end(), true)), nav.swims.size());
    std::printf("graph: %zu nodes, %zu edges (walk %llu drop %llu jump %llu), %.2f s\n", graph.nodes().size(),
                graph.edges().size(), rep.walks, rep.drops, rep.jumps, rep.seconds);
    for (auto &d : nav.doors)
        if (!d.locked.empty())
            std::printf("  door '%s': %zu locked edges, switch node %d\n", d.name.c_str(), d.locked.size(), int(d.switch_node));
    for (std::uint32_t i = 0; i < nav.lifts.size(); ++i) {
        std::printf("  lift '%s':", nav.lifts[i].name.c_str());
        for (auto &[key, r] : nav.rides)
            if (r.lift == i)
                std::printf(" y %.0f -> %.0f%s", r.board.y, r.leave.y, r.call ? " (called)" : "");
        std::printf("\n");
    }
    for (std::uint32_t i = 0; i < nav.ladders.size(); ++i) {
        auto &l = nav.ladders[i];
        std::printf("  ladder (%.0f %.0f %.0f)..(%.0f %.0f %.0f), entry (%.0f %.0f %.0f):%s", l.min.x, l.min.y, l.min.z, l.max.x,
                    l.max.y, l.max.z, l.entry.x, l.entry.y, l.entry.z, l.open ? "" : " no open top");
        for (auto &[key, k] : nav.climbs)
            if (k == i)
                std::printf(" %.0f -> %.0f", graph.nodes()[key >> 32].position.y, graph.nodes()[std::uint32_t(key)].position.y);
        std::printf("\n");
    }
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
            in_largest += graph.nodes()[n].component == nav.largest;
        }
        std::printf("  %s (%.0f %.0f %.0f): node %d component size %u\n", o.class_name.c_str(), o.pos.x, o.pos.y,
                    o.pos.z, n == UINT32_MAX ? -1 : int(n), n == UINT32_MAX ? 0 : size[graph.nodes()[n].component]);
    }
    std::printf("start points: %u, on the graph %u, in the largest component %u of %u nodes\n", starts, placed, in_largest,
                size[nav.largest]);
    // Directed: how many nodes a bot spawned at each start point can reach, and how many can reach it back.
    std::vector<std::vector<std::uint32_t>> back(graph.nodes().size());
    for (std::uint32_t n = 0; n < graph.nodes().size(); ++n)
        for (auto e = graph.nodes()[n].first; e < graph.nodes()[n].first + graph.nodes()[n].count; ++e)
            if (!nav.harmful.contains(e))
                back[graph.edges()[e].to].push_back(n);
    auto flood = [&](std::uint32_t from, bool reverse) {
        std::vector<bool> seen(graph.nodes().size());
        std::vector<std::uint32_t> todo{from};
        seen[from] = true;
        for (std::size_t i = 0; i < todo.size(); ++i) {
            auto visit = [&](std::uint32_t to) {
                if (!seen[to]) {
                    seen[to] = true;
                    todo.push_back(to);
                }
            };
            auto &n = graph.nodes()[todo[i]];
            if (reverse)
                for (auto to : back[todo[i]])
                    visit(to);
            else
                for (auto e = n.first; e < n.first + n.count; ++e)
                    if (!nav.harmful.contains(e))
                        visit(graph.edges()[e].to);
        }
        return seen;
    };
    for (auto &o : world.objects)
        if (o.has_pos && o.class_name == "GameStartPoint")
            if (auto n = graph.nearest(o.pos); n != UINT32_MAX) {
                auto out = flood(n, false), in = flood(n, true);
                unsigned reach = 0, both = 0;
                for (std::size_t i = 0; i < out.size(); ++i) {
                    reach += out[i];
                    both += out[i] && in[i];
                }
                std::printf("  start (%.0f %.0f %.0f): reaches %u nodes, %u with a way back\n", o.pos.x, o.pos.y, o.pos.z,
                            reach, both);
                // A start cut off from the rest: the closest unreached nodes of other components' large parts.
                if (reach < graph.nodes().size() / 4) {
                    struct Gap { float d; std::uint32_t a, b; };
                    std::vector<Gap> gaps;
                    for (std::uint32_t a = 0; a < out.size(); ++a)
                        for (std::uint32_t b = 0; b < out.size(); ++b)
                            if (out[a] && !out[b]) {
                                auto p = graph.nodes()[a].position, q = graph.nodes()[b].position;
                                float d = std::hypot(p.x - q.x, p.z - q.z) + std::abs(p.y - q.y);
                                if (d < 400)
                                    gaps.push_back({d, a, b});
                            }
                    std::sort(gaps.begin(), gaps.end(), [](auto &x, auto &y) { return x.d < y.d; });
                    std::vector<DVector> shown;
                    for (auto &g : gaps) {
                        auto p = graph.nodes()[g.a].position, q = graph.nodes()[g.b].position;
                        bool near_shown = false;
                        for (auto &s : shown)
                            near_shown |= std::hypot(s.x - p.x, s.z - p.z) < 150 && std::abs(s.y - p.y) < 60;
                        if (near_shown)
                            continue;
                        shown.push_back(p);
                        auto rest = flood(g.b, false);
                        std::printf("    gap %.0f: (%.0f %.0f %.0f) -> (%.0f %.0f %.0f) which reaches %zu\n", g.d, p.x, p.y, p.z,
                                    q.x, q.y, q.z, std::size_t(std::count(rest.begin(), rest.end(), true)));
                        if (shown.size() == 12)
                            break;
                    }
                }
            }
    std::map<std::string, unsigned> classes;
    for (auto &o : world.objects)
        ++classes[o.class_name];
    for (auto &[name, n] : classes)
        std::printf("  class %s: %u\n", name.c_str(), n);
    return 0;
}
