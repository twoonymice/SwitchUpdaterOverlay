#pragma once
// SwitchUpdater.ovl 1.6.0: small SD-card file helpers shared by the kit, profile and Prelude code.
// Paths passed to these helpers are SD-relative ("atmosphere/config/system_settings.ini").
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sdio {

inline std::string& root() { static std::string r = "sdmc:/"; return r; }
inline std::string abs(const std::string& rel) { return root() + rel; }

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline bool ieq(const std::string& a, const std::string& b) { return lower(a) == lower(b); }
inline bool starts(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
inline bool ends(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}
inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}
inline std::string nameOf(const std::string& p) { size_t i = p.rfind('/'); return i == std::string::npos ? p : p.substr(i + 1); }
inline std::string dirOf(const std::string& p) { size_t i = p.rfind('/'); return i == std::string::npos ? std::string() : p.substr(0, i); }
inline std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> out; size_t a = 0;
    for (;;) {
        size_t b = s.find(d, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

// Relative SD path with no traversal and never inside emuMMC.
inline bool safeRel(const std::string& rel) {
    if (rel.empty() || rel[0] == '/' || rel.find(':') != std::string::npos || rel.find('\\') != std::string::npos) return false;
    for (const auto& part : split(rel, '/')) {
        if (part.empty() || part == "." || part == "..") return false;
        if (ieq(part, "emuMMC")) return false;
    }
    return true;
}

inline bool exists(const std::string& rel) { struct stat st; return stat(abs(rel).c_str(), &st) == 0; }
inline bool isFile(const std::string& rel) { struct stat st; return stat(abs(rel).c_str(), &st) == 0 && S_ISREG(st.st_mode); }
inline bool isDir(const std::string& rel) { struct stat st; return stat(abs(rel).c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
inline long long size(const std::string& rel) { struct stat st; return stat(abs(rel).c_str(), &st) == 0 ? static_cast<long long>(st.st_size) : -1; }
inline long long mtime(const std::string& rel) { struct stat st; return stat(abs(rel).c_str(), &st) == 0 ? static_cast<long long>(st.st_mtime) : 0; }

inline bool mkdirs(const std::string& rel) {
    if (rel.empty()) return true;
    if (isDir(rel)) return true;
    std::string cur;
    for (const auto& part : split(rel, '/')) {
        if (part.empty()) continue;
        cur = cur.empty() ? part : cur + "/" + part;
        if (!isDir(cur) && mkdir(abs(cur).c_str(), 0777) != 0 && !isDir(cur)) return false;
    }
    return true;
}

struct Entry { std::string name; bool dir; };
inline std::vector<Entry> list(const std::string& rel, size_t cap = 2048) {
    std::vector<Entry> out;
    DIR* d = opendir(abs(rel).c_str());
    if (!d) return out;
    while (struct dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n == "." || n == "..") continue;
        bool dir;
        if (e->d_type == DT_DIR) dir = true;
        else if (e->d_type == DT_REG) dir = false;
        else dir = isDir(rel.empty() ? n : rel + "/" + n);
        out.push_back({n, dir});
        if (out.size() >= cap) break;
    }
    closedir(d);
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return out;
}

// Bounded text read. Strips a UTF-8 BOM.
inline bool readText(const std::string& rel, std::string& out, size_t cap = 64 * 1024) {
    out.clear();
    FILE* f = std::fopen(abs(rel).c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0 || static_cast<size_t>(n) > cap) { std::fclose(f); return false; }
    out.resize(static_cast<size_t>(n));
    bool ok = n == 0 || std::fread(&out[0], 1, static_cast<size_t>(n), f) == static_cast<size_t>(n);
    std::fclose(f);
    if (!ok) { out.clear(); return false; }
    if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF && static_cast<unsigned char>(out[1]) == 0xBB && static_cast<unsigned char>(out[2]) == 0xBF) out.erase(0, 3);
    return true;
}

inline bool removeFile(const std::string& rel) { return std::remove(abs(rel).c_str()) == 0 || !exists(rel); }

// Replace dst with src (both SD-relative). Keeps dst recoverable if the swap fails.
inline bool replaceFile(const std::string& src, const std::string& dst) {
    if (!mkdirs(dirOf(dst))) return false;
    if (!exists(dst)) return std::rename(abs(src).c_str(), abs(dst).c_str()) == 0;
    std::string old = dst + ".su-old";
    removeFile(old);
    if (std::rename(abs(dst).c_str(), abs(old).c_str()) != 0) return false;
    if (std::rename(abs(src).c_str(), abs(dst).c_str()) != 0) {
        std::rename(abs(old).c_str(), abs(dst).c_str());
        return false;
    }
    removeFile(old);
    return true;
}

inline bool writeText(const std::string& rel, const std::string& body) {
    if (!mkdirs(dirOf(rel))) return false;
    std::string tmp = rel + ".su-new";
    FILE* f = std::fopen(abs(tmp).c_str(), "wb");
    if (!f) return false;
    bool ok = body.empty() || std::fwrite(body.data(), 1, body.size(), f) == body.size();
    if (std::fclose(f) != 0) ok = false;
    if (!ok || size(tmp) != static_cast<long long>(body.size())) { removeFile(tmp); return false; }
    if (!replaceFile(tmp, rel)) { removeFile(tmp); return false; }
    return true;
}

inline bool copyFile(const std::string& src, const std::string& dst) {
    FILE* in = std::fopen(abs(src).c_str(), "rb");
    if (!in) return false;
    if (!mkdirs(dirOf(dst))) { std::fclose(in); return false; }
    std::string tmp = dst + ".su-new";
    FILE* out = std::fopen(abs(tmp).c_str(), "wb");
    if (!out) { std::fclose(in); return false; }
    std::vector<char> buf(8192);
    bool ok = true;
    size_t n;
    while ((n = std::fread(buf.data(), 1, buf.size(), in)) > 0)
        if (std::fwrite(buf.data(), 1, n, out) != n) { ok = false; break; }
    if (std::ferror(in)) ok = false;
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    if (!ok) { removeFile(tmp); return false; }
    if (!replaceFile(tmp, dst)) { removeFile(tmp); return false; }
    return true;
}

// Move without overwriting.
inline bool move(const std::string& from, const std::string& to) {
    if (exists(to)) return false;
    if (!mkdirs(dirOf(to))) return false;
    return std::rename(abs(from).c_str(), abs(to).c_str()) == 0 && exists(to);
}

inline void removeEmptyDir(const std::string& rel) { rmdir(abs(rel).c_str()); }

inline void removeTree(const std::string& rel) {
    if (!safeRel(rel)) return;
    if (isFile(rel)) { removeFile(rel); return; }
    if (!isDir(rel)) return;
    for (const auto& e : list(rel, 100000)) {
        std::string c = rel + "/" + e.name;
        if (e.dir) removeTree(c); else removeFile(c);
    }
    removeEmptyDir(rel);
}

inline bool fileContains(const std::string& rel, const char* needle, size_t cap = 64 * 1024) {
    std::string t;
    if (!readText(rel, t, cap)) return false;
    return t.find(needle) != std::string::npos;
}

} // namespace sdio
