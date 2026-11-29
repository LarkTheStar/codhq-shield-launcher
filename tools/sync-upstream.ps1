# Merges NotNierPea/shield-launcher (the canonical upstream) into this fork on a sync branch, then
# builds Release x64 and runs the launcher's smoke test. The sync-upstream workflow runs exactly this
# file; running it by hand does the same thing.
#
# The page (source/launcher/ui/index.html, style.css, app.js) is ours, so a conflict there keeps our
# side. Anything else that conflicts stops the sync: a native change from upstream has to be looked
# at, not swallowed, and the branch is abandoned so nothing half-merged is left behind.
[CmdletBinding()]
param(
    [string]$UpstreamRemote = 'upstream',
    [string]$UpstreamUrl = 'https://github.com/NotNierPea/shield-launcher.git',
    [string]$UpstreamRef = 'upstream/main',
    [string]$Branch = '',
    [string[]]$KeepOurs = @(
        'source/launcher/ui/index.html',
        'source/launcher/ui/style.css',
        'source/launcher/ui/app.js',
        # the same three files as upstream names them, in case a future base moves them
        'ui/index.html',
        'ui/style.css',
        'ui/app.js'
    ),
    [switch]$NoBuild,
    [switch]$NoSmoke,
    [string]$CommitName = 'CodHQ sync',
    [string]$CommitEmail = 'sync@codhq.invalid'
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

function Invoke-Git {
    param([string[]]$GitArgs)
    & git @GitArgs
    if ($LASTEXITCODE -ne 0) { throw "git $($GitArgs -join ' ') failed with exit code $LASTEXITCODE." }
}

function Set-StepOutput {
    param([string]$Name, [string]$Value)
    if ($env:GITHUB_OUTPUT) { Add-Content -LiteralPath $env:GITHUB_OUTPUT -Value "$Name=$Value" }
}

Push-Location $repoRoot
try {
    $null = & git rev-parse --show-toplevel
    if ($LASTEXITCODE -ne 0) { throw "$repoRoot is not a git checkout." }

    $remotes = @(& git remote)
    if ($remotes -notcontains $UpstreamRemote) {
        Write-Host "Adding the upstream remote ($UpstreamUrl)"
        Invoke-Git @('remote', 'add', $UpstreamRemote, $UpstreamUrl)
    }

    Write-Host "Fetching $UpstreamRef"
    Invoke-Git @('fetch', $UpstreamRemote, '--tags', '--prune')

    $behind = [int](& git rev-list --count "HEAD..$UpstreamRef")
    Set-StepOutput -Name 'behind' -Value $behind
    if ($behind -eq 0) {
        Write-Host 'Already on upstream/main: nothing to sync.'
        Set-StepOutput -Name 'branch' -Value ''
        return
    }
    Write-Host "Upstream has $behind commit(s) this fork does not have."

    $startBranch = (& git rev-parse --abbrev-ref HEAD).Trim()
    if (-not $Branch) { $Branch = 'sync/upstream-' + (Get-Date -Format 'yyyyMMdd') }
    # a leftover branch from an abandoned run is ours to replace; the workflow starts from a clean checkout
    $existing = @(& git branch --list $Branch)
    if ($existing.Count -gt 0) { Invoke-Git @('branch', '-D', $Branch) }
    Invoke-Git @('switch', '-c', $Branch)

    Write-Host "Merging $UpstreamRef into $Branch"
    & git -c "user.name=$CommitName" -c "user.email=$CommitEmail" merge --no-ff --no-edit $UpstreamRef
    $merged = ($LASTEXITCODE -eq 0)
    $pagePaths = @($KeepOurs | Where-Object { Test-Path -LiteralPath (Join-Path $repoRoot $_) })
    $blocked = @()
    if (-not $merged) {
        $conflicted = @(& git diff --name-only --diff-filter=U)
        foreach ($path in $conflicted) {
            if (-not $path) { continue }
            if ($pagePaths -contains $path) {
                Write-Host "Keeping this fork's $path"
                & git checkout --ours -- $path
                if ($LASTEXITCODE -ne 0) { throw "Could not keep our $path." }
                & git add -- $path
                if ($LASTEXITCODE -ne 0) { throw "Could not stage $path." }
            } else {
                $blocked += $path
            }
        }

        if ($blocked.Count -gt 0) {
            & git merge --abort
            if ($startBranch -and $startBranch -ne 'HEAD') { Invoke-Git @('switch', $startBranch) }
            Invoke-Git @('branch', '-D', $Branch)
            throw ("Upstream changed files this fork also changed: {0}. Merge them by hand -- only the page (index.html, style.css, app.js) keeps ours automatically." -f ($blocked -join ', '))
        }
    }

    # An upstream edit to the page can merge cleanly and still be wrong for this fork, so ours is put
    # back whether or not git reported a conflict.
    $restored = @()
    foreach ($path in $pagePaths) {
        $pageDiff = @(& git diff --name-only HEAD^1 -- $path)
        if ($pageDiff.Count -eq 0) { continue }
        Write-Host "Keeping this fork's $path (upstream changed it)"
        & git checkout HEAD^1 -- $path
        if ($LASTEXITCODE -ne 0) { throw "Could not restore our $path." }
        & git add -- $path
        if ($LASTEXITCODE -ne 0) { throw "Could not stage $path." }
        $restored += $path
    }

    $mergeHead = @(& git rev-parse -q --verify MERGE_HEAD 2>$null)
    $mergePending = ($LASTEXITCODE -eq 0 -and $mergeHead.Count -gt 0)
    if ($mergePending) {
        & git -c "user.name=$CommitName" -c "user.email=$CommitEmail" commit --no-edit
        if ($LASTEXITCODE -ne 0) { throw "Could not commit the merge (exit code $LASTEXITCODE)." }
        $merged = $true
    } elseif ($restored.Count -gt 0) {
        & git -c "user.name=$CommitName" -c "user.email=$CommitEmail" commit --amend --no-edit
        if ($LASTEXITCODE -ne 0) { throw "Could not amend the merge commit (exit code $LASTEXITCODE)." }
    }

    if (-not $merged) { throw 'The merge did not produce a commit.' }

    # Verified against the branch's own tip, which the merge (or its amend) left as the first parent.
    foreach ($path in $pagePaths) {
        $pageDiff = @(& git diff --name-only HEAD^1 -- $path)
        if ($pageDiff.Count -gt 0) { throw "The page was not kept: $path differs from this fork's copy after the merge." }
    }
    if ($pagePaths.Count -gt 0) { Write-Host "The page is still this fork's ($($pagePaths -join ', '))." }

    Set-StepOutput -Name 'branch' -Value $Branch

    if (-not $NoBuild) {
        Write-Host 'Building Release x64'
        & (Join-Path $PSScriptRoot 'build-launcher.ps1') -Configuration Release -Platform x64
        if ($LASTEXITCODE -ne 0) { throw "The build failed with exit code $LASTEXITCODE." }
    }

    if (-not $NoSmoke) {
        Write-Host 'Running the launcher smoke test'
        & (Join-Path $PSScriptRoot 'smoke-launcher.ps1')
        if ($LASTEXITCODE -ne 0) { throw "The smoke test failed with exit code $LASTEXITCODE." }
    }

    Write-Host "Sync branch $Branch is merged, built and smoke tested."
} finally {
    Pop-Location
}
