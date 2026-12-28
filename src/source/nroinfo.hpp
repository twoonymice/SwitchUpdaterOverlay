#pragma once
// SwitchUpdater.ovl 1.6.0: read-only NRO inspection (NACP identity, embedded RomFS listing,
// dynamic symbol names for shared-ABI checks). Reads small slices from disk, never the whole file.
#include "sdio.hpp"

namespace nroinfo {

inline uint32_t u32at(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
inline uint64_t u64at(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return v; }
inline bool rd(FILE* f, uint64_t off, void* dst, size_t n) {
    if (std::fseek(f, static_cast<long>(off), SEEK_SET) != 0) return false;
    return std::fread(dst, 1, n, f) == n;
}

struct Identity {
    bool valid = false;
    std::string title, author, version;
    uint64_t romfsOff = 0, romfsSize = 0;
};

inline Identity identity(const std::string& rel) {
    Identity id;
    FILE* f = std::fopen(sdio::abs(rel).c_str(), "rb");
    if (!f) return id;
    uint8_t h[0x20];
    if (!rd(f, 0, h, sizeof h) || std::memcmp(h + 0x10, "NRO0", 4) != 0) { std::fclose(f); return id; }
    id.valid = true;
    uint32_t nroSize = u32at(h + 0x18);
    uint8_t a[0x38];
    if (rd(f, nroSize, a, sizeof a) && std::memcmp(a, "ASET", 4) == 0) {
        uint64_t nacpOff = u64at(a + 0x18), nacpSize = u64at(a + 0x20);
        uint64_t rOff = u64at(a + 0x28), rSize = u64at(a + 0x30);
        if (nacpSize >= 0x3070) {
            char buf[0x100];
            auto str = [&](uint64_t o, size_t n) {
                if (!rd(f, nroSize + nacpOff + o, buf, n)) return std::string();
                buf[n - 1] = 0;
                return std::string(buf);
            };
            id.title = str(0, 0x100);
            id.author = str(0x200, 0x100);
            id.version = str(0x3060, 0x10);
        }
        if (rSize >= 0x50) { id.romfsOff = nroSize + rOff; id.romfsSize = rSize; }
    }
    std::fclose(f);
    return id;
}

struct RomFile { std::string path; uint64_t off; uint64_t size; };

// Lists files under one top-level RomFS folder (e.g. "sd").
inline bool listRomfs(const std::string& rel, const Identity& id, const std::string& top, std::vector<RomFile>& out) {
    out.clear();
    if (!id.romfsSize) return false;
    FILE* f = std::fopen(sdio::abs(rel).c_str(), "rb");
    if (!f) return false;
    uint8_t h[0x50];
    if (!rd(f, id.romfsOff, h, sizeof h) || u64at(h) != 0x50) { std::fclose(f); return false; }
    uint64_t dOff = u64at(h + 0x18), dSize = u64at(h + 0x20);
    uint64_t fOff = u64at(h + 0x38), fSize = u64at(h + 0x40);
    uint64_t dataOff = u64at(h + 0x48);
    if (dSize < 0x18 || dSize > 128 * 1024 || fSize > 256 * 1024 ||
        dOff + dSize > id.romfsSize || fOff + fSize > id.romfsSize || dataOff > id.romfsSize) { std::fclose(f); return false; }
    std::vector<uint8_t> dirs(dSize), files(fSize);
    bool ok = rd(f, id.romfsOff + dOff, dirs.data(), dSize) && (fSize == 0 || rd(f, id.romfsOff + fOff, files.data(), fSize));
    std::fclose(f);
    if (!ok) return false;
    const uint32_t NONE = 0xFFFFFFFF;
    auto dirOk = [&](uint32_t o) { return o != NONE && o + 0x18 <= dirs.size() && o + 0x18 + u32at(&dirs[o + 0x14]) <= dirs.size(); };
    auto fileOk = [&](uint32_t o) { return o != NONE && o + 0x20 <= files.size() && o + 0x20 + u32at(&files[o + 0x1C]) <= files.size(); };
    auto dname = [&](uint32_t o) { return std::string(reinterpret_cast<char*>(&dirs[o + 0x18]), u32at(&dirs[o + 0x14])); };
    auto fname = [&](uint32_t o) { return std::string(reinterpret_cast<char*>(&files[o + 0x20]), u32at(&files[o + 0x1C])); };

    uint32_t start = NONE;
    int guard = 0;
    for (uint32_t c = u32at(&dirs[0x8]); dirOk(c) && guard++ < 4096; c = u32at(&dirs[c + 4]))
        if (dname(c) == top) { start = c; break; }
    if (start == NONE) return false;

    struct Item { uint32_t dir; std::string prefix; int depth; };
    std::vector<Item> stack{{start, "", 0}};
    int visited = 0;
    while (!stack.empty()) {
        Item it = stack.back(); stack.pop_back();
        if (++visited > 4096 || it.depth > 16) return false;
        for (uint32_t c = u32at(&dirs[it.dir + 0xC]); fileOk(c); c = u32at(&files[c + 4])) {
            std::string p = it.prefix + fname(c);
            uint64_t o = u64at(&files[c + 8]), s = u64at(&files[c + 0x10]);
            if (!sdio::safeRel(p) || dataOff + o + s > id.romfsSize) return false;
            out.push_back({p, id.romfsOff + dataOff + o, s});
            if (out.size() > 2048) return false;
        }
        for (uint32_t c = u32at(&dirs[it.dir + 0x8]); dirOk(c); c = u32at(&dirs[c + 4])) {
            stack.push_back({c, it.prefix + dname(c) + "/", it.depth + 1});
            if (stack.size() > 4096) return false;
        }
    }
    return !out.empty();
}

inline bool extractRomFile(const std::string& nro, const RomFile& rf, const std::string& dst) {
    FILE* in = std::fopen(sdio::abs(nro).c_str(), "rb");
    if (!in) return false;
    if (std::fseek(in, static_cast<long>(rf.off), SEEK_SET) != 0 || !sdio::mkdirs(sdio::dirOf(dst))) { std::fclose(in); return false; }
    std::string tmp = dst + ".su-new";
    FILE* out = std::fopen(sdio::abs(tmp).c_str(), "wb");
    if (!out) { std::fclose(in); return false; }
    std::vector<char> buf(8192);
    uint64_t left = rf.size; bool ok = true;
    while (left) {
        size_t n = static_cast<size_t>(std::min<uint64_t>(left, buf.size()));
        if (std::fread(buf.data(), 1, n, in) != n || std::fwrite(buf.data(), 1, n, out) != n) { ok = false; break; }
        left -= n;
    }
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    if (!ok || !sdio::replaceFile(tmp, dst)) { sdio::removeFile(tmp); return false; }
    return true;
}

// Collects dynamic symbols whose names start with one of the given prefixes.
struct Symbols { std::vector<std::string> imports, exports; };
inline bool symbols(const std::string& rel, const std::vector<std::string>& prefixes, Symbols& out) {
    out.imports.clear(); out.exports.clear();
    FILE* f = std::fopen(sdio::abs(rel).c_str(), "rb");
    if (!f) return false;
    bool ok = false;
    do {
        uint8_t h[0x20];
        if (!rd(f, 0, h, sizeof h) || std::memcmp(h + 0x10, "NRO0", 4) != 0) break;
        uint32_t nroSize = u32at(h + 0x18), mod0 = u32at(h + 4);
        uint8_t m[8];
        if (mod0 + 8 > nroSize || !rd(f, mod0, m, 8) || std::memcmp(m, "MOD0", 4) != 0) break;
        int64_t dyn = static_cast<int64_t>(mod0) + static_cast<int32_t>(u32at(m + 4));
        if (dyn <= 0 || dyn + 16 > nroSize) break;
        uint64_t symtab = 0, strtab = 0, strsz = 0, hash = 0;
        for (int i = 0; i < 64; ++i) {
            uint8_t e[16];
            if (dyn + i * 16 + 16 > nroSize || !rd(f, dyn + i * 16, e, 16)) break;
            uint64_t tag = u64at(e), val = u64at(e + 8);
            if (tag == 0) break;
            if (tag == 6) symtab = val; else if (tag == 5) strtab = val; else if (tag == 10) strsz = val; else if (tag == 4) hash = val;
        }
        if (!symtab || !strtab || strtab >= nroSize || symtab >= nroSize) break;
        uint64_t count = 0;
        if (hash && hash + 8 <= nroSize) { uint8_t hh[8]; if (rd(f, hash, hh, 8)) count = u32at(hh + 4); }
        if (!count && strtab > symtab) count = (strtab - symtab) / 24;
        if (!count || count > 20000 || symtab + count * 24 > nroSize) break;
        if (!strsz || strsz > 256 * 1024 || strtab + strsz > nroSize) break;
        std::vector<char> strs(strsz + 1, 0);
        if (!rd(f, strtab, strs.data(), strsz)) break;
        std::vector<uint8_t> chunk(24 * 128);
        bool good = true;
        for (uint64_t i = 0; i < count && good; i += 128) {
            uint64_t n = std::min<uint64_t>(128, count - i);
            if (!rd(f, symtab + i * 24, chunk.data(), n * 24)) { good = false; break; }
            for (uint64_t k = 0; k < n; ++k) {
                const uint8_t* s = &chunk[k * 24];
                uint32_t name = u32at(s);
                uint16_t shndx; std::memcpy(&shndx, s + 6, 2);
                if (!name || name >= strsz) continue;
                const char* nm = &strs[name];
                for (const auto& p : prefixes) {
                    if (std::strncmp(nm, p.c_str(), p.size()) == 0) {
                        (shndx == 0 ? out.imports : out.exports).push_back(nm);
                        break;
                    }
                }
            }
        }
        ok = good;
    } while (false);
    std::fclose(f);
    return ok;
}

} // namespace nroinfo
