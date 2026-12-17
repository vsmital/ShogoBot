#include "dll/nav.h"
#include "dll/shogobot.h"

#include <mutex>
#include <thread>

namespace
{
std::mutex g_lock;
std::shared_ptr<const SbNav> g_ready;
unsigned g_generation;

std::shared_ptr<SbNav> build(const std::string &name)
{
	auto nav = std::make_shared<SbNav>();
	wchar_t exe[MAX_PATH];
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	std::wstring dir = exe;
	dir.resize(dir.find_last_of(L"\\/"));
	std::vector<uint8_t> bytes;
	std::string error;
	if (!shogo::rez_read(shogo::rez_sources(GetCommandLineW(), dir), name, bytes)) {
		sb_log("nav: %s not found in the game's resources", name.c_str());
		return nullptr;
	}
	if (!shogo::read_world(bytes, nav->data, error) || !nav->collision.build(nav->data.main.model, error)) {
		sb_log("nav: %s: %s", name.c_str(), error.c_str());
		return nullptr;
	}
	sb_log("nav: %s ready, %zu triangles", name.c_str(), nav->collision.triangles());
	return nav;
}
} // namespace

void sb_nav_world_started(const char *name)
{
	unsigned generation;
	{
		std::lock_guard<std::mutex> lock(g_lock);
		g_ready.reset();
		generation = ++g_generation;
	}
	if (!name)
		return;
	std::thread([name = std::string(name), generation] {
		auto nav = build(name);
		std::lock_guard<std::mutex> lock(g_lock);
		if (generation == g_generation)
			g_ready = nav;
	}).detach();
}

std::shared_ptr<const SbNav> sb_nav()
{
	std::lock_guard<std::mutex> lock(g_lock);
	return g_ready;
}
