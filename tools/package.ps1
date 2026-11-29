# Builds the update payload + manifest from build\Release.   Usage:  pwsh tools\package.ps1 [-Notes "what changed"]
# Output (dist\):  BLACK_CORE_core_<ver>.zip   update-manifest.json   (sign the manifest with tools\sign-manifest.ps1)
param([string]$Notes = "")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$ver  = (Get-Content (Join-Path $root "VERSION") -Raw).Trim()
$rel  = Join-Path $root "build\Release"
$dist = Join-Path $root "dist"
$stage = Join-Path $dist "core-stage"
foreach ($f in "BLACK_CORE.exe","version.txt","web\index.html") { if (-not (Test-Path (Join-Path $rel $f))) { throw "Missing $f in $rel. Run build.ps1 first." } }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $stage | Out-Null
Copy-Item (Join-Path $rel "BLACK_CORE.exe") $stage
Copy-Item (Join-Path $rel "version.txt") $stage
Copy-Item (Join-Path $rel "web") (Join-Path $stage "web") -Recurse

$name = "BLACK_CORE_core_$ver.zip"
$zip  = Join-Path $dist $name
& tar.exe -a -c -f $zip -C $stage .          # bsdtar writes a standards-conforming zip (forward slashes)
if ($LASTEXITCODE -ne 0) { throw "tar failed" }
Remove-Item $stage -Recurse -Force

$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
$manifest = [ordered]@{
  schema = 1; app = "BLACK_CORE"; channel = "stable"; version = $ver
  date = (Get-Date -Format "yyyy-MM-dd"); notes = $Notes
  payload = [ordered]@{ name = $name; size = (Get-Item $zip).Length; sha256 = $hash }
}
$json = $manifest | ConvertTo-Json -Depth 5
[IO.File]::WriteAllText((Join-Path $dist "update-manifest.json"), $json, (New-Object Text.UTF8Encoding $false))
Write-Host "Payload : $zip"; Write-Host "SHA-256 : $hash"; Write-Host "Manifest: dist\update-manifest.json"
