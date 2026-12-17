// Shogo world files (.DAT v56, as Blood 2) and their lookup in the game's REZ sources (Documentation/engine/world.md).
#pragma once
#include "nav/world.h"
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace shogo
{
struct WorldBsp
{
    OpenBlood2::WorldModel model;       // Polygons use only their base ring (the collision ring).
    DVector min, max;
};
struct WorldObject
{
    std::string class_name, name;
    DVector pos;
    bool has_pos = false;
    bool solid = false; // bool property "solid" (CModel, CModelDeco)
    float scale = 1;    // float property "scale"
};
struct World
{
    std::uint32_t version = 0;
    WorldBsp main;
    std::vector<WorldBsp> models;   // Separate world models (doors, brushes, sky), by name.
    std::vector<WorldObject> objects;
};
bool read_world(std::span<const std::uint8_t> bytes, World &world, std::string &error);

// The game's resource sources in -rez order (a REZ archive or a directory); later ones win.
std::vector<std::wstring> rez_sources(const wchar_t *command_line, const std::wstring &game_dir);
bool rez_read(const std::vector<std::wstring> &sources, const std::string &path, std::vector<std::uint8_t> &out,
              std::wstring *from = nullptr);
} // namespace shogo
