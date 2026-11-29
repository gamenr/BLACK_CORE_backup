// Pure update logic (no Windows APIs) so it can be unit-tested anywhere.
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include "../src/json.hpp"

namespace lc {
using bc::Json;

struct Manifest {
    std::string version, date, notes, name, sha256;
    unsigned long long size = 0;
};

// "1.2.3" -> {1,2,3}. Only digits and dots, 1..4 parts, each part <= 9 digits. Anything else is rejected.
inline bool ParseVersion(const std::string& s, std::vector<unsigned>& out) {
    out.clear(); if (s.empty() || s.size() > 32) return false;
    unsigned cur = 0; int digits = 0;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == '.') {
            if (digits == 0) return false;
            out.push_back(cur); cur = 0; digits = 0;
            if (out.size() > 4) return false;
        } else if (s[i] >= '0' && s[i] <= '9') {
            if (++digits > 9) return false;
            cur = cur * 10 + static_cast<unsigned>(s[i] - '0');
        } else return false;
    }
    return !out.empty();
}
// -1 a<b, 0 equal, 1 a>b, 2 invalid input
inline int CompareVersions(const std::string& a, const std::string& b) {
    std::vector<unsigned> x, y; if (!ParseVersion(a, x) || !ParseVersion(b, y)) return 2;
    const size_t n = x.size() > y.size() ? x.size() : y.size();
    for (size_t i = 0; i < n; ++i) { unsigned p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0; if (p != q) return p < q ? -1 : 1; }
    return 0;
}
inline bool IsHexN(const std::string& s, size_t n) {
    if (s.size() != n) return false;
    for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    return true;
}
inline std::string Lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32); return s; }
// Release asset names come from the signed manifest, but are still treated as untrusted when building a URL / file path.
inline bool ValidPayloadName(const std::string& n) {
    if (n.size() < 5 || n.size() > 80 || n.compare(n.size() - 4, 4, ".zip") != 0) return false;
    for (char c : n) if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')) return false;
    return n.find("..") == std::string::npos;
}
// Validate a manifest that has ALREADY passed signature verification.
inline bool ValidateManifest(const Json& j, unsigned long long maxPayload, Manifest& m, std::string& err) {
    if (!j.isObject()) { err = "manifest_not_object"; return false; }
    if (j.getNumber("schema") != 1) { err = "manifest_schema"; return false; }
    if (j.getString("app") != "BLACK_CORE") { err = "manifest_app"; return false; }
    if (j.getString("channel") != "stable") { err = "manifest_channel"; return false; }
    m.version = j.getString("version"); std::vector<unsigned> v;
    if (!ParseVersion(m.version, v)) { err = "manifest_version"; return false; }
    const Json* p = j.find("payload"); if (!p || !p->isObject()) { err = "manifest_payload"; return false; }
    m.name = p->getString("name"); m.sha256 = Lower(p->getString("sha256")); const double sz = p->getNumber("size");
    if (!ValidPayloadName(m.name)) { err = "manifest_name"; return false; }
    if (!IsHexN(m.sha256, 64)) { err = "manifest_sha256"; return false; }
    if (!(sz > 0) || sz > static_cast<double>(maxPayload)) { err = "manifest_size"; return false; }
    m.size = static_cast<unsigned long long>(sz);
    m.date = j.getString("date"); m.notes = j.getString("notes");
    if (m.date.size() > 32) m.date.resize(32);
    if (m.notes.size() > 2000) m.notes.resize(2000);
    return true;
}
} // namespace lc
