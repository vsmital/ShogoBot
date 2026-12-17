// Bot judgement that does not touch the engine: skill levels, the settings file, weapon use, angles.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct BotSkill {
	float reaction;  // seconds from first sight to the first shot
	float aim_error; // radians of aim noise, resampled several times a second
	float turn_rate; // radians per second the view may turn
	float fire_cone; // extra radians of tolerated aim error before firing
	float vision;    // units a bot can see an enemy at
	float awareness; // 0..1: how readily items are wanted and an enemy is followed
	float agility;   // 0..1: how much a fighting bot strafes and jumps
};

// %LOCALAPPDATA%\shogobot\shogobot.ini: `bots=0..15`, `skill=1..5` or a list taken in turn (`skill=1,3,5`),
// and `level.field=value` overrides of the table (`1.reaction=1.5`). '#' starts a comment.
// shogobot-launch's --bots and --skill win over the file.
struct BotSettings {
	std::array<BotSkill, 5> skills;
	std::vector<unsigned> skill = {3};
	unsigned bots = 0;
};
const BotSettings &bot_settings(); // loaded once; a bad file keeps the defaults and is logged

// How a bot uses one on-foot weapon (Documentation/engine/weapons.md).
struct BotWeapon {
	uint8_t id;
	const char *name;
	float preference;  // higher first among usable weapons
	float near_, far_; // distance band it works in
	float speed;       // projectile speed; 0: hits at once
	float refire;      // seconds between shots
	float reload;      // and after the clip's last one
	float select;      // seconds from the change to the first shot
	int low;           // ammo below which more is worth a trip
	bool melee = false, splash = false, arcs = false; // arcs: falls with the world's gravity
};
const BotWeapon *bot_weapon(int id);
float bot_weapon_score(const BotWeapon &w, float distance); // 0 when unusable there

float bot_angle(float a, float b); // shortest a - b in [-pi, pi]
float bot_turn(float current, float wanted, float step);
