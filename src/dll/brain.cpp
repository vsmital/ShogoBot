// Skill table and angle helpers follow OpenBlood2 src/server/bot_brain.cpp (Apache License 2.0, NOTICE.md);
// the weapon table is Shogo's (Documentation/engine/weapons.md).
#include "dll/brain.h"
#include "dll/shogobot.h"

#include <math.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <iterator>

namespace
{
constexpr float kPi = 3.14159265f;

// "3" or "1,3,5"; false if any is not 1..5.
bool parse_skill(const char *text, std::vector<unsigned> &out)
{
	std::vector<unsigned> v;
	for (const char *p = text; *p; ++p)
		if (*p >= '1' && *p <= '5' && (!p[1] || p[1] == ','))
			v.push_back(*p - '0');
		else if (*p != ',')
			return false;
	if (v.empty())
		return false;
	out = v;
	return true;
}

bool parse_line(const char *key, const char *value, BotSettings &s)
{
	static const struct {
		const char *name;
		float BotSkill::*member;
		float low, high;
	} fields[] = {{"reaction", &BotSkill::reaction, .05f, 5},   {"aim_error", &BotSkill::aim_error, 0, .6f},
	              {"turn_rate", &BotSkill::turn_rate, .5f, 30}, {"fire_cone", &BotSkill::fire_cone, 0, .5f},
	              {"vision", &BotSkill::vision, 200, 10000},    {"awareness", &BotSkill::awareness, 0, 1},
	              {"agility", &BotSkill::agility, 0, 1}};
	const float v = static_cast<float>(atof(value));
	if (!_stricmp(key, "skill"))
		return parse_skill(value, s.skill);
	if (!_stricmp(key, "bots")) {
		s.bots = static_cast<unsigned>(v);
		return v >= 0 && v <= 15;
	}
	if (key[0] >= '1' && key[0] <= '5' && key[1] == '.')
		for (auto &f : fields)
			if (!_stricmp(key + 2, f.name)) {
				s.skills[key[0] - '1'].*f.member = v;
				return v >= f.low && v <= f.high;
			}
	return false;
}

BotSettings load()
{
	BotSettings s;
	// reaction, aim error, turn rate, fire cone, vision, awareness, agility (OpenBlood2's levels).
	s.skills = {{
	    {1.8f, .3f, 2.f, .015f, 1200, .15f, .1f},
	    {1.15f, .17f, 3.2f, .025f, 1800, .3f, .3f},
	    {.5f, .065f, 6.f, .035f, 3000, .65f, .65f},
	    {.3f, .032f, 9.f, .05f, 4000, .85f, .85f},
	    {.2f, .018f, 12.f, .06f, 5000, 1.f, 1.f},
	}};
	// Next to our DLL, else in %LOCALAPPDATA%\shogobot.
	wchar_t path[MAX_PATH + 32] = L"";
	FILE *f = nullptr;
	HMODULE self = nullptr;
	if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                       reinterpret_cast<LPCWSTR>(&bot_settings), &self) &&
	    GetModuleFileNameW(self, path, MAX_PATH) < MAX_PATH)
		if (wchar_t *slash = wcsrchr(path, L'\\')) {
			wcscpy_s(slash + 1, path + std::size(path) - slash - 1, L"shogobot.ini");
			f = _wfsopen(path, L"r", _SH_DENYNO);
		}
	if (!f) {
		const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
		if (!n || n >= MAX_PATH)
			return s;
		wcscat_s(path, L"\\shogobot\\shogobot.ini");
		f = _wfsopen(path, L"r", _SH_DENYNO);
	}
	if (!f)
		return s;
	BotSettings out = s;
	char line[256], key[64], value[64];
	int number = 0;
	bool ok = true;
	while (ok && fgets(line, sizeof line, f)) {
		++number;
		if (char *h = strchr(line, '#'))
			*h = 0;
		if (line[strspn(line, " \t\r\n")])
			ok = sscanf_s(line, " %63[^= \t] = %63s", key, (unsigned)sizeof key, value, (unsigned)sizeof value) == 2 &&
			     parse_line(key, value, out);
	}
	fclose(f);
	if (!ok) {
		sb_log("bots: %s line %d not understood: settings file ignored", sb_utf8(path).c_str(), number);
		return s;
	}
	sb_log("bots: settings from %s", sb_utf8(path).c_str());
	return out;
}
} // namespace

const BotSettings &bot_settings()
{
	static const BotSettings s = [] {
		BotSettings t = load();
		char v[64];
		for (auto [name, key] : {std::pair{"SHOGOBOT_BOTS", "bots"}, {"SHOGOBOT_SKILL", "skill"}}) { // from the launcher
			const DWORD n = GetEnvironmentVariableA(name, v, sizeof v);
			BotSettings with = t;
			if (n && n < sizeof v && parse_line(key, v, with))
				t = with;
			else if (n)
				sb_log("bots: %s not understood", name);
		}
		return t;
	}();
	return s;
}

float bot_angle(float a, float b)
{
	return remainderf(a - b, 2 * kPi);
}

float bot_turn(float current, float wanted, float step)
{
	const float d = bot_angle(wanted, current);
	return bot_angle(fabsf(d) <= step ? wanted : current + (d > 0 ? step : -step), 0);
}

const BotWeapon *bot_weapon(int id)
{
	// Bands: splash hurts the shooter for a second, so never inside the radius; hit-scan bands follow the spread.
	// Left out: the Kato grenade (17) flies at most 280 units and bursts 300 wide, the squeaky toy (21) does nothing,
	// and the server would also let a player on foot use the mechs' weapons (0-12), which no client does.
	static const BotWeapon table[] = {
	    {13, "pistols", .35f, 0, 2000, 0, .15f, 1.97f, 1.2f, 22},
	    {14, "shotgun", .75f, 0, 450, 0, 1.13f, 0, 1.6f, 10},
	    {15, "assault rifle", .8f, 0, 4000, 0, .1f, .8f, .9f, 50},
	    {16, "energy grenades", .6f, 300, 1000, 2000, 1.1f, 0, .9f, 6, false, true, true},
	    {18, "machinegun", .85f, 0, 900, 0, .09f, .8f, 1.3f, 30},
	    {19, "TOW", .9f, 400, 2500, 2000, .4f, 2.03f, 1.9f, 3, false, true},
	    {22, "tanto", .2f, 0, 120, 0, .6f, 0, .7f, 0, true},
	};
	for (auto &w : table)
		if (w.id == id)
			return &w;
	return nullptr;
}

float bot_weapon_score(const BotWeapon &w, float distance)
{
	if (distance > w.far_ || distance < w.near_)
		return 0;
	return w.preference;
}
