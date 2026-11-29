# The launcher's smoke test: runs the built exe and checks what a player gets -- the product name
# in the exe's version resource and the tagged CodHQ version it prints for the setup utility.
[CmdletBinding()]
param(
    [string]$ExePath = '',
    [string]$ExpectedProduct = 'CodHQ Shield Launcher',
    [string]$ExpectedVersion = '',
    [int]$TimeoutSeconds = 60
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (-not $ExePath) { $ExePath = Join-Path $repoRoot 'build/bin/x64/Release/Shield_Launcher.exe' }
if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) { throw "There is no launcher to test at $ExePath. Build it first." }

if (-not $ExpectedVersion) {
    $header = Get-Content -LiteralPath (Join-Path $repoRoot 'source/launcher/version.hpp') -Raw
    if ($header -notmatch 'CODHQ_VERSION\s+"([^"]+)"') { throw 'source/launcher/version.hpp has no CODHQ_VERSION.' }
    $ExpectedVersion = $Matches[1]
}
if ($ExpectedVersion -notmatch '^\d+\.\d+\.\d+-codhq\.\d+$') {
    throw "CODHQ_VERSION '$ExpectedVersion' is not a v<upstream>-codhq.<n> version."
}

$info = (Get-Item -LiteralPath $ExePath).VersionInfo
$product = [string]$info.ProductName
$fileVersion = [string]$info.FileVersion

# Started through .NET so both the output and the exit code are reliable for a GUI-subsystem exe.
$startInfo = [System.Diagnostics.ProcessStartInfo]::new($ExePath, '--version')
$startInfo.RedirectStandardOutput = $true
$startInfo.RedirectStandardError = $true
$startInfo.UseShellExecute = $false
$startInfo.CreateNoWindow = $true
$process = [System.Diagnostics.Process]::Start($startInfo)
$readOutput = $process.StandardOutput.ReadToEndAsync()
if (-not $process.WaitForExit($TimeoutSeconds * 1000)) {
    try { $process.Kill() } catch { Write-Verbose 'The launcher had already exited.' }
    throw "--version did not answer within $TimeoutSeconds seconds."
}
$exitCode = $process.ExitCode
$line = [string](@($readOutput.Result -split "`r?`n") | Select-Object -First 1)

Write-Host "exe:      $ExePath"
Write-Host "product:  $product"
Write-Host "file:     $fileVersion"
Write-Host "version:  $line"

if ($exitCode -ne 0) { throw "--version exited with code $exitCode." }
if ($product -ne $ExpectedProduct) { throw "The exe's product name is '$product', not '$ExpectedProduct'." }

$expectedLine = "codhq v$ExpectedVersion"
if ($line.Trim() -ne $expectedLine) { throw "--version printed '$($line.Trim())' instead of '$expectedLine'." }

# The Release build copies the exes into the tracked release tree, and this fork ships that tree, so
# the committed copies have to be the bytes that were just built (a stale one fails the test).
$copies = @(
    'project-bo4/Latest-Release-Files/project-bo4/launcher/Shield_Launcher.exe',
    'project-bo4/Latest-Release-Files/Launch Project BO4.exe'
)
foreach ($relative in $copies) {
    $tracked = Join-Path $repoRoot $relative
    if (-not (Test-Path -LiteralPath $tracked)) { Write-Host "not in the tree, skipped: $relative"; continue }
    $fresh = Join-Path $repoRoot (Join-Path 'build/bin/x64/Release' (Split-Path $relative -Leaf))
    if (-not (Test-Path -LiteralPath $fresh)) { throw "No build output to compare with $relative." }
    $builtHash = (Get-FileHash -LiteralPath $fresh -Algorithm SHA256).Hash
    $copyHash = (Get-FileHash -LiteralPath $tracked -Algorithm SHA256).Hash
    if ($builtHash -ne $copyHash) { throw "$relative is not the binary just built (stale tracked copy). Build it and commit the copy." }
    Write-Host "release copy matches the build: $relative"
}

Write-Host "Smoke test passed: '$product' reports '$expectedLine'."
