# Builds the launcher the way this fork releases it: project files from the bundled premake, then
# Release|x64 through the MSBuild that ships with Visual Studio. Used locally and by the sync
# workflow, so the build the workflow runs is the build a maintainer runs.
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')][string]$Configuration = 'Release',
    [string]$Platform = 'x64',
    [switch]$NoGenerate,
    # empty: chosen from the installed MSVC (VS 2026's v145 tools → vs2026, otherwise vs2022)
    [string]$PremakeAction = ''
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

function Get-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $found = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' 2>$null
        $first = @($found | Where-Object { $_ } | Select-Object -First 1)
        if ($first.Count -gt 0 -and (Test-Path -LiteralPath $first[0])) { return $first[0] }
    }
    foreach ($candidate in @(
            (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe'),
            (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe'),
            (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'),
            (Join-Path $env:ProgramFiles 'Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'))) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    $onPath = @(Get-Command msbuild.exe -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($onPath.Count -gt 0) { return $onPath[0].Source }
    throw 'MSBuild was not found. Install Visual Studio (Desktop C++ workload) or the Build Tools.'
}

# The premake action has to match the toolset the installed compiler provides: vs2026 writes v145
# projects, which only a VS 2026 install can build.
function Get-PremakeAction {
    param([string]$MSBuildPath)
    $bin = Split-Path $MSBuildPath -Parent                    # ...\MSBuild\Current\Bin
    $current = Split-Path $bin -Parent                        # ...\MSBuild\Current
    $msbuildDir = Split-Path $current -Parent                 # ...\MSBuild
    $vsRoot = Split-Path $msbuildDir -Parent                  # ...\BuildTools or ...\Community
    $tools = Join-Path $vsRoot 'VC/Tools/MSVC'
    if (Test-Path -LiteralPath $tools) {
        $newest = @(Get-ChildItem -LiteralPath $tools -Directory | Sort-Object Name -Descending | Select-Object -First 1)
        if ($newest.Count -gt 0) {
            $parts = $newest[0].Name.Split('.')
            if ($parts.Count -ge 2 -and [int]$parts[1] -ge 50) { return 'vs2026' }
        }
    }
    return 'vs2022'
}

Push-Location $repoRoot
try {
    $msbuild = Get-MSBuild
    if (-not $PremakeAction) { $PremakeAction = Get-PremakeAction -MSBuildPath $msbuild }

    if (-not $NoGenerate) {
        $premake = Join-Path $repoRoot 'tools/premake5.exe'
        if (-not (Test-Path -LiteralPath $premake)) { throw "premake5.exe is missing at $premake." }
        Write-Host "Generating project files (premake $PremakeAction)"
        & $premake $PremakeAction
        if ($LASTEXITCODE -ne 0) { throw "premake $PremakeAction failed with exit code $LASTEXITCODE." }
    }

    # vs2026 writes both files; older MSBuild only reads the .sln, newer only the .slnx
    $buildDir = Join-Path $repoRoot 'build'
    $solutions = @(Get-ChildItem -LiteralPath $buildDir -Filter 'Shield_launcher.sln*' -File -ErrorAction SilentlyContinue)
    if ($solutions.Count -eq 0) { throw "premake produced no solution in $buildDir." }
    $solution = @($solutions | Where-Object { $_.Extension -eq '.sln' } | Select-Object -First 1)
    if ($solution.Count -eq 0) { $solution = @($solutions | Select-Object -First 1) }

    Write-Host "MSBuild: $msbuild"
    Write-Host "Solution: $($solution[0].FullName)"

    Write-Host 'Restoring NuGet packages'
    & $msbuild $solution[0].FullName /t:restore /p:RestorePackagesConfig=true /v:minimal
    if ($LASTEXITCODE -ne 0) { throw "NuGet restore failed with exit code $LASTEXITCODE." }

    Write-Host "Building $Configuration|$Platform"
    & $msbuild $solution[0].FullName /m /v:minimal "/p:Configuration=$Configuration" "/p:Platform=$Platform"
    if ($LASTEXITCODE -ne 0) { throw "The $Configuration|$Platform build failed with exit code $LASTEXITCODE." }

    $exe = Join-Path $repoRoot "build/bin/$Platform/$Configuration/Shield_Launcher.exe"
    if (-not (Test-Path -LiteralPath $exe)) { throw "The build reported success but $exe is not there." }
    $shortcut = Join-Path $repoRoot "build/bin/$Platform/$Configuration/Launch Project BO4.exe"
    if (-not (Test-Path -LiteralPath $shortcut)) { throw "The build left no shortcut exe at $shortcut." }

    Write-Host "Built: $exe"
    Write-Host "Built: $shortcut"
} finally {
    Pop-Location
}
