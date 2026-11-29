#requires -Version 7
# Run ONCE. Creates the update-signing key pair (ECDSA P-256).
#  - PRIVATE key  -> GitHub secret  UPDATE_SIGNING_KEY   (never commit it, never share it)
#  - PUBLIC  key  -> paste into launcher\config.hpp as kPublicKeyXYHex, then rebuild the launcher
$ec  = [Security.Cryptography.ECDsa]::Create([Security.Cryptography.ECCurve]::CreateFromFriendlyName("nistP256"))
$priv = [Convert]::ToBase64String($ec.ExportPkcs8PrivateKey())
$q = $ec.ExportParameters($false).Q
$hex = (($q.X + $q.Y) | ForEach-Object { $_.ToString("x2") }) -join ""
Write-Host "`n=== PRIVATE KEY (GitHub secret UPDATE_SIGNING_KEY) ===" -ForegroundColor Yellow
Write-Host $priv
Write-Host "`n=== PUBLIC KEY (launcher\config.hpp -> kPublicKeyXYHex) ===" -ForegroundColor Green
Write-Host $hex
