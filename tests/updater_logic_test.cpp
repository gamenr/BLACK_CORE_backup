#include "../launcher/logic.hpp"
#include <cassert>
#include <iostream>
using namespace lc;
int main() {
    assert(CompareVersions("0.3.0", "0.3.1") == -1);
    assert(CompareVersions("0.10.0", "0.9.9") == 1);
    assert(CompareVersions("1.0", "1.0.0") == 0);
    assert(CompareVersions("1.0.0", "1.0.0.1") == -1);
    const char* badv[] = {"", "v1.0", "1..2", "1.2.", ".1", "1.2.3.4.5", "1.-2", "1.2 ", "1234567890.1", "1.0-beta"};
    for (auto b : badv) { std::vector<unsigned> t; assert(!ParseVersion(b, t)); assert(CompareVersions(b, "1.0.0") == 2); }
    assert(ValidPayloadName("BLACK_CORE_core_0.3.1.zip"));
    const char* badn[] = {"", "a.exe", "../x.zip", "a/b.zip", "a\\b.zip", "a b.zip", "x..zip", ".zip"};
    for (auto b : badn) assert(!ValidPayloadName(b));
    const std::string h(64, 'A');
    auto mk = [&](const std::string& extra, const std::string& sha, double size, const std::string& name, const std::string& ver) {
        return std::string("{\"schema\":1,\"app\":\"BLACK_CORE\",\"channel\":\"stable\",\"version\":\"") + ver + "\",\"date\":\"2026-12-01\",\"notes\":\"n\"" + extra +
               ",\"payload\":{\"name\":\"" + name + "\",\"size\":" + std::to_string(static_cast<long long>(size)) + ",\"sha256\":\"" + sha + "\"}}"; };
    Manifest m; std::string err; Json j;
    assert(Json::parse(mk("", h, 1000, "p.zip", "0.3.1"), j)); assert(ValidateManifest(j, 1u << 20, m, err)); assert(m.sha256 == std::string(64, 'a') && m.size == 1000);
    assert(Json::parse(mk("", "xyz", 1000, "p.zip", "0.3.1"), j)); assert(!ValidateManifest(j, 1u << 20, m, err) && err == "manifest_sha256");
    assert(Json::parse(mk("", h, 0, "p.zip", "0.3.1"), j)); assert(!ValidateManifest(j, 1u << 20, m, err) && err == "manifest_size");
    assert(Json::parse(mk("", h, 5e9, "p.zip", "0.3.1"), j)); assert(!ValidateManifest(j, 1u << 20, m, err) && err == "manifest_size");
    assert(Json::parse(mk("", h, 10, "../p.zip", "0.3.1"), j)); assert(!ValidateManifest(j, 1u << 20, m, err) && err == "manifest_name");
    assert(Json::parse(mk("", h, 10, "p.zip", "x"), j)); assert(!ValidateManifest(j, 1u << 20, m, err) && err == "manifest_version");
    assert(Json::parse("{\"schema\":2}", j)); assert(!ValidateManifest(j, 1u << 20, m, err) && err == "manifest_schema");
    std::cout << "updater logic tests OK\n"; return 0;
}
