// Client messages for bots and the message trace. The game reads every client message through the
// virtual ReadFromMessage* functions of ServerDE (vtable +0x40..), so we give its ServerDE object a copy of
// the vtable in which those slots know our own messages; engine messages go on to the engine's functions.
// Values are stored raw, in the order written (Documentation/engine/interface.md).
#include "dll/shogobot.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace
{
constexpr int kSlots = 96; // copied; the game uses the first 70
constexpr int kFloat = 0x40 / 4, kByte = 0x44 / 4, kWord = 0x48 / 4, kDword = 0x4c / 4, kVector = 0x54 / 4,
              kCompVector = 0x58 / 4, kCompPos = 0x5c / 4, kRotation = 0x60 / 4, kObject = 0x64 / 4, kHString = 0x68 / 4;

struct Reader {
	uint32_t magic;
	const uint8_t *data;
	uint32_t len, pos;
};
constexpr uint32_t kMagic = 0x53624d73; // 'sMbS'

void *g_vtable[kSlots];
void *g_engine[kSlots];
Reader *g_current; // the bot message being delivered (server thread)

char g_line[512];
size_t g_line_len;
bool g_tracing;

void add(const char *fmt, ...)
{
	if (!g_tracing || g_line_len + 1 >= sizeof g_line)
		return;
	va_list ap;
	va_start(ap, fmt);
	int n = _vsnprintf_s(g_line + g_line_len, sizeof g_line - g_line_len, _TRUNCATE, fmt, ap);
	va_end(ap);
	g_line_len = n < 0 ? sizeof g_line : g_line_len + n;
}

void take(void *out, size_t n)
{
	Reader *r = g_current;
	if (r->pos + n > r->len) {
		memset(out, 0, n);
		sb_log("message: read of %u bytes past the end", (unsigned)n);
		return;
	}
	memcpy(out, r->data + r->pos, n);
	r->pos += static_cast<uint32_t>(n);
}

bool ours(void *msg)
{
	return g_current && msg == g_current;
}

// thiscall slots (ecx = ServerDE, callee pops), written as fastcall with an unused edx.
template <class T, int Slot> T __fastcall rd_value(void *de, void *edx, void *msg)
{
	T v{};
	if (ours(msg)) {
		if constexpr (Slot == kHString) {
			const char *s = reinterpret_cast<const char *>(g_current->data + g_current->pos);
			uint32_t n = static_cast<uint32_t>(strnlen(s, g_current->len - g_current->pos));
			char text[128];
			strncpy_s(text, s, n < sizeof text ? n : sizeof text - 1);
			g_current->pos += n + 1 <= g_current->len - g_current->pos ? n + 1 : n;
			v = sb_de<T(__cdecl *)(const char *)>(0x74)(text); // CreateString
		} else {
			take(&v, sizeof v);
		}
		return v;
	}
	v = reinterpret_cast<T(__fastcall *)(void *, void *, void *)>(g_engine[Slot])(de, edx, msg);
	if constexpr (Slot == kFloat)
		add(" f%.3f", v);
	else if constexpr (Slot == kHString)
		add(" s'%s'", v ? sb_de<const char *(__cdecl *)(T)>(0x84)(v) : "");
	else if constexpr (Slot == kObject)
		add(" o%p", v);
	else
		add(Slot == kByte ? " b%u" : Slot == kWord ? " w%04x" : " d%08x", static_cast<unsigned>(v));
	return v;
}

template <int Slot, int N> void __fastcall rd_floats(void *de, void *edx, void *msg, float *out)
{
	if (ours(msg)) {
		take(out, N * sizeof(float));
		return;
	}
	reinterpret_cast<void(__fastcall *)(void *, void *, void *, float *)>(g_engine[Slot])(de, edx, msg, out);
	add(N == 4 ? " r(%.3f %.3f %.3f" : " v(%.2f %.2f %.2f", out[0], out[1], out[2]);
	if constexpr (N == 4)
		add(" %.3f", out[3]);
	add(")");
}
} // namespace

void sb_msg_attach(void *server_de)
{
	void ***vt = static_cast<void ***>(server_de);
	if (*vt == g_vtable)
		return;
	memcpy(g_engine, *vt, sizeof g_engine);
	memcpy(g_vtable, *vt, sizeof g_vtable);
	g_vtable[kFloat] = reinterpret_cast<void *>(rd_value<float, kFloat>);
	g_vtable[kByte] = reinterpret_cast<void *>(rd_value<uint8_t, kByte>);
	g_vtable[kWord] = reinterpret_cast<void *>(rd_value<uint16_t, kWord>);
	g_vtable[kDword] = reinterpret_cast<void *>(rd_value<uint32_t, kDword>);
	g_vtable[kObject] = reinterpret_cast<void *>(rd_value<void *, kObject>);
	g_vtable[kHString] = reinterpret_cast<void *>(rd_value<void *, kHString>);
	g_vtable[kVector] = reinterpret_cast<void *>(rd_floats<kVector, 3>);
	g_vtable[kCompVector] = reinterpret_cast<void *>(rd_floats<kCompVector, 3>);
	g_vtable[kCompPos] = reinterpret_cast<void *>(rd_floats<kCompPos, 3>);
	g_vtable[kRotation] = reinterpret_cast<void *>(rd_floats<kRotation, 4>);
	*vt = g_vtable;
}

void SbMessage::put(const void *p, size_t n)
{
	if (len + n > sizeof data) {
		sb_log("message: overflow");
		return;
	}
	memcpy(data + len, p, n);
	len += static_cast<uint32_t>(n);
}

void sb_msg_deliver(void *client, uint8_t id, const SbMessage &m)
{
	Reader r = {kMagic, m.data, m.len, 0};
	g_current = &r;
	sb_shell_message(client, id, &r);
	g_current = nullptr;
	if (r.pos != r.len)
		sb_log("message 0x%02x: %u of %u bytes read", id, r.pos, r.len);
}

void sb_msg_trace_begin()
{
	static const bool on = GetEnvironmentVariableW(L"SHOGOBOT_MSGTRACE", nullptr, 0) != 0;
	g_tracing = on && !g_current;
	g_line_len = 0;
	g_line[0] = 0;
}

void sb_msg_trace_end(void *client, uint8_t id)
{
	if (!g_tracing)
		return;
	g_tracing = false;
	// The frequent player update: the first 20, then one in 100.
	static unsigned n;
	if (id == 0x64 && n++ > 20 && n % 100)
		return;
	sb_log("msg client %p id 0x%02x:%s", client, id, g_line);
}
