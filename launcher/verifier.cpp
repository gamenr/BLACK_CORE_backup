#include "verifier.hpp"
#include "config.hpp"
#include "logic.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <fstream>
#include <vector>

#ifndef BCRYPT_SUCCESS
#define BCRYPT_SUCCESS(s) (((NTSTATUS)(s)) >= 0)
#endif

namespace lc {
namespace {
class Sha256 {
public:
    Sha256() {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) return;
        DWORD objLen = 0, got = 0;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg_, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen), sizeof objLen, &got, 0))) return;
        obj_.resize(objLen);
        ok_ = BCRYPT_SUCCESS(BCryptCreateHash(alg_, &h_, obj_.data(), objLen, nullptr, 0, 0));
    }
    ~Sha256() { if (h_) BCryptDestroyHash(h_); if (alg_) BCryptCloseAlgorithmProvider(alg_, 0); }
    Sha256(const Sha256&) = delete; Sha256& operator=(const Sha256&) = delete;
    bool Update(const void* p, size_t n) { return ok_ && BCRYPT_SUCCESS(BCryptHashData(h_, static_cast<PUCHAR>(const_cast<void*>(p)), static_cast<ULONG>(n), 0)); }
    bool Finish(unsigned char out[32]) { return ok_ && BCRYPT_SUCCESS(BCryptFinishHash(h_, out, 32, 0)); }
private:
    BCRYPT_ALG_HANDLE alg_ = nullptr; BCRYPT_HASH_HANDLE h_ = nullptr; std::vector<UCHAR> obj_; bool ok_ = false;
};
std::string ToHex(const unsigned char* d, size_t n) {
    static const char* k = "0123456789abcdef"; std::string s; s.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) { s.push_back(k[d[i] >> 4]); s.push_back(k[d[i] & 15]); }
    return s;
}
bool FromHex(const std::string& s, std::vector<unsigned char>& out) {
    if (s.size() % 2 || !IsHexN(s, s.size())) return false;
    out.clear();
    for (size_t i = 0; i < s.size(); i += 2) out.push_back(static_cast<unsigned char>(std::stoi(s.substr(i, 2), nullptr, 16)));
    return true;
}
} // namespace

bool Sha256Bytes(const std::string& data, std::string& hexOut) {
    Sha256 h; unsigned char d[32];
    if (!h.Update(data.data(), data.size()) || !h.Finish(d)) return false;
    hexOut = ToHex(d, 32); return true;
}
bool Sha256File(const std::wstring& path, std::string& hexOut) {
    std::ifstream f(path.c_str(), std::ios::binary); if (!f) return false;
    Sha256 h; std::vector<char> buf(1 << 20);
    while (f) { f.read(buf.data(), static_cast<std::streamsize>(buf.size())); const auto n = f.gcount(); if (n > 0 && !h.Update(buf.data(), static_cast<size_t>(n))) return false; }
    if (!f.eof()) return false;
    unsigned char d[32]; if (!h.Finish(d)) return false;
    hexOut = ToHex(d, 32); return true;
}
bool SignatureKeyConfigured() {
    std::vector<unsigned char> k; if (!FromHex(kPublicKeyXYHex, k) || k.size() != 64) return false;
    for (unsigned char b : k) if (b) return true;
    return false;
}
bool VerifySignature(const std::string& message, const std::string& sig, const char* pubXYHex) {
    std::vector<unsigned char> xy; if (!FromHex(pubXYHex, xy) || xy.size() != 64 || sig.size() != 64) return false;
    bool any = false; for (unsigned char b : xy) any = any || b != 0; if (!any) return false;
    Sha256 h; unsigned char digest[32];
    if (!h.Update(message.data(), message.size()) || !h.Finish(digest)) return false;

    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_KEY_HANDLE key = nullptr; bool ok = false;
    if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0))) {
        std::vector<UCHAR> blob(sizeof(BCRYPT_ECCKEY_BLOB) + 64);
        auto* hdr = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob.data());
        hdr->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC; hdr->cbKey = 32;
        memcpy(blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), xy.data(), 64);
        if (BCRYPT_SUCCESS(BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, blob.data(), static_cast<ULONG>(blob.size()), 0))) {
            ok = BCRYPT_SUCCESS(BCryptVerifySignature(key, nullptr, digest, 32, reinterpret_cast<PUCHAR>(const_cast<char*>(sig.data())), 64, 0));
        }
    }
    if (key) BCryptDestroyKey(key);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
bool VerifyManifestSignature(const std::string& manifest, const std::string& sig) { return VerifySignature(manifest, sig, kPublicKeyXYHex); }
} // namespace lc
