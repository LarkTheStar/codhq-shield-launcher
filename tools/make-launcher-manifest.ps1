[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Tag,
    [Parameter(Mandatory)][string]$Repository,
    [string]$ExePath = 'build/bin/x64/Release/Shield_Launcher.exe',
    [string]$OutputPath = 'launcher-manifest.json',
    [string]$Minimum = ''
)

# Writes the document install.ps1 updates the launcher from: the version the exe reports, where to
# download it, its SHA-256, and the oldest build the setup utility accepts. The release workflow
# calls this with the pushed tag, so the tag's version and version.hpp cannot drift apart unnoticed.
$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$header = Get-Content -LiteralPath (Join-Path $repoRoot 'source/launcher/version.hpp') -Raw
if ($header -notmatch 'CODHQ_VERSION\s+"([^"]+)"') { throw 'source/launcher/version.hpp has no CODHQ_VERSION.' }
$version = $Matches[1]
if ($version -notmatch '^[0-9]+(\.[0-9]+)*-codhq\.[0-9]+$') { throw "CODHQ_VERSION $version is not an upstream version with a -codhq.<n> suffix." }
if ($Tag -ne "v$version") { throw "The tag $Tag does not match CODHQ_VERSION $version (expected v$version)." }
# the release workflow passes the repository variable in the environment, so it can be unset there
if (-not $Minimum) { $Minimum = $env:CODHQ_LAUNCHER_MINIMUM }
if (-not $Minimum) { $Minimum = '1.1.4' }
if ($Minimum -notmatch '^[0-9]+(\.[0-9]+)*$') { throw "The minimum version $Minimum is not a version number." }

$exe = if ([IO.Path]::IsPathRooted($ExePath)) { $ExePath } else { Join-Path $repoRoot $ExePath }
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "The launcher build was not found at $exe. Build Release x64 first." }
$sha256 = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()

$manifest = [ordered]@{
    version = $version
    url     = "https://github.com/$Repository/releases/download/$Tag/Shield_Launcher.exe"
    sha256  = $sha256
    minimum = $Minimum
}

$out = if ([IO.Path]::IsPathRooted($OutputPath)) { $OutputPath } else { Join-Path $repoRoot $OutputPath }
$manifest | ConvertTo-Json | Set-Content -LiteralPath $out -Encoding ASCII
Write-Host "launcher-manifest.json: $version $sha256"
Write-Host "  written to $out"
