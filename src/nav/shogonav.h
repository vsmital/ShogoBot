// The navigation of one Shogo world: static collision (main BSP and fixed brushes), the generated graph, and
// links over lifts and ladders (Documentation/engine/movers.md, movement.md).
#pragma once
#include "nav/navigation.h"
#include "nav/shogoworld.h"

#include <algorithm>

namespace shogo
{
// On-foot body and movement (Documentation/engine/symbols.md, movement.md).
constexpr float kBodyHalfX = 22.0f, kBodyHalfY = 45.1f, kStepHeight = 22.5f, kMinGroundNormal = 0.76f;
constexpr float kRunSpeed = 580.0f; // steady, on the ground at the stock server's RunSpeed 1.3; the unit of link costs
constexpr float kRunCap = 500.0f, kRunAcceleration = 3000.0f, kFriction = 5.0f, kGroundStop = 1000.0f; // at RunSpeed 1
constexpr float kRunScale = 1.3f;   // the server's RunSpeed unless told otherwise
// Steady speed on the ground at a RunSpeed.
inline float run_speed(float scale)
{
    return std::clamp(kRunAcceleration * scale / kFriction - kGroundStop / kFriction, 50.f, kRunCap * scale);
}
constexpr float kLadderSpeed = 520.0f, kSwimSpeed = 227.5f;
constexpr float kJumpSpeed = 550.0f, kGravity = 2000.0f;

// A Lift, or a Door that carries: it moves between two stops and goes home by itself.
struct Lift
{
    std::uint32_t model = 0; // World::models
    std::string name;
    DVector center{};             // Position in the game when displaced by zero.
    DVector home{}, away{};       // Displacements of the two stops.
    DVector min{}, max{};         // World-space box at zero displacement.
    float speed = 0;
    OpenBlood2::CollisionWorld collision; // At zero displacement.
};
struct LiftRide
{
    std::uint32_t lift = 0;
    DVector board{}, leave{};  // Where a body stands on the lift at the start and at the end.
    DVector from{}, to{};      // The lift's displacement there.
    bool call = false;         // The lift rests at the other stop: touch `call_at` first.
    DVector call_at{};
    std::uint32_t call_node = UINT32_MAX;
};
struct LadderVolume
{
    DVector min{}, max{};
    std::uint32_t bottom = UINT32_MAX, top = UINT32_MAX;
    DVector entry{};     // Where a body at the top level drops in.
    bool open = false;
};
struct Box
{
    DVector min{}, max{};
};
// A door that opens by itself for whoever walks at it, except across `locked` edges: from there only its
// switch (a trigger somewhere else, or on the other side) opens it.
struct Door
{
    std::string name;
    DVector center{}; // Its position when closed.
    bool own = false; // Opens on touch.
    std::vector<Box> triggers;
    OpenBlood2::CollisionWorld collision; // Closed.
    DVector min{}, max{};
    std::vector<std::uint32_t> locked; // Edges.
    Box switch_box{};
    std::uint32_t switch_node = UINT32_MAX;
};
// A solid brush that shots can destroy. The graph treats it as fixed.
struct Breakable
{
    std::string name;
    DVector center{};
    OpenBlood2::CollisionWorld collision;
};
struct Navigation
{
    World world;
    OpenBlood2::CollisionWorld collision; // Main BSP and the solid brushes that never move.
    OpenBlood2::CollisionWorld graph_collision; // The same with the breakables.
    std::vector<Breakable> breakables;
    std::vector<Door> doors;
    OpenBlood2::NavigationGraph graph;
    std::vector<Lift> lifts;
    std::vector<LadderVolume> ladders;
    std::unordered_map<std::uint64_t, LiftRide> rides;      // By from << 32 | to.
    std::unordered_map<std::uint64_t, std::uint32_t> climbs; // Ladder index by from << 32 | to.
    std::unordered_set<std::uint32_t> harmful; // Edges into damaging liquid.
    std::vector<bool> wet;                     // Per node: a body there touches liquid.
    std::unordered_map<std::uint64_t, float> swims; // Links up out of liquid by from << 32 | to: the surface.
    float run_scale = kRunScale;               // RunSpeed the jumps were tried with.
    std::size_t fixed = 0, hops = 0;
    std::uint32_t largest = 0; // Largest component.

    static std::uint64_t key(std::uint32_t from, std::uint32_t to) { return std::uint64_t(from) << 32 | to; }
};

// What a body collides with at one moment.
struct Solids
{
    const Navigation *nav = nullptr;
    std::vector<DVector> lifts;  // Displacement per lift; empty: lifts are left out.
    std::vector<bool> broken;    // Per breakable; empty: all whole.
    std::vector<Box> props;      // Solid models.

    bool sweep(DVector from, DVector to, DVector half, OpenBlood2::CollisionHit &hit, int *lift = nullptr) const;
};
enum class Medium
{
    Air,
    Ladder,
    Liquid
};
struct Body
{
    DVector pos{}, vel{}, half{};
    bool on_ground = false;
    int lift = -1; // The lift it stands on.
    float run_scale = kRunScale;
};
// One step of the client's movement (movement.md). `wish`: direction of at most length 1 (3-D in a volume).
// `careful`: do not walk off a ledge into a deep fall.
void move_body(Body &, const Solids &, DVector wish, bool jump, Medium, bool careful, float dt, float gravity = kGravity);

// The horizontal wish that flies a body to `to` and stops it there (full air control).
DVector air_wish(const Body &, DVector to);

OpenBlood2::NavigationAgent on_foot_agent(float run_scale = kRunScale);
// Collision, lifts and ladder volumes of `nav.world`.
bool build_collision(Navigation &nav, std::string &error);
// Edges a body cannot walk because of the models in `boxes`.
std::unordered_set<std::uint32_t> edges_through(const Navigation &, const std::vector<Box> &boxes);
bool touches(const Box &, DVector position, DVector half);
// The quickest node to reach outside liquid, or UINT32_MAX.
std::uint32_t nearest_dry(const Navigation &, std::uint32_t from, const std::unordered_set<std::uint32_t> &blocked);
// Lift, ladder and hop links onto the generated (or cached) `nav.graph`.
bool link_movers(Navigation &nav, std::string &error);
} // namespace shogo
