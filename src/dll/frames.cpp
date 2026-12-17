// Test only (SHOGOBOT_FRAMES=1): every 5 s, the client's frame times and what the bots cost.
#include "dll/shogobot.h"

#include <string.h>

#include <algorithm>
#include <vector>

namespace
{
constexpr uint32_t kLimiter = 0xe6a0, kLimiterCall = 0xea05; // Client.exe: the MaxFPS limiter, called once a frame
using LimiterFn = void(__cdecl *)(uint32_t);
LimiterFn g_limiter;
double g_bots_ms, g_bots_worst;
// Client.exe: reads the server time that heads each position update, and sets the time the move is spread over.
constexpr uint32_t kUpdate = 0x58160, kUpdateCall = 0x57fe3, kUpdateRate = 0x8274c;
using UpdateFn = int(__cdecl *)(void *, void *);
UpdateFn g_update;
std::vector<double> g_update_gaps;
const int *g_update_rate;

double now_ms()
{
	LARGE_INTEGER t, f;
	QueryPerformanceCounter(&t);
	QueryPerformanceFrequency(&f);
	return 1000.0 * static_cast<double>(t.QuadPart) / static_cast<double>(f.QuadPart);
}

int __cdecl sb_update_read(void *a, void *b)
{
	static double last;
	const double t = now_ms();
	if (last > 0)
		g_update_gaps.push_back(t - last);
	last = t;
	return g_update(a, b);
}

void log_updates(double ms)
{
	auto &g = g_update_gaps;
	if (g.size() < 5)
		return;
	std::sort(g.begin(), g.end());
	const double spread = 1000.0 / std::max(*g_update_rate, 1);
	double frozen = 0;
	for (double v : g)
		frozen += std::max(0.0, v - spread);
	sb_log("updates: rate %d, %.1f a second, ms median %.1f 95%% %.1f worst %.1f; others stand still %.1f%% of the time", *g_update_rate,
	       1000.0 * static_cast<double>(g.size()) / ms, g[g.size() / 2], g[g.size() * 95 / 100], g.back(), 100 * frozen / ms);
	g.clear();
}

void __cdecl sb_frame(uint32_t ticks)
{
	static double last, since;
	static std::vector<double> gaps;
	const double t = now_ms();
	if (last > 0)
		gaps.push_back(t - last);
	else
		since = t;
	last = t;
	if (t - since >= 5000 && gaps.size() > 20) {
		std::sort(gaps.begin(), gaps.end());
		auto at = [&](double q) { return gaps[static_cast<size_t>(q * static_cast<double>(gaps.size() - 1))]; };
		auto over = [&](double ms) { return static_cast<int>(gaps.end() - std::upper_bound(gaps.begin(), gaps.end(), ms)); };
		sb_log("frames: %.1f fps, ms median %.1f 95%% %.1f 99%% %.1f worst %.1f, over 25 ms %d, over 50 ms %d; bots %.1f ms a second, worst %.1f",
		       1000.0 * static_cast<double>(gaps.size()) / (t - since), at(.5), at(.95), at(.99), gaps.back(), over(25), over(50),
		       1000 * g_bots_ms / (t - since), g_bots_worst);
		log_updates(t - since);
		gaps.clear();
		since = t;
		g_bots_ms = g_bots_worst = 0;
	}
	g_limiter(ticks);
}

// Sends the call at `at` to `with` instead of `target`.
bool redirect(HMODULE module, uint32_t at, uint32_t target, void *with)
{
	auto *call = reinterpret_cast<uint8_t *>(module) + at;
	int32_t to;
	memcpy(&to, call + 1, 4);
	if (call[0] != 0xe8 || call + 5 + to != reinterpret_cast<uint8_t *>(module) + target)
		return false;
	to = static_cast<int32_t>(static_cast<uint8_t *>(with) - (call + 5));
	DWORD old;
	if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old))
		return false;
	memcpy(call + 1, &to, 4);
	VirtualProtect(call, 5, old, &old);
	return true;
}
} // namespace

void sb_frames_attach(HMODULE client)
{
	if (!GetEnvironmentVariableW(L"SHOGOBOT_FRAMES", nullptr, 0))
		return;
	auto *base = reinterpret_cast<uint8_t *>(client);
	g_limiter = reinterpret_cast<LimiterFn>(base + kLimiter);
	g_update = reinterpret_cast<UpdateFn>(base + kUpdate);
	g_update_rate = reinterpret_cast<int *>(base + kUpdateRate);
	if (!redirect(client, kLimiterCall, kLimiter, reinterpret_cast<void *>(sb_frame)) ||
	    !redirect(client, kUpdateCall, kUpdate, reinterpret_cast<void *>(sb_update_read))) {
		sb_log("frames: unknown Client.exe");
		return;
	}
	sb_log("frames: timing");
}

BotTimer::BotTimer() : start(now_ms()) {}
BotTimer::~BotTimer()
{
	const double ms = now_ms() - start;
	g_bots_ms += ms;
	g_bots_worst = std::max(g_bots_worst, ms);
}
