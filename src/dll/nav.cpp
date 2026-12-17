#include "dll/nav.h"
#include "dll/shogobot.h"

#include <fstream>
#include <mutex>
#include <thread>

namespace
{
std::mutex g_lock;
std::shared_ptr<const SbNav> g_ready;
unsigned g_generation;
HANDLE g_worker; // builds at idle priority; null once it is done or has waited too long
DWORD g_worker_at;

// Cache file for a graph key: %LOCALAPPDATA%/shogobot/nav/<key>.nav (the key covers every input).
std::wstring cache_path(const OpenBlood2::Sha256Digest &key)
{
	wchar_t dir[MAX_PATH];
	if (!GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH))
		return {};
	std::wstring path = std::wstring(dir) + L"\\shogobot";
	CreateDirectoryW(path.c_str(), nullptr);
	path += L"\\nav";
	CreateDirectoryW(path.c_str(), nullptr);
	auto text = OpenBlood2::digest_text(key);
	return path + L"\\" + std::wstring(text.begin(), text.end()) + L".nav";
}

std::shared_ptr<SbNav> build(const std::string &name, float run_scale)
{
	auto nav = std::make_shared<SbNav>();
	nav->run_scale = run_scale;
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
	if (!shogo::read_world(bytes, nav->world, error) || !shogo::build_collision(*nav, error)) {
		sb_log("nav: %s: %s", name.c_str(), error.c_str());
		return nullptr;
	}
	const ULONGLONG start = GetTickCount64();
	const auto agent = shogo::on_foot_agent(run_scale);
	const auto key = OpenBlood2::navigation_key(nav->graph_collision, agent).finish();
	const auto path = cache_path(key);
	bool cached = false;
	if (std::ifstream in(path, std::ios::binary); in) {
		std::vector<uint8_t> image((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		cached = nav->graph.deserialize(image, key, nav->graph_collision.revision(), error);
		if (!cached)
			sb_log("nav: %s cache refused: %s", name.c_str(), error.c_str());
	}
	if (!cached) {
		if (!nav->graph.build(nav->graph_collision, agent, error)) {
			sb_log("nav: %s graph: %s", name.c_str(), error.c_str());
			return nullptr;
		}
		const auto image = nav->graph.serialize(key);
		const auto tmp = path + L"." + std::to_wstring(GetCurrentProcessId());
		std::ofstream(tmp, std::ios::binary | std::ios::trunc)
		    .write(reinterpret_cast<const char *>(image.data()), static_cast<std::streamsize>(image.size()));
		if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
			DeleteFileW(tmp.c_str());
	}
	const ULONGLONG linked = GetTickCount64();
	if (!shogo::link_movers(*nav, error)) {
		sb_log("nav: %s links: %s", name.c_str(), error.c_str());
		return nullptr;
	}
	sb_log("nav: %s ready%s: run speed %.2f, %zu nodes, %zu edges, %zu lift links, %zu ladder links, %zu hops, %zu doors, %zu breakables, "
	       "graph %.2f s, links %.2f s",
	       name.c_str(), cached ? " (cached graph)" : "", run_scale, nav->graph.nodes().size(), nav->graph.edges().size(), nav->rides.size(),
	       nav->climbs.size(), nav->hops, nav->doors.size(), nav->breakables.size(), (linked - start) / 1000.0,
	       (GetTickCount64() - linked) / 1000.0);
	return nav;
}
} // namespace

void sb_nav_world_started(const char *name, float run_scale)
{
	unsigned generation;
	{
		std::lock_guard<std::mutex> lock(g_lock);
		g_ready.reset();
		generation = ++g_generation;
	}
	if (!name)
		return;
	std::thread worker([name = std::string(name), generation, run_scale] {
		if (DWORD_PTR own, all; GetEnvironmentVariableW(L"SHOGOBOT_FRAMES", nullptr, 0) && GetProcessAffinityMask(GetCurrentProcess(), &own, &all))
			sb_log("nav: the game may use processors %llx of %llx", static_cast<unsigned long long>(own), static_cast<unsigned long long>(all));
		// The game keeps its process on one processor: it goes first, or a map starts at half the frame rate.
		SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
		auto nav = build(name, run_scale);
		std::lock_guard<std::mutex> lock(g_lock);
		if (generation == g_generation)
			g_ready = nav;
	});
	std::lock_guard<std::mutex> lock(g_lock);
	if (g_worker)
		CloseHandle(g_worker);
	g_worker = nullptr;
	DuplicateHandle(GetCurrentProcess(), worker.native_handle(), GetCurrentProcess(), &g_worker, THREAD_SET_INFORMATION, FALSE, 0);
	g_worker_at = GetTickCount();
	worker.detach();
}

std::shared_ptr<const SbNav> sb_nav()
{
	std::lock_guard<std::mutex> lock(g_lock);
	if (g_worker && (g_ready || GetTickCount() - g_worker_at > 20000)) {
		if (!g_ready) { // a game that never waits would leave it no time at all
			SetThreadPriority(g_worker, THREAD_PRIORITY_NORMAL);
			sb_log("nav: not ready after 20 s, normal priority");
		}
		CloseHandle(g_worker);
		g_worker = nullptr;
	}
	return g_ready;
}
