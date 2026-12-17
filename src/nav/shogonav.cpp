#include "nav/shogonav.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <queue>

namespace shogo
{
using namespace OpenBlood2;
namespace
{
Box bounds(const WorldModel &m)
{
    constexpr float big = std::numeric_limits<float>::max();
    Box b{{big, big, big}, {-big, -big, -big}};
    for (auto &p : m.points) {
        b.min = {std::min(b.min.x, p.x), std::min(b.min.y, p.y), std::min(b.min.z, p.z)};
        b.max = {std::max(b.max.x, p.x), std::max(b.max.y, p.y), std::max(b.max.z, p.z)};
    }
    return b;
}
bool same_name(const std::string &a, const std::string &b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
               return std::tolower(x) == std::tolower(y);
           });
}
// Trigger volumes a player can set off again and again that send "Trigger" to `name`.
std::vector<Box> triggers_of(const World &w, const std::string &name, bool repeat)
{
    std::vector<Box> out;
    for (auto &o : w.objects) {
        if (o.class_name != "Trigger" || !o.number("PlayerTriggerable") || o.number("Locked") ||
            (repeat && o.number("TriggerDelay") <= 0))
            continue;
        for (int i = 1; i <= 10; ++i) {
            const auto n = std::to_string(i);
            if (same_name(o.string("TargetName" + n), name) && same_name(o.string("MessageName" + n), "Trigger")) {
                const auto d = o.vector("Dims");
                out.push_back({vector_subtract(o.pos, d), vector_add(o.pos, d)});
                break;
            }
        }
    }
    return out;
}
void append(WorldModel &to, const WorldModel &m)
{
    const auto points = std::uint32_t(to.points.size()), planes = std::uint32_t(to.planes.size()),
               surfaces = std::uint32_t(to.surfaces.size());
    to.points.insert(to.points.end(), m.points.begin(), m.points.end());
    to.planes.insert(to.planes.end(), m.planes.begin(), m.planes.end());
    for (auto s : m.surfaces) {
        s.plane += planes;
        to.surfaces.push_back(s);
    }
    for (auto p : m.polygons) {
        p.surface += surfaces;
        for (auto &i : p.points)
            i = std::uint16_t(i + points);
        to.polygons.push_back(std::move(p));
    }
}
bool sweep(const CollisionWorld &c, DVector from, DVector to, DVector half, CollisionHit &hit)
{
    return c.sweep(from, to, half, hit, .01, StartOverlap::Leave) == CollisionQuery::Hit;
}
// A straight body sweep one step above the floor, past the world and the lift at `offset`.
bool walkable(const Navigation &nav, const Lift &lift, DVector offset, DVector from, DVector to, DVector half)
{
    const float y = std::max(from.y, to.y) + kStepHeight;
    const DVector a{from.x, y, from.z}, b{to.x, y, to.z};
    CollisionHit hit;
    return !sweep(nav.graph_collision, a, b, half, hit) &&
           !sweep(lift.collision, vector_subtract(a, offset), vector_subtract(b, offset), half, hit);
}
} // namespace

bool touches(const Box &b, DVector p, DVector half)
{
    return p.x + half.x > b.min.x && p.x - half.x < b.max.x && p.y + half.y > b.min.y && p.y - half.y < b.max.y &&
           p.z + half.z > b.min.z && p.z - half.z < b.max.z;
}

std::unordered_set<std::uint32_t> edges_through(const Navigation &nav, const std::vector<Box> &boxes)
{
    std::unordered_set<std::uint32_t> out;
    const auto &nodes = nav.graph.nodes();
    const auto half = nav.graph.agent().half;
    for (auto &n : nodes)
        for (auto &b : boxes) {
            if (!touches(b, n.position, {250, 250, 250}))
                continue;
            for (auto e = n.first; e < n.first + n.count; ++e) {
                const auto q = nodes[nav.graph.edges()[e].to].position;
                for (float t = 0; t <= 1; t += .125f)
                    // The end counts, the start does not: a body beside a prop may leave.
                    if (t > 0 && touches(b, vector_add(n.position, vector_scale(vector_subtract(q, n.position), t)),
                                         {half.x, half.y - kStepHeight / 2, half.z}))
                        out.insert(e);
            }
        }
    return out;
}

std::uint32_t nearest_dry(const Navigation &nav, std::uint32_t from, const std::unordered_set<std::uint32_t> &blocked)
{
    const auto &nodes = nav.graph.nodes();
    std::vector<float> cost(nodes.size(), std::numeric_limits<float>::infinity());
    using Entry = std::pair<float, std::uint32_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    cost[from] = 0;
    open.push({0.f, from});
    while (!open.empty()) {
        const auto [c, n] = open.top();
        open.pop();
        if (c > cost[n])
            continue;
        if (!nav.wet[n])
            return n;
        for (auto e = nodes[n].first; e < nodes[n].first + nodes[n].count; ++e) {
            const auto &edge = nav.graph.edges()[e];
            if (c + edge.cost < cost[edge.to] && !blocked.contains(e)) {
                cost[edge.to] = c + edge.cost;
                open.push({cost[edge.to], edge.to});
            }
        }
    }
    return UINT32_MAX;
}

bool Solids::sweep(DVector from, DVector to, DVector half, CollisionHit &hit, int *lift) const
{
    bool any = shogo::sweep(nav->collision, from, to, half, hit);
    if (lift)
        *lift = -1;
    auto also = [&](const CollisionWorld &c, DVector offset) {
        CollisionHit h;
        if (!shogo::sweep(c, vector_subtract(from, offset), vector_subtract(to, offset), half, h) ||
            (any && h.fraction >= hit.fraction))
            return false;
        hit = h;
        return any = true;
    };
    for (auto &b : props) {
        CollisionHit h;
        const auto c = vector_scale(vector_add(b.min, b.max), .5f);
        if (sweep_box(from, to, half, c, vector_subtract(b.max, c), h) != CollisionQuery::Hit || h.start_solid ||
            (any && h.fraction >= hit.fraction))
            continue;
        hit = h;
        any = true;
    }
    for (std::size_t i = 0; i < nav->breakables.size(); ++i)
        if (i >= broken.size() || !broken[i])
            also(nav->breakables[i].collision, {});
    for (std::size_t i = 0; i < lifts.size(); ++i)
        if (also(nav->lifts[i].collision, lifts[i]) && lift)
            *lift = int(i);
    return any;
}

namespace
{
// Slides along up to 4 planes; `ground` is set when a walkable floor was met.
DVector slide(const Solids &solids, DVector half, DVector pos, DVector delta, bool &ground, int *lift = nullptr)
{
    for (int i = 0; i < 4; ++i) {
        const float len = std::sqrt(vector_dot(delta, delta));
        if (len < .001f)
            break;
        CollisionHit hit;
        int on = -1;
        if (!solids.sweep(pos, vector_add(pos, delta), half, hit, &on))
            return vector_add(pos, delta);
        const float f = std::max(0.f, float(hit.fraction) - .05f / len);
        pos = vector_add(pos, vector_scale(delta, f));
        if (hit.normal.y >= kMinGroundNormal) {
            ground = true;
            if (lift)
                *lift = on;
        }
        delta = vector_scale(delta, 1 - f);
        delta = vector_subtract(delta, vector_scale(hit.normal, vector_dot(delta, hit.normal)));
    }
    return pos;
}

bool embedded(const Solids &solids, DVector half, DVector p)
{
    for (DVector d : {DVector{0, 1, 0}, {0, -1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}}) {
        CollisionHit hit;
        if (solids.sweep(p, vector_add(p, d), half, hit) && hit.start_solid)
            return true;
    }
    return false;
}

// The server's collision lets a body rest slightly inside what ours calls solid: the nearest free place.
bool push_out(const Solids &solids, DVector half, DVector &p)
{
    if (!embedded(solids, half, p))
        return false;
    for (float r : {.25f, .5f, 1.f, 2.f, 4.f})
        for (DVector d : {DVector{0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {1, 1, 0}, {-1, 1, 0}, {0, 1, 1}, {0, 1, -1},
                          {1, 0, 1}, {1, 0, -1}, {-1, 0, 1}, {-1, 0, -1}})
            if (const auto q = vector_add(p, vector_scale(d, r)); !embedded(solids, half, q)) {
                p = q;
                return true;
            }
    return false;
}

void step_body(Body &b, const Solids &solids, DVector wish, bool jump, Medium medium, bool careful, float dt, float gravity)
{
    bool ground = false;
    if (medium != Medium::Air && !(medium == Medium::Liquid && jump)) {
        const float cap = medium == Medium::Ladder ? kLadderSpeed : kSwimSpeed, k = std::min(1.f, 8 * dt);
        b.vel = vector_add(b.vel, vector_scale(vector_subtract(vector_scale(wish, cap), b.vel), k));
        b.pos = slide(solids, b.half, b.pos, vector_scale(b.vel, dt), ground);
        b.on_ground = false;
        b.lift = -1;
        return;
    }
    float speed = std::hypot(b.vel.x, b.vel.z);
    const float cap = kRunCap * b.run_scale, acceleration = kRunAcceleration * b.run_scale;
    if (speed > cap) {
        b.vel.x *= cap / speed;
        b.vel.z *= cap / speed;
    }
    const float ax = wish.x * acceleration, az = wish.z * acceleration;
    if (b.on_ground && !jump) {
        const float e = std::exp(-kFriction * dt);
        b.vel.x = ax / kFriction + (b.vel.x - ax / kFriction) * e;
        b.vel.z = az / kFriction + (b.vel.z - az / kFriction) * e;
        speed = std::hypot(b.vel.x, b.vel.z);
        const float keep = speed > 0 ? std::max(0.f, speed - kGroundStop * dt) / speed : 0;
        b.vel.x *= keep;
        b.vel.z *= keep;
        b.vel.y = 0;
        const DVector flat{b.vel.x * dt, 0, b.vel.z * dt};
        bool ignored = false;
        auto moved = [&](DVector p) { return std::hypot(p.x - b.pos.x, p.z - b.pos.z); };
        DVector to = slide(solids, b.half, b.pos, flat, ignored);
        if (moved(to) < std::hypot(flat.x, flat.z) - .1f) {
            const auto up = slide(solids, b.half, b.pos, {0, kStepHeight, 0}, ignored);
            bool stood = false;
            const auto down = slide(solids, b.half, slide(solids, b.half, up, flat, ignored), {0, b.pos.y - up.y - 1, 0}, stood);
            if (stood && moved(down) > moved(to) + .1f)
                to = down;
        }
        CollisionHit hit;
        if (careful && !solids.sweep(vector_add(to, {0, 4, 0}), vector_subtract(to, {0, 400, 0}), b.half, hit) &&
            solids.sweep(vector_add(b.pos, {0, 4, 0}), vector_subtract(b.pos, {0, 400, 0}), b.half, hit)) {
            to = b.pos;
            b.vel = {};
        }
        int lift = -1;
        // Down to the ground, not along it: the engine does not slide a standing body (movement.md).
        DVector stick = vector_add(to, {0, -kStepHeight, 0});
        if (CollisionHit floor; solids.sweep(to, stick, b.half, floor, &lift) && !floor.start_solid &&
                                floor.normal.y >= kMinGroundNormal) {
            stick = {to.x, to.y - kStepHeight * float(floor.fraction) + .05f, to.z};
            ground = true;
        } else {
            lift = -1;
            stick = slide(solids, b.half, to, {0, -kStepHeight, 0}, ground, &lift);
        }
        b.on_ground = ground;
        b.lift = ground ? lift : -1;
        b.pos = ground ? stick : to;
        return;
    }
    if (jump)
        b.vel.y = kJumpSpeed;
    b.vel.x += ax * dt;
    b.vel.z += az * dt;
    b.vel.y -= gravity * dt;
    const DVector want = vector_scale(b.vel, dt);
    int lift = -1;
    auto to = slide(solids, b.half, b.pos, want, ground, &lift);
    // A falling body still steps onto a ledge (movement.md, Stair step).
    if (b.vel.y <= 0 && std::hypot(to.x - b.pos.x, to.z - b.pos.z) < std::hypot(want.x, want.z) * .5f) {
        bool ignored = false, stood = false;
        int on = -1;
        const auto up = slide(solids, b.half, b.pos, {0, kStepHeight, 0}, ignored);
        const auto over = slide(solids, b.half, up, {want.x, 0, want.z}, ignored);
        const auto down = slide(solids, b.half, over, {0, b.pos.y - up.y, 0}, stood, &on);
        if (stood && std::hypot(down.x - b.pos.x, down.z - b.pos.z) > std::hypot(want.x, want.z) * .8f) {
            to = down;
            ground = true;
            lift = on;
        }
    }
    if (b.vel.y > 0 && to.y - b.pos.y < want.y * .5f)
        b.vel.y = 0; // a ceiling
    // A wall stops the speed into it, so a jump beside a sill does not cross it at once.
    if (std::hypot(to.x - b.pos.x, to.z - b.pos.z) < std::hypot(want.x, want.z) * .5f) {
        b.vel.x = (to.x - b.pos.x) / dt;
        b.vel.z = (to.z - b.pos.z) / dt;
    }
    if (b.vel.y < 0 && !ground && to.y - b.pos.y > want.y * .5f)
        b.vel.y = (to.y - b.pos.y) / dt; // a steep slope, or wedged
    b.pos = to;
    b.on_ground = ground && b.vel.y <= 0;
    b.lift = b.on_ground ? lift : -1;
    if (b.on_ground)
        b.vel.y = 0;
}

} // namespace

void move_body(Body &b, const Solids &solids, DVector wish, bool jump, Medium medium, bool careful, float dt, float gravity)
{
    const Body was = b;
    step_body(b, solids, wish, jump, medium, careful, dt, gravity);
    const auto moved = vector_subtract(b.pos, was.pos);
    if (vector_dot(moved, moved) > .01f || (b.on_ground && std::hypot(wish.x, wish.z) < .3f))
        return;
    Body out = was;
    if (!push_out(solids, b.half, out.pos))
        return;
    b = out;
    step_body(b, solids, wish, jump, medium, careful, dt, gravity);
}

DVector air_wish(const Body &b, DVector to)
{
    const float dx = to.x - b.pos.x, dz = to.z - b.pos.z, d = std::hypot(dx, dz);
    const float acceleration = kRunAcceleration * b.run_scale, step = acceleration / 30; // one 30 Hz step
    const float want = std::min(kRunCap * b.run_scale, std::sqrt(d * acceleration)) / std::max(d, .01f);
    DVector w{(dx * want - b.vel.x) / step, 0, (dz * want - b.vel.z) / step};
    const float l = std::hypot(w.x, w.z);
    return l > 1 ? vector_scale(w, 1 / l) : w;
}

NavigationAgent on_foot_agent(float run_scale)
{
    NavigationAgent a;
    a.half = {kBodyHalfX + .5f, kBodyHalfY + .5f, kBodyHalfX + .5f};
    a.step = kStepHeight;
    a.gravity = kGravity;
    a.jump_speed = kJumpSpeed;
    a.run = run_speed(run_scale);
    a.jump = kJumpSpeed * kJumpSpeed / (2 * kGravity);
    return a;
}

bool build_collision(Navigation &nav, std::string &error)
{
    auto fixed = nav.world.main.model, breakable = WorldModel{};
    for (std::uint32_t i = 0; i < nav.world.models.size(); ++i) {
        auto &m = nav.world.models[i];
        const WorldObject *o = nullptr;
        for (auto &x : nav.world.objects)
            if (x.name == m.model.name)
                o = &x;
        if (!o || m.model.points.empty())
            continue;
        const Box box = bounds(m.model);
        if (o->class_name == "Ladder") {
            nav.ladders.push_back({box.min, box.max});
            continue;
        }
        if (!o->number("Solid"))
            continue;
        const float dist = o->number("MoveDist"), speed = o->number("Speed");
        const auto angles = o->vector("RotationAngles");
        const bool moves = speed > 0 && (dist > 0 || angles.x || angles.y || angles.z);
        const int flags = int(o->number("StateFlags"));
        if (!moves || (!(flags & 1) && triggers_of(nav.world, o->name, !(flags & 12)).empty())) {
            if (fixed.points.size() + m.model.points.size() > 65535) {
                error = "too many points";
                return false;
            }
            if (o->class_name == "DestructableDoor" && o->number("CanDamage") && !o->number("NeverDestroy")) {
                nav.breakables.push_back({o->name, m.center});
                if (!nav.breakables.back().collision.build(m.model, error))
                    return false;
                append(breakable, m.model);
                continue;
            }
            append(fixed, m.model);
            ++nav.fixed;
            continue;
        }
        const auto dir = o->vector("MoveDir");
        if (std::abs(dir.y) < .9f || dist <= kStepHeight || box.max.x - box.min.x < 2 * kBodyHalfX ||
            box.max.z - box.min.z < 2 * kBodyHalfX) {
            Door d;
            d.name = o->name;
            d.center = m.center;
            d.own = flags & 1;
            d.triggers = triggers_of(nav.world, o->name, !(flags & 12));
            d.min = box.min;
            d.max = box.max;
            if (!d.collision.build(m.model, error))
                return false;
            nav.doors.push_back(std::move(d));
            continue;
        }
        Lift l;
        l.model = i;
        l.name = o->name;
        l.center = m.center;
        l.min = box.min;
        l.max = box.max;
        l.speed = speed;
        const DVector far_stop{dir.x * dist, dir.y * dist, dir.z * dist};
        (flags & 2 ? l.home : l.away) = far_stop;
        if (!l.collision.build(m.model, error))
            return false;
        nav.lifts.push_back(std::move(l));
    }
    if (!nav.collision.build(fixed, error))
        return false;
    if (fixed.points.size() + breakable.points.size() > 65535) {
        error = "too many points";
        return false;
    }
    append(fixed, breakable);
    return nav.graph_collision.build(fixed, error);
}

namespace
{
// Where a body can stand on the lift (displacement zero): floors under its middle.
std::vector<DVector> stands(const Lift &l, DVector half)
{
    std::vector<DVector> out;
    const float x = (l.min.x + l.max.x) / 2, z = (l.min.z + l.max.z) / 2;
    for (float y = l.min.y + half.y; y < l.max.y + half.y + 8; y += 8) {
        CollisionHit hit;
        const DVector top{x, y + 8, z};
        if (!sweep(l.collision, top, {x, y - 1, z}, half, hit) || hit.start_solid || hit.normal.y < .7f ||
            hit.fraction <= 0)
            continue;
        const float at = top.y - 9 * float(hit.fraction) + .1f;
        if (out.empty() || at - out.back().y > 2)
            out.push_back({x, at, z});
    }
    return out;
}

void link_lifts(Navigation &nav, std::vector<NavigationLinkSpec> &links)
{
    const auto &graph = nav.graph;
    const auto &nodes = graph.nodes();
    const auto half = graph.agent().half;
    for (std::uint32_t i = 0; i < nav.lifts.size(); ++i) {
        const auto &l = nav.lifts[i];
        const auto *o = [&]() -> const WorldObject * {
            for (auto &x : nav.world.objects)
                if (x.name == l.name)
                    return &x;
            return nullptr;
        }();
        const bool own = int(o->number("StateFlags")) & 1;
        const auto triggers = triggers_of(nav.world, l.name, true);
        // The closest node beside the lift at a stop that a body on it can walk to.
        auto beside = [&](DVector stand, DVector offset) {
            const auto p = vector_add(stand, offset);
            std::uint32_t best = UINT32_MAX;
            float best_d = 1e9f;
            for (std::uint32_t n = 0; n < nodes.size(); ++n) {
                const auto q = nodes[n].position;
                if (std::abs(q.y - p.y) > kStepHeight + 2)
                    continue;
                const float dx = std::max({l.min.x - half.x - q.x, 0.f, q.x - l.max.x - half.x});
                const float dz = std::max({l.min.z - half.z - q.z, 0.f, q.z - l.max.z - half.z});
                const float d = std::hypot(q.x - p.x, q.z - p.z);
                if ((dx > 0 || dz > 0) && std::hypot(dx, dz) < 3.5f * graph.spacing() && d < best_d &&
                    walkable(nav, l, offset, p, q, half)) {
                    best = n;
                    best_d = d;
                }
            }
            return best;
        };
        for (auto &stand : stands(l, half)) {
            const auto home = beside(stand, l.home), away = beside(stand, l.away);
            if (home == UINT32_MAX || away == UINT32_MAX || home == away)
                continue;
            const auto at_home = vector_add(stand, l.home), at_away = vector_add(stand, l.away);
            const float ride = std::abs(l.home.y - l.away.y) / l.speed;
            const float across = std::hypot(nodes[home].position.x - nodes[away].position.x,
                                            nodes[home].position.z - nodes[away].position.z);
            const bool starts = own || std::any_of(triggers.begin(), triggers.end(),
                                                   [&](auto &t) { return touches(t, at_home, half); });
            if (starts && !graph.edge(home, away)) {
                links.push_back({home, away, NavigationLink::Lift, std::max(across + 1, (ride + 2) * kRunSpeed)});
                nav.rides[Navigation::key(home, away)] = {i, at_home, at_away, l.home, l.away};
            }
            // From the other stop the lift must be called by a trigger near the node.
            LiftRide back{i, at_away, at_home, l.away, l.home, true};
            float best = 2000;
            std::vector<std::uint32_t> path;
            for (auto &t : triggers)
                for (std::uint32_t n = 0; n < nodes.size(); ++n) {
                    const auto q = nodes[n].position;
                    const float d = std::hypot(q.x - nodes[away].position.x, q.z - nodes[away].position.z);
                    if (!touches(t, q, {half.x - 4, half.y - 4, half.z - 4}) || d >= best ||
                        std::abs(q.y - nodes[away].position.y) > 200 ||
                        (n != away && !(graph.route(away, n, path) && path.size() * graph.spacing() < 2000)))
                        continue;
                    best = d;
                    back.call_at = q;
                    back.call_node = n;
                }
            if (back.call_node != UINT32_MAX && !graph.edge(away, home)) {
                links.push_back({away, home, NavigationLink::Lift, std::max(across + 1, (2 * ride + 4) * kRunSpeed)});
                nav.rides[Navigation::key(away, home)] = back;
            }
        }
    }
}

// As OpenBlood2's add_bot_ladders: the lowest and highest nodes by the volume.
void link_ladders(Navigation &nav, std::vector<NavigationLinkSpec> &links)
{
    const auto &graph = nav.graph;
    const auto &nodes = graph.nodes();
    const auto half = graph.agent().half;
    for (std::uint32_t k = 0; k < nav.ladders.size(); ++k) {
        auto &l = nav.ladders[k];
        float bottom_d = 0, top_d = 0;
        for (std::uint32_t i = 0; i < nodes.size(); ++i) {
            const auto p = nodes[i].position;
            const float feet = p.y - half.y;
            if (feet < l.min.y - half.y - 2 || feet > l.max.y + kStepHeight + 2)
                continue;
            const float d = std::hypot(std::max({l.min.x - p.x, 0.f, p.x - l.max.x}),
                                       std::max({l.min.z - p.z, 0.f, p.z - l.max.z}));
            if (d > 2.2f * graph.spacing())
                continue;
            const float by = l.bottom == UINT32_MAX ? 1e9f : nodes[l.bottom].position.y;
            const float ty = l.top == UINT32_MAX ? -1e9f : nodes[l.top].position.y;
            if (p.y < by - 2 || (p.y <= by + 2 && d < bottom_d)) {
                l.bottom = i;
                bottom_d = d;
            }
            if (p.y > ty + 2 || (p.y >= ty - 2 && d < top_d)) {
                l.top = i;
                top_d = d;
            }
        }
        if (l.bottom == UINT32_MAX || l.top == UINT32_MAX)
            continue;
        const auto b = nodes[l.top].position;
        const float foot = nodes[l.bottom].position.y;
        if (b.y - foot <= 2 * kStepHeight)
            continue;
        // The opening over the volume nearest the top node, best with a free shaft down to the foot.
        const float high = l.max.y + half.y + 2;
        float best = 1e9f;
        bool shaft = false;
        for (float x = l.min.x - half.x + 1; x < l.max.x + half.x; x += 4)
            for (float z = l.min.z - half.z + 1; z < l.max.z + half.z; z += 4) {
                CollisionHit hit;
                const float d = std::hypot(x - b.x, z - b.z);
                const bool free = !sweep(nav.graph_collision, {x, high, z}, {x, foot + 5, z}, {half.x + 2, half.y, half.z + 2}, hit);
                if ((shaft && !free) || (free == shaft && d >= best) ||
                    (!free && sweep(nav.graph_collision, {x, high, z}, {x, high - 10, z}, half, hit)))
                    continue;
                best = d;
                shaft = free;
                l.entry = {x, high, z};
                l.open = true;
            }
        if (!l.open)
            continue;
        // The foot node a body can walk from to under the opening.
        best = 1e9f;
        for (std::uint32_t i = 0; shaft && i < nodes.size(); ++i) {
            const auto p = nodes[i].position;
            const float d = std::hypot(p.x - l.entry.x, p.z - l.entry.z);
            CollisionHit hit;
            if (std::abs(p.y - foot) > kStepHeight || d > 2.5f * graph.spacing() || d >= best ||
                sweep(nav.graph_collision, {p.x, p.y + kStepHeight, p.z}, {l.entry.x, p.y + kStepHeight, l.entry.z}, half, hit))
                continue;
            best = d;
            l.bottom = i;
        }
        const auto a = nodes[l.bottom].position;
        const float across = std::hypot(b.x - a.x, b.z - a.z);
        const float cost = std::max(across + 1, ((b.y - a.y) / 300 + 1) * kRunSpeed + across);
        if (!graph.edge(l.bottom, l.top)) {
            links.push_back({l.bottom, l.top, NavigationLink::Ladder, cost});
            nav.climbs[Navigation::key(l.bottom, l.top)] = k;
        }
        if (!graph.edge(l.top, l.bottom)) {
            links.push_back({l.top, l.bottom, NavigationLink::Ladder, cost});
            nav.climbs[Navigation::key(l.top, l.bottom)] = k;
        }
    }
}

// Strongly connected parts of the graph (iterative Tarjan), part 0 being the largest.
std::vector<std::uint32_t> parts_of(const NavigationGraph &graph, std::vector<std::uint32_t> &sizes)
{
    const auto &nodes = graph.nodes();
    const auto &edges = graph.edges();
    const auto n = std::uint32_t(nodes.size());
    std::vector<std::uint32_t> index(n, UINT32_MAX), low(n), part(n, UINT32_MAX), stack;
    struct Frame
    {
        std::uint32_t node, edge;
    };
    std::vector<Frame> call;
    std::uint32_t counter = 0;
    sizes.clear();
    for (std::uint32_t s = 0; s < n; ++s) {
        if (index[s] != UINT32_MAX)
            continue;
        call.push_back({s, 0});
        index[s] = low[s] = counter++;
        stack.push_back(s);
        while (!call.empty()) {
            auto &f = call.back();
            const auto v = f.node;
            if (f.edge < nodes[v].count) {
                const auto w = edges[nodes[v].first + f.edge++].to;
                if (index[w] == UINT32_MAX) {
                    index[w] = low[w] = counter++;
                    stack.push_back(w);
                    call.push_back({w, 0});
                } else if (part[w] == UINT32_MAX)
                    low[v] = std::min(low[v], index[w]);
                continue;
            }
            call.pop_back();
            if (!call.empty())
                low[call.back().node] = std::min(low[call.back().node], low[v]);
            if (low[v] == index[v]) {
                std::uint32_t count = 0, w;
                do {
                    w = stack.back();
                    stack.pop_back();
                    part[w] = std::uint32_t(sizes.size());
                    ++count;
                } while (w != v);
                sizes.push_back(count);
            }
        }
    }
    if (!sizes.empty()) {
        const auto big = std::uint32_t(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());
        for (auto &p : part)
            p = p == big ? 0 : p == 0 ? big : p;
        std::swap(sizes[0], sizes[big]);
    }
    return part;
}

// A jump from node `a` steering straight at `b` lands there.
bool hop(const Solids &solids, DVector a, DVector b, DVector half)
{
    Body body{a, {}, half, true, -1, solids.nav->run_scale};
    for (int i = 0; i < 45; ++i) {
        move_body(body, solids, air_wish(body, b), i == 0, Medium::Air, false, 1 / 30.f);
        if (i && body.on_ground)
            return std::hypot(b.x - body.pos.x, b.z - body.pos.z) < 45 && std::abs(b.y - body.pos.y) < kStepHeight;
    }
    return false;
}

// Jumps over sills and gaps that the generator does not try, only where they connect parts of the graph that
// have no other way: each part may hop to one from which the main part can be reached.
void link_hops(Navigation &nav, std::vector<NavigationLinkSpec> &links)
{
    const auto &graph = nav.graph;
    const auto &nodes = graph.nodes();
    const auto half = graph.agent().half;
    std::vector<std::uint32_t> sizes;
    const auto part = parts_of(graph, sizes);
    const std::size_t count = sizes.size();
    std::vector<std::vector<std::uint32_t>> in(count), out(count);
    for (std::uint32_t n = 0; n < nodes.size(); ++n)
        for (auto e = nodes[n].first; e < nodes[n].first + nodes[n].count; ++e)
            if (const auto to = part[graph.edges()[e].to]; to != part[n]) {
                out[part[n]].push_back(to);
                in[to].push_back(part[n]);
            }
    auto flood = [&](const std::vector<std::vector<std::uint32_t>> &next) {
        std::vector<bool> seen(count);
        std::vector<std::uint32_t> todo{0};
        seen[0] = true;
        for (std::size_t i = 0; i < todo.size(); ++i)
            for (auto p : next[todo[i]])
                if (!seen[p]) {
                    seen[p] = true;
                    todo.push_back(p);
                }
        return seen;
    };
    const auto leads = flood(in), reached = flood(out);
    Solids solids{&nav};
    struct Gap
    {
        float d;
        std::uint32_t a, b;
    };
    std::map<std::uint64_t, std::vector<Gap>> gaps;
    std::map<std::pair<int, int>, std::vector<std::uint32_t>> grid;
    constexpr float cell = 220;
    auto at = [](float v) { return int(std::floor(v / cell)); };
    for (std::uint32_t n = 0; n < nodes.size(); ++n)
        grid[{at(nodes[n].position.x), at(nodes[n].position.z)}].push_back(n);
    for (std::uint32_t a = 0; a < nodes.size(); ++a) {
        const auto p = nodes[a].position;
        for (int x = -1; x <= 1; ++x)
            for (int z = -1; z <= 1; ++z) {
                auto c = grid.find({at(p.x) + x, at(p.z) + z});
                if (c == grid.end())
                    continue;
                for (auto b : c->second) {
                    // Out of a dead end towards the main part, or from the main part to one with a way back.
                    const bool escape = !leads[part[a]] && leads[part[b]],
                               visit = reached[part[a]] && leads[part[a]] && !reached[part[b]] && leads[part[b]] && sizes[part[b]] >= 8;
                    if (!escape && !visit)
                        continue;
                    const auto q = nodes[b].position;
                    const float d = std::hypot(q.x - p.x, q.z - p.z);
                    if (d < 220 && q.y - p.y < 96 && p.y - q.y < 320)
                        gaps[Navigation::key(part[a], part[b])].push_back({d + std::abs(q.y - p.y), a, b});
                }
            }
    }
    for (auto &[key, list] : gaps) {
        std::sort(list.begin(), list.end(), [](auto &x, auto &y) { return x.d < y.d; });
        int kept = 0;
        for (std::size_t i = 0; i < list.size() && i < 400 && kept < 4 && links.size() < 1000; ++i) {
            const auto p = nodes[list[i].a].position, q = nodes[list[i].b].position;
            if (graph.edge(list[i].a, list[i].b) || !hop(solids, p, q, half))
                continue;
            links.push_back({list[i].a, list[i].b, NavigationLink::Jump, std::hypot(q.x - p.x, q.z - p.z) + 100});
            ++kept;
            ++nav.hops;
        }
    }
}

// Whether `p` is inside a closed brush: an odd number of its faces lie straight above.
bool inside(const WorldModel &m, DVector p)
{
    bool in = false;
    for (auto &poly : m.polygons) {
        const auto &plane = m.planes[m.surfaces[poly.surface].plane];
        if (std::abs(plane.normal.y) < 1e-4f)
            continue;
        const float y = (plane.distance - plane.normal.x * p.x - plane.normal.z * p.z) / plane.normal.y;
        if (y <= p.y)
            continue;
        bool over = false;
        for (std::size_t i = 0, j = poly.points.size() - 1; i < poly.points.size(); j = i++) {
            const auto a = m.points[poly.points[i]], b = m.points[poly.points[j]];
            if ((a.z > p.z) != (b.z > p.z) && p.x < (b.x - a.x) * (p.z - a.z) / (b.z - a.z) + a.x)
                over = !over;
        }
        in ^= over;
    }
    return in;
}

void mark_harmful(Navigation &nav)
{
    const auto &nodes = nav.graph.nodes();
    for (auto &m : nav.world.models) {
        const WorldObject *o = nullptr;
        for (auto &x : nav.world.objects)
            if (x.name == m.model.name)
                o = &x;
        if (!o || o->number("Damage") <= 0)
            continue;
        const Box box = bounds(m.model);
        const auto half = nav.graph.agent().half;
        std::vector<bool> bad(nodes.size());
        for (std::size_t n = 0; n < nodes.size(); ++n) {
            const auto p = nodes[n].position;
            if (!touches(box, p, half))
                continue;
            for (float x : {0.13f, -half.x, half.x})
                for (float z : {0.17f, -half.z, half.z})
                    for (float y : {-half.y, 0.f, half.y})
                        if (!bad[n] && inside(m.model, {p.x + x, p.y + y, p.z + z}))
                            bad[n] = true;
        }
        for (auto &n : nodes)
            for (auto e = n.first; e < n.first + n.count; ++e)
                if (bad[nav.graph.edges()[e].to])
                    nav.harmful.insert(e);
    }
}

// Also links the bottom of a pool to the edges a swimmer can climb, and returns those links.
void mark_wet(Navigation &nav, std::vector<NavigationLinkSpec> &links)
{
    const auto &nodes = nav.graph.nodes();
    const auto half = nav.graph.agent().half;
    nav.wet.assign(nodes.size(), false);
    for (auto &m : nav.world.models) {
        bool liquid = false;
        for (auto &o : nav.world.objects)
            for (auto name : {"BlueWater", "DirtyWater", "ClearWater", "CorrosiveFluid", "Kato", "LiquidNitrogen"})
                liquid |= o.name == m.model.name && o.class_name == name;
        if (!liquid)
            continue;
        const Box box = bounds(m.model);
        for (std::size_t n = 0; n < nodes.size(); ++n) {
            const auto p = nodes[n].position;
            if (!nav.wet[n] && touches(box, p, half))
                nav.wet[n] = inside(m.model, {p.x + .13f, p.y - half.y + 2, p.z + .17f}) ||
                             inside(m.model, {p.x + .13f, p.y, p.z + .17f});
        }
        // Swimming up, a body jumps once its head is out, and steps onto the edge.
        const float surface = box.max.y, highest = surface + half.y + kStepHeight + 30;
        for (std::uint32_t i = 0; i < nodes.size(); ++i) {
            const auto b = nodes[i].position;
            if (nav.wet[i] || b.y > highest || !touches(box, b, {120, half.y + 60, 120}))
                continue;
            std::uint32_t from = UINT32_MAX;
            float best = 115;
            for (std::uint32_t j = 0; j < nodes.size(); ++j) {
                const auto a = nodes[j].position;
                const float d = std::hypot(a.x - b.x, a.z - b.z), over = b.y + kStepHeight;
                CollisionHit hit;
                if (!nav.wet[j] || d >= best || b.y - a.y <= kStepHeight || !touches(box, a, half) ||
                    sweep(nav.graph_collision, {a.x, a.y + 2, a.z}, {a.x, over, a.z}, half, hit) ||
                    sweep(nav.graph_collision, {a.x, over, a.z}, {b.x, over, b.z}, half, hit))
                    continue;
                best = d;
                from = j;
            }
            if (from == UINT32_MAX || !nav.swims.emplace(Navigation::key(from, i), surface).second)
                continue;
            links.push_back({from, i, NavigationLink::Jump, best + (b.y - nodes[from].position.y) * kRunSpeed / kSwimSpeed + 200});
        }
    }
}

void lock_doors(Navigation &nav)
{
    const auto &nodes = nav.graph.nodes();
    const auto half = nav.graph.agent().half;
    for (auto &d : nav.doors) {
        if (d.own)
            continue;
        for (auto &n : nodes) {
            if (!touches({d.min, d.max}, n.position, {200, 120, 200}))
                continue;
            for (auto e = n.first; e < n.first + n.count; ++e) {
                const auto p = vector_add(n.position, {0, kStepHeight, 0}),
                           q = vector_add(nodes[nav.graph.edges()[e].to].position, {0, kStepHeight, 0});
                CollisionHit hit;
                if (!sweep(d.collision, p, q, half, hit))
                    continue;
                bool opens = false;
                for (float t = 0; t <= 1; t += .125f)
                    for (auto &box : d.triggers)
                        opens |= touches(box, vector_add(p, vector_scale(vector_subtract(q, p), t * float(hit.fraction))),
                                         {half.x + 12, half.y, half.z + 12});
                if (!opens)
                    d.locked.push_back(e);
            }
        }
        if (d.locked.empty())
            continue;
        float best = 1e9f;
        for (auto &box : d.triggers) {
            const auto c = vector_scale(vector_add(box.min, box.max), .5f);
            for (std::uint32_t i = 0; i < nodes.size(); ++i) {
                const auto q = nodes[i].position;
                const float l = std::hypot(q.x - c.x, q.z - c.z);
                if (l < best && touches(box, q, {half.x + 20, half.y, half.z + 20})) {
                    best = l;
                    d.switch_box = box;
                    d.switch_node = i;
                }
            }
        }
    }
}
} // namespace

bool link_movers(Navigation &nav, std::string &error)
{
    std::vector<NavigationLinkSpec> links;
    link_lifts(nav, links);
    link_ladders(nav, links);
    if (!links.empty() && !nav.graph.add_links(links, error))
        return false;
    links.clear();
    mark_wet(nav, links);
    if (!links.empty() && !nav.graph.add_links(links, error))
        return false;
    for (int round = 0; round < 2; ++round) {
        links.clear();
        link_hops(nav, links);
        if (links.empty())
            break;
        if (!nav.graph.add_links(links, error))
            return false;
    }
    mark_harmful(nav);
    lock_doors(nav);
    std::map<std::uint32_t, std::uint32_t> size;
    for (auto &n : nav.graph.nodes())
        ++size[n.component];
    for (auto &[c, n] : size)
        if (n > size[nav.largest])
            nav.largest = c;
    return true;
}
} // namespace shogo
