#requires -Version 7
# Signs dist\update-manifest.json -> dist\update-manifest.sig (raw 64-byte r||s, ECDSA P-256 / SHA-256).
# The key is read from -KeyBase64 or the UPDATE_SIGNING_KEY environment variable (a GitHub secret in CI).
param([string]$Manifest = "dist\update-manifest.json", [string]$KeyBase64 = $env:UPDATE_SIGNING_KEY)
$ErrorActionPreference = "Stop"
if (-not $KeyBase64) { throw "No signing key. Set UPDATE_SIGNING_KEY or pass -KeyBase64." }
$bytes = [IO.File]::ReadAllBytes((Resolve-Path $Manifest))
$ec = [Security.Cryptography.ECDsa]::Create()
$read = 0; $ec.ImportPkcs8PrivateKey([Convert]::FromBase64String($KeyBase64), [ref]$read)
$sig = $ec.SignData($bytes, [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.DSASignatureFormat]::IeeeP1363FixedFieldConcatenation)
if ($sig.Length -ne 64) { throw "Unexpected signature length $($sig.Length)" }
$out = [IO.Path]::ChangeExtension((Resolve-Path $Manifest).Path, ".sig")
[IO.File]::WriteAllBytes($out, $sig)
Write-Host "Signed: $out"
