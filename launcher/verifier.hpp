#pragma once
#include <string>
namespace lc {
bool Sha256Bytes(const std::string& data, std::string& hexOut);
bool Sha256File(const std::wstring& path, std::string& hexOut);          // lowercase hex
bool SignatureKeyConfigured();                                           // false while the key in config.hpp is all zeros
// ECDSA P-256 / SHA-256, signature is the raw 64-byte r||s (IEEE P1363) produced by tools/sign-manifest.ps1.
bool VerifySignature(const std::string& message, const std::string& sig64, const char* pubXYHex);
bool VerifyManifestSignature(const std::string& manifestBytes, const std::string& sig64);
} // namespace lc
