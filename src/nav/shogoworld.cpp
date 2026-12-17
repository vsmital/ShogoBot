#include "nav/shogoworld.h"
#include <cstring>
#include <fstream>
#include <windows.h>
#include <shellapi.h>

namespace shogo
{
namespace
{
struct Reader
{
    std::span<const std::uint8_t> b;
    std::size_t p = 0;
    bool ok = true;

    bool need(std::size_t n)
    {
        if (!ok || n > b.size() - p)
            ok = false;
        return ok;
    }
    template <class T> T get()
    {
        T v{};
        if (need(sizeof v)) {
            std::memcpy(&v, b.data() + p, sizeof v);
            p += sizeof v;
        }
        return v;
    }
    std::uint8_t u8() { return get<std::uint8_t>(); }
    std::uint16_t u16() { return get<std::uint16_t>(); }
    std::uint32_t u32() { return get<std::uint32_t>(); }
    float f32() { return get<float>(); }
    DVector vec()
    {
        DVector v;
        v.x = f32();
        v.y = f32();
        v.z = f32();
        return v;
    }
    void skip(std::size_t n)
    {
        if (need(n))
            p += n;
    }
    std::string str()
    {
        std::size_t n = u16();
        if (!need(n))
            return {};
        std::string s(reinterpret_cast<const char *>(b.data() + p), n);
        p += n;
        return s;
    }
};

// One BSP record (world.md "BSP record"); `end` is the record's next_ofs.
bool read_bsp(Reader &r, std::size_t end, WorldBsp &out, std::string &error)
{
    auto &m = out.model;
    r.skip(32);
    r.u32(); // flags
    m.name = r.str();
    r.u32();
    std::uint32_t c[10];
    for (auto &v : c)
        v = r.u32();
    const auto points = c[0], planes = c[1], surfaces = c[2], portals = c[3], polygons = c[4], leaves = c[5],
               nodes = c[9];
    if (!r.ok || points > 1000000 || planes > 1000000 || surfaces > 1000000 || polygons > 1000000 ||
        leaves > 1000000 || nodes > 1000000 || portals > 100000) {
        error = "BSP counts";
        return false;
    }
    r.u32();
    out.min = r.vec();
    out.max = r.vec();
    out.center = r.vec();
    r.skip(r.u32()); // texture name block
    r.u32();         // texture count
    std::vector<std::pair<std::uint8_t, std::uint8_t>> sizes(polygons);
    for (auto &s : sizes) {
        s.first = r.u8();
        s.second = r.u8();
    }
    for (std::uint32_t i = 0; i < leaves && r.ok; ++i) {
        auto n = r.u16();
        if (n == 0xffff)
            r.u16();
        else
            for (std::uint32_t j = 0; j < n && r.ok; ++j) {
                r.u16();
                r.skip(r.u16());
            }
        r.skip(r.u16() * 4u + 4);
    }
    m.planes.resize(planes);
    for (auto &pl : m.planes) {
        pl.normal = r.vec();
        pl.distance = r.f32();
    }
    m.surfaces.resize(surfaces);
    for (std::uint32_t i = 0; i < surfaces && r.ok; ++i) {
        auto &s = m.surfaces[i];
        r.skip(60 + 12);
        r.u16(); // texture
        s.plane = r.u32();
        s.flags = r.u32();
        r.skip(4);
        if (auto effect = r.u8()) {
            if (effect != 1) {
                error = "surface effect";
                return false;
            }
            r.str();
            r.str();
        }
        s.texture_flags = r.u16();
        if (s.plane >= planes) {
            error = "surface plane";
            return false;
        }
    }
    m.polygons.resize(polygons);
    for (std::uint32_t i = 0; i < polygons && r.ok; ++i) {
        auto &poly = m.polygons[i];
        r.skip(12);
        poly.surface = r.u32();
        const unsigned base = sizes[i].first, all = base + sizes[i].second;
        poly.points.resize(base);
        for (unsigned k = 0; k < all && r.ok; ++k) {
            auto index = r.u16();
            r.skip(3);
            if (k < base)
                poly.points[k] = index;
            if (index >= points) {
                error = "polygon point";
                return false;
            }
        }
        if (poly.surface >= surfaces) {
            error = "polygon surface";
            return false;
        }
    }
    r.skip(34ull * nodes);
    for (std::uint32_t i = 0; i < portals && r.ok; ++i) {
        r.str();
        r.skip(4 + 2 + 24);
    }
    m.points.resize(points);
    for (auto &pt : m.points)
        pt = r.vec();
    if (!r.ok || end < r.p || end > r.b.size()) {
        error = "BSP length";
        return false;
    }
    r.p = end; // PBlock grid, root node and runtime tail
    return true;
}
} // namespace

bool read_world(std::span<const std::uint8_t> bytes, World &world, std::string &error)
{
    world = {};
    Reader r{bytes};
    world.version = r.u32();
    const auto objects = r.u32(), geometry = r.u32();
    if (!r.ok || world.version != 56 || objects > bytes.size() ||
        geometry > bytes.size() || geometry < objects) {
        error = "header";
        return false;
    }
    r.p = objects;
    const auto count = r.u32();
    for (std::uint32_t i = 0; i < count && r.ok; ++i) {
        const auto size = r.u16();
        const auto end = r.p + size;
        WorldObject o;
        o.class_name = r.str();
        const auto props = r.u32();
        for (std::uint32_t j = 0; j < props && r.ok; ++j) {
            auto name = r.str();
            auto type = r.u8();
            r.u32();
            auto n = r.u16();
            const auto at = r.p;
            if (type == 0) {
                auto v = r.str();
                if (name == "Name")
                    o.name = v;
                o.strings[name] = std::move(v);
            } else if (type == 1 && n == 12) {
                auto v = r.vec();
                if (name == "Pos") {
                    o.pos = v;
                    o.has_pos = true;
                }
                o.vectors[name] = v;
            } else if (type == 5 && n >= 1)
                o.numbers[name] = r.u8();
            else if (n == 4)
                o.numbers[name] = r.f32();
            r.p = at;
            r.skip(n);
        }
        if (!r.ok || r.p != end) {
            error = "object " + std::to_string(i);
            return false;
        }
        world.objects.push_back(std::move(o));
    }
    if (!r.ok || r.p != geometry) {
        error = "object section";
        return false;
    }
    auto next = r.u32();
    if (!read_bsp(r, next, world.main, error))
        return false;
    const auto models = r.u32();
    if (!r.ok || models > 10000) {
        error = "model count";
        return false;
    }
    world.models.resize(models);
    for (auto &m : world.models) {
        next = r.u32();
        if (!r.ok || !read_bsp(r, next, m, error)) {
            error = "model: " + error;
            return false;
        }
    }
    return true;
}

std::vector<std::wstring> rez_sources(const wchar_t *command_line, const std::wstring &game_dir)
{
    std::vector<std::wstring> out;
    int argc = 0;
    if (wchar_t **argv = CommandLineToArgvW(command_line, &argc)) {
        for (int i = 0; i + 1 < argc; ++i)
            if (!_wcsicmp(argv[i], L"-rez")) {
                std::wstring p = argv[++i];
                out.push_back(p.size() > 1 && p[1] == L':' ? p : game_dir + L"\\" + p);
            }
        LocalFree(argv);
    }
    if (out.empty()) // the part of Shogo.exe's list that can hold worlds
        out = {game_dir + L"\\SHOGO.REZ", game_dir + L"\\ShogoP.rez"};
    return out;
}

namespace
{
std::string lower(std::string s)
{
    for (auto &ch : s)
        if (ch == '\\')
            ch = '/';
        else if (ch >= 'A' && ch <= 'Z')
            ch = static_cast<char>(ch - 'A' + 'a');
    return s;
}

// REZ v1 (tools/rez.py): find one file by path, case-insensitive.
bool rez_find(std::ifstream &f, std::uint32_t off, std::uint32_t size, const std::string &want, const std::string &prefix,
              int depth, std::uint32_t &at, std::uint32_t &len)
{
    if (!size || depth > 32 || size > (64u << 20))
        return false;
    std::vector<std::uint8_t> b(size);
    f.seekg(off);
    if (!f.read(reinterpret_cast<char *>(b.data()), size))
        return false;
    Reader r{b};
    while (r.ok && r.p < b.size()) {
        const auto kind = r.u32(), pos = r.u32(), n = r.u32();
        r.u32();
        auto cstr = [&] {
            std::string s;
            while (r.ok && r.p < b.size() && b[r.p])
                s += static_cast<char>(b[r.p++]);
            r.skip(1);
            return s;
        };
        if (kind == 1) {
            auto name = lower(cstr());
            auto path = prefix + name + "/";
            if (!r.ok)
                return false;
            if (want.compare(0, path.size(), path) == 0 &&
                rez_find(f, pos, n, want, path, depth + 1, at, len))
                return true;
        } else {
            r.u32();
            const auto ext = r.u32(), keys = r.u32();
            auto name = lower(cstr());
            cstr();
            r.skip(4ull * keys);
            std::string e;
            for (int s = 24; s >= 0; s -= 8)
                if (char ch = static_cast<char>((ext >> s) & 255))
                    e += static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch);
            if (r.ok && prefix + name + (e.empty() ? "" : "." + e) == want) {
                at = pos;
                len = n;
                return true;
            }
        }
    }
    return false;
}
} // namespace

bool rez_read(const std::vector<std::wstring> &sources, const std::string &path, std::vector<std::uint8_t> &out,
              std::wstring *from)
{
    const auto want = lower(path);
    for (auto it = sources.rbegin(); it != sources.rend(); ++it) {
        const DWORD attr = GetFileAttributesW(it->c_str());
        if (attr == INVALID_FILE_ATTRIBUTES)
            continue;
        std::uint32_t at = 0, len = 0;
        std::ifstream f;
        if (attr & FILE_ATTRIBUTE_DIRECTORY) {
            std::wstring file = *it + L"\\";
            for (char ch : path)
                file += ch == '/' ? L'\\' : static_cast<wchar_t>(static_cast<unsigned char>(ch));
            f.open(file, std::ios::binary);
            if (!f)
                continue;
            f.seekg(0, std::ios::end);
            len = static_cast<std::uint32_t>(f.tellg());
        } else {
            f.open(*it, std::ios::binary);
            std::uint8_t head[168];
            if (!f.read(reinterpret_cast<char *>(head), sizeof head) || head[0] != '\r' || head[126] != 26)
                continue;
            std::uint32_t v[3];
            std::memcpy(v, head + 127, sizeof v);
            if (v[0] != 1 || !rez_find(f, v[1], v[2], want, "", 0, at, len))
                continue;
        }
        out.resize(len);
        f.clear();
        f.seekg(at);
        if (!f.read(reinterpret_cast<char *>(out.data()), len))
            continue;
        if (from)
            *from = *it;
        return true;
    }
    return false;
}
} // namespace shogo
