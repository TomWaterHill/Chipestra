# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Tom Water Hill
<#
.SYNOPSIS
    Chipestra Build gate (see README.md, "Building from source").

.DESCRIPTION
    Native (CMake build + native test executable) -> Managed (dotnet build) ->
    Tests (dotnet test) -> git status check, as one script. Each step runs as an
    independent command (the dotnet SDK cannot build the C++ project as part of
    the solution). The first failing step stops the script with a non-zero exit code.

.PARAMETER NativeTestShards
    Number of processes the native tests are split over (default 8; 1 runs them in one process). Every test runs
    in exactly one shard (CHIPESTRA_TEST_SHARD=<k>/<n>, see tests/test_support.h). The sum of the PASS counts of
    all shards is compared with src/Chipestra.Native/tests/expected_pass_count.txt when CHIPESTRA_ROM_ROOT and
    CHIPESTRA_REFERENCE_DIR are both set, so a test that was dropped, doubled or skipped fails the step.

.PARAMETER Longrun
    Also build and run chipestra_stress_longrun.exe (handle/thread leak check over
    repeated LoadGame/Play/SelectTrack/Stop cycles, plus sustained real WASAPI
    playback watching QueueOverflowCount). Off by default because it takes 30-60
    minutes; for longer runs raise -LongrunSustainSeconds or start the exe directly.
    Needs the optional stress-tool sources; skipped when they are absent.

.EXAMPLE
    pwsh tools/verify.ps1

.EXAMPLE
    pwsh tools/verify.ps1 -Longrun
#>

param(
    [int]$NativeTestShards = 8,
    [switch]$Longrun,
    [int]$LongrunCycles = 150,
    [int]$LongrunSustainSeconds = 1800,
    [int]$LongrunSamplePeriodSeconds = 60
)

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
Set-Location $RepoRoot

$script:StepNumber = 0
$script:StepWatch = [System.Diagnostics.Stopwatch]::StartNew()
$script:StepTimes = New-Object System.Collections.Generic.List[string]
$script:TotalWatch = [System.Diagnostics.Stopwatch]::StartNew()

function Write-StepHeader {
    param([string]$Name)
    $script:StepNumber++
    $script:StepWatch.Restart()
    Write-Host ""
    Write-Host "==> [$script:StepNumber] $Name" -ForegroundColor Cyan
}

function Write-StepTimes {
    Write-Host ""
    Write-Host "Step times:" -ForegroundColor Yellow
    foreach ($line in $script:StepTimes) { Write-Host "  $line" }
    Write-Host ("  total {0:N1} s" -f $script:TotalWatch.Elapsed.TotalSeconds)
}

function Write-StepOk {
    param([string]$Name)
    $seconds = $script:StepWatch.Elapsed.TotalSeconds
    Write-Host ("OK  [{0}] {1} ({2:N1} s)" -f $script:StepNumber, $Name, $seconds) -ForegroundColor Green
    $script:StepTimes.Add(("{0,7:N1} s  [{1}] {2}" -f $seconds, $script:StepNumber, $Name))
}

function Write-StepFail {
    param([string]$Name, [string]$Detail)
    Write-Host ""
    Write-Host "FAIL [$script:StepNumber] $Name" -ForegroundColor Red
    if ($Detail) {
        Write-Host $Detail -ForegroundColor Red
    }
    Write-Host ""
    Write-Host "Build gate: FAIL (stopped at step $script:StepNumber - $Name)" -ForegroundColor Red
    $script:StepTimes.Add(("{0,7:N1} s  [{1}] {2} (FAILED)" -f $script:StepWatch.Elapsed.TotalSeconds, $script:StepNumber, $Name))
    Write-StepTimes
}

function Invoke-BuildGateStep {
    param(
        [string]$Name,
        [scriptblock]$ScriptBlock
    )
    Write-StepHeader -Name $Name
    $global:LASTEXITCODE = 0
    & $ScriptBlock
    if ($LASTEXITCODE -ne 0) {
        Write-StepFail -Name $Name -Detail "exit code: $LASTEXITCODE"
        exit $LASTEXITCODE
    }
    Write-StepOk -Name $Name
}

Write-Host "Chipestra Build gate" -ForegroundColor Yellow
Write-Host "Repo root: $RepoRoot"

# libsoxr via vcpkg manifest mode (src/Chipestra.Native/vcpkg.json):
# resolves a vcpkg toolchain file so CMake can find/build the soxr port.
# Prefers $env:VCPKG_ROOT (a standalone vcpkg checkout, the common convention)
# and falls back to the vcpkg instance bundled with Visual Studio (located via
# vswhere.exe - no separate vcpkg install is required on a fresh machine).
function Find-VcpkgToolchain {
    if ($env:VCPKG_ROOT -and (Test-Path "$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake")) {
        return "$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
    }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -property installationPath
        if ($vsPath) {
            $candidate = Join-Path $vsPath "VC\vcpkg\scripts\buildsystems\vcpkg.cmake"
            if (Test-Path $candidate) {
                return $candidate
            }
        }
    }
    return $null
}
$script:VcpkgToolchain = Find-VcpkgToolchain
if (-not $script:VcpkgToolchain) {
    Write-StepFail -Name "vcpkg toolchain detection" `
        -Detail "Could not find a vcpkg installation (checked `$env:VCPKG_ROOT and the Visual Studio-bundled copy via vswhere). libsoxr is a vcpkg manifest dependency - install vcpkg or set VCPKG_ROOT."
    exit 1
}
Write-Host "Using vcpkg toolchain: $script:VcpkgToolchain"

# 1. Native (Release, x64, C++20) - CMake owns this build, never dotnet build.
Invoke-BuildGateStep -Name "Native: cmake configure (x64)" -ScriptBlock {
    cmake -S src/Chipestra.Native -B build/native -A x64 "-DCMAKE_TOOLCHAIN_FILE=$script:VcpkgToolchain" -DVCPKG_TARGET_TRIPLET=x64-windows
}
Invoke-BuildGateStep -Name "Native: cmake build (Release)" -ScriptBlock {
    cmake --build build/native --config Release --parallel
}

# The native tests run as $NativeTestShards processes at the same time. Each test is assigned to exactly one
# shard (tests/test_support.h), so the PASS counts add up to the count of a single-process run.
function Invoke-NativeTestShards {
    param([int]$Shards)
    $exe = "$RepoRoot/build/native/Release/chipestra_native_tests.exe"
    $logDir = "$RepoRoot/build/native/test-logs"
    New-Item -ItemType Directory -Force -Path $logDir | Out-Null
    $procs = @()
    for ($k = 0; $k -lt $Shards; $k++) {
        $env:CHIPESTRA_TEST_SHARD = "$k/$Shards"
        $out = "$logDir/shard-$k-of-$Shards.log"
        $err = "$logDir/shard-$k-of-$Shards.err.log"
        $procs += Start-Process -FilePath $exe -NoNewWindow -PassThru -RedirectStandardOutput $out -RedirectStandardError $err
    }
    Remove-Item Env:\CHIPESTRA_TEST_SHARD -ErrorAction SilentlyContinue
    foreach ($p in $procs) { $null = $p.Handle }
    $peakBytes = 0L
    $minFreeKb = [int64]::MaxValue
    $tick = 0
    while (@($procs | Where-Object { -not $_.HasExited }).Count -gt 0) {
        $sum = 0L
        foreach ($p in $procs) {
            if (-not $p.HasExited) { $p.Refresh(); $sum += $p.WorkingSet64 }
        }
        if ($sum -gt $peakBytes) { $peakBytes = $sum }
        if (($tick % 4) -eq 0) {
            $free = [int64](Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory
            if ($free -lt $minFreeKb) { $minFreeKb = $free }
        }
        $tick++
        Start-Sleep -Milliseconds 500
    }
    $totalPass = 0
    $totalSkip = 0
    $problems = New-Object System.Collections.Generic.List[string]
    $seen = @{}
    for ($k = 0; $k -lt $Shards; $k++) {
        $out = "$logDir/shard-$k-of-$Shards.log"
        $text = if (Test-Path $out) { Get-Content -LiteralPath $out -Raw -Encoding UTF8 } else { '' }
        $current = '(before the first test)'
        foreach ($line in ($text -split "`n")) {
            $line = $line.TrimEnd("`r")
            if ($line -match '^== TEST (\S+)') {
                $current = $Matches[1]
                if ($seen.ContainsKey($current)) { $problems.Add("test $current ran in shard $($seen[$current]) and shard $k") }
                $seen[$current] = $k
            } elseif ($line -match '^\s+FAIL:') {
                $problems.Add("shard ${k}: $current  $($line.Trim())")
            } elseif ($line -match '^\s+SKIP:') {
                $totalSkip++
            }
        }
        if ($text -match 'SUMMARY: pass=(\d+) fail=(\d+)') {
            $totalPass += [int]$Matches[1]
        } else {
            $last = ($text -split "`n" | Where-Object { $_ -match '^== TEST' } | Select-Object -Last 1)
            $problems.Add("shard ${k}: no SUMMARY line (the process stopped inside: $last); see $out and the .err.log next to it")
        }
        if ($procs[$k].ExitCode -ne 0) {
            $problems.Add("shard ${k}: exit code $($procs[$k].ExitCode); log $out")
        }
    }
    Write-Host ("  {0} shards, {1} tests, PASS {2}, SKIP {3}; peak working set of the shards {4:N0} MB, lowest free memory {5:N0} MB; logs in build/native/test-logs" -f $Shards, $seen.Count, $totalPass, $totalSkip, ($peakBytes / 1MB), ($minFreeKb / 1024))
    $realRoms = ($env:CHIPESTRA_ROM_ROOT -and $env:CHIPESTRA_REFERENCE_DIR)
    $expectedFile = "$RepoRoot/src/Chipestra.Native/tests/expected_pass_count.txt"
    if ($realRoms) {
        $expected = [int](Get-Content -LiteralPath $expectedFile -Raw).Trim()
        if ($totalPass -ne $expected) {
            $problems.Add("the PASS count is $totalPass but $expected is expected (src/Chipestra.Native/tests/expected_pass_count.txt); a test is missing, ran twice or was skipped. If checks were added or removed on purpose, update that file.")
        }
        if ($totalSkip -gt 0) {
            $problems.Add("$totalSkip check(s) were SKIPPED although CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are set")
        }
    } else {
        Write-Host "  note: CHIPESTRA_ROM_ROOT and CHIPESTRA_REFERENCE_DIR are not both set, so the PASS count is not compared with expected_pass_count.txt and SKIPs are allowed." -ForegroundColor Yellow
    }
    if ($problems.Count -gt 0) {
        foreach ($m in $problems) { Write-Host "  $m" -ForegroundColor Red }
        $global:LASTEXITCODE = 1
    } else {
        $global:LASTEXITCODE = 0
    }
}
# Every test function must be registered with RUN_TEST in native_lifecycle_tests.cpp: a test that is declared in a
# tests/*_tests.h header (void Name();) or defined in native_lifecycle_tests.cpp (void Name() {) but not registered
# would never run, and the PASS count check could not see that (the count is only compared with a file). The check
# also fails when a test is registered twice. RunMegaDriveTests is the list of the Mega Drive tests, not a test.
function Test-NativeTestRegistration {
    $testsDir = "$RepoRoot/src/Chipestra.Native/tests"
    $declared = New-Object System.Collections.Generic.HashSet[string]
    foreach ($header in (Get-ChildItem -LiteralPath $testsDir -Filter '*_tests.h')) {
        $text = [System.IO.File]::ReadAllText($header.FullName)
        foreach ($m in [regex]::Matches($text, '(?m)^void\s+(\w+)\s*\(\s*\)\s*;')) { [void]$declared.Add($m.Groups[1].Value) }
    }
    $mainText = [System.IO.File]::ReadAllText("$testsDir/native_lifecycle_tests.cpp")
    foreach ($m in [regex]::Matches($mainText, '(?m)^void\s+(\w+)\s*\(\s*\)\s*\{')) {
        if ($m.Groups[1].Value -ne 'RunMegaDriveTests') { [void]$declared.Add($m.Groups[1].Value) }
    }
    $registered = @{}
    foreach ($m in [regex]::Matches($mainText, '(?m)^\s*RUN_TEST\((\w+)\);')) {
        $name = $m.Groups[1].Value
        if ($registered.ContainsKey($name)) { $registered[$name]++ } else { $registered[$name] = 1 }
    }
    $problems = New-Object System.Collections.Generic.List[string]
    foreach ($name in ($declared | Sort-Object)) {
        if (-not $registered.ContainsKey($name)) { $problems.Add("test function $name is not registered with RUN_TEST in native_lifecycle_tests.cpp (it would never run)") }
    }
    foreach ($name in ($registered.Keys | Sort-Object)) {
        if ($registered[$name] -gt 1) { $problems.Add("test function $name is registered $($registered[$name]) times with RUN_TEST") }
        if (-not $declared.Contains($name)) { $problems.Add("RUN_TEST($name): no test function of that name is declared in tests/*_tests.h or defined in native_lifecycle_tests.cpp") }
    }
    Write-Host ("  test registration: {0} test functions, {1} RUN_TEST registrations" -f $declared.Count, ($registered.Values | Measure-Object -Sum).Sum)
    if ($problems.Count -gt 0) {
        foreach ($m in $problems) { Write-Host "  $m" -ForegroundColor Red }
        return $false
    }
    return $true
}

# Output level fingerprint: one song per game definition rendered through the production path; the RMS and peak
# must stay within 0.1 dB of src/Chipestra.Native/tests/level_fingerprint.txt (python tools/level-fingerprint.py
# update rewrites it when a change of levels is meant). Skipped without ROMs, without the diagnostic tool sources,
# without python or numpy.
function Invoke-LevelFingerprint {
    $script = "$RepoRoot/tools/level-fingerprint.py"
    if (-not $env:CHIPESTRA_ROM_ROOT -or -not (Test-Path $script) -or -not (Test-Path "$RepoRoot/src/Chipestra.Native/tools/CMakeLists.txt") -or -not (Get-Command python -ErrorAction SilentlyContinue)) {
        Write-Host "  SKIP: level fingerprint (needs CHIPESTRA_ROM_ROOT, python and the diagnostic tool sources)" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    cmake --build build/native --config Release --target chipestra_diag_xml_tracks_wav --parallel
    if ($LASTEXITCODE -ne 0) { return }
    python $script check
}

# Level gains: the level_gain_db of every game and track definition must match
# src/Chipestra.Native/tests/level_gains.txt (python tools/level-gains.py update rewrites it when a change is meant).
# Needs python only; no ROMs.
function Invoke-LevelGains {
    $script = "$RepoRoot/tools/level-gains.py"
    if (-not (Test-Path $script) -or -not (Get-Command python -ErrorAction SilentlyContinue)) {
        Write-Host "  SKIP: level gains (needs tools/level-gains.py and python)" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    python $script check
}

Invoke-BuildGateStep -Name "Native: chipestra_native_tests.exe (lifecycle/determinism, $NativeTestShards parallel shards)" -ScriptBlock {
    if (-not (Test-NativeTestRegistration)) {
        $global:LASTEXITCODE = 1
        return
    }
    Invoke-LevelGains
    if ($LASTEXITCODE -ne 0) { return }
    Invoke-NativeTestShards -Shards $NativeTestShards
    if ($LASTEXITCODE -ne 0) { return }
    Invoke-LevelFingerprint
}

if ($Longrun -and -not (Test-Path "$RepoRoot/src/Chipestra.Native/tools/CMakeLists.txt")) {
    Write-Host "SKIP: -Longrun needs src/Chipestra.Native/tools (the diagnostic tools are not part of this checkout)." -ForegroundColor Yellow
} elseif ($Longrun) {
    Invoke-BuildGateStep -Name "Native: cmake build chipestra_stress_longrun (Release)" -ScriptBlock {
        cmake --build build/native --config Release --target chipestra_stress_longrun
    }
    Invoke-BuildGateStep -Name "Native: chipestra_stress_longrun.exe (long-run stress test, ~$([math]::Round($LongrunSustainSeconds / 60)) min)" -ScriptBlock {
        & "$RepoRoot/build/native/Release/chipestra_stress_longrun.exe" $LongrunCycles $LongrunSustainSeconds $LongrunSamplePeriodSeconds
    }
}

# 2. Managed (Core / App / Core.Tests) - dotnet SDK owns this build, Native is excluded
#    from Chipestra.slnx's build graph (the dotnet SDK cannot build the C++ project).
# A running application holds its files in bin/Release. It is not stopped: the managed build and tests then
# use bin/alt instead, and bin/Release keeps the previous build.
$managedArgs = @()
$appBinRoot = "$RepoRoot/src/Chipestra.App/bin"
$appExe = "$appBinRoot/Release/net10.0-windows/Chipestra.exe"
if (Test-Path $appExe) {
    try { ([IO.File]::Open($appExe, 'Open', 'ReadWrite', 'None')).Close() }
    catch {
        Write-Host "WARNING: $appExe is in use (is the application running?). Building into bin/alt instead; bin/Release is not updated, so do not package it." -ForegroundColor Yellow
        $managedArgs = @('-p:BaseOutputPath=bin/alt/')
        $appBinRoot = "$appBinRoot/alt"
    }
}
Invoke-BuildGateStep -Name "Managed: dotnet build (Release)" -ScriptBlock {
    dotnet build Chipestra.slnx -c Release @managedArgs
}

# 2.5. Deployment check: the App's bin folder must hold the same chipestra_native.dll
#      that step 1 built. An incremental dotnet build can leave a stale copy even
#      though the Native build and tests passed.
Write-StepHeader -Name "Deployment: chipestra_native.dll MD5 match (build output vs App bin)"
$nativeBuildDll = "$RepoRoot/build/native/Release/chipestra_native.dll"
$appBinDll = "$appBinRoot/Release/net10.0-windows/chipestra_native.dll"
if (-not (Test-Path $nativeBuildDll)) {
    Write-StepFail -Name "Deployment: chipestra_native.dll MD5 match" -Detail "Native build DLL not found: $nativeBuildDll"
    exit 1
}
if (-not (Test-Path $appBinDll)) {
    Write-StepFail -Name "Deployment: chipestra_native.dll MD5 match" -Detail "App bin DLL not found: $appBinDll"
    exit 1
}
$hashNative = (Get-FileHash -Algorithm MD5 -Path $nativeBuildDll).Hash
$hashApp = (Get-FileHash -Algorithm MD5 -Path $appBinDll).Hash
if ($hashNative -ne $hashApp) {
    Write-StepFail -Name "Deployment: chipestra_native.dll MD5 match" `
        -Detail "build/native/Release ($hashNative) != App bin ($hashApp) - the App is NOT running the DLL you just built. Re-run 'dotnet build Chipestra.slnx -c Release' (or delete the App's bin/obj) and try again."
    exit 1
}
Write-StepOk -Name "Deployment: chipestra_native.dll MD5 match ($hashNative)"

# 2.6. version.props shape: three integers, Major >= 0, Minor 0-999, Patch 0-99.
#      Format check only - whether the number was bumped for a change is a commit-review matter.
Write-StepHeader -Name "Version: version.props format (Major >= 0, Minor 0-999, Patch 0-99)"
$versionPropsPath = "$RepoRoot/version.props"
if (-not (Test-Path $versionPropsPath)) {
    Write-StepFail -Name "Version: version.props format" -Detail "version.props not found at the repo root."
    exit 1
}
[xml]$versionPropsXml = Get-Content $versionPropsPath -Raw
$versionGroup = @($versionPropsXml.Project.PropertyGroup) | Where-Object { $_.ChipestraMajor -ne $null } | Select-Object -First 1
$versionProblems = @()
foreach ($part in @(@('ChipestraMajor', 0, [int]::MaxValue), @('ChipestraMinor', 0, 999), @('ChipestraPatch', 0, 99))) {
    $raw = if ($versionGroup) { [string]$versionGroup.($part[0]) } else { '' }
    $parsed = 0
    if (-not [int]::TryParse($raw.Trim(), [ref]$parsed) -or $raw.Trim() -notmatch '^[0-9]+$') {
        $versionProblems += "$($part[0]) is '$raw' (must be a non-negative integer)"
    } elseif ($parsed -lt $part[1] -or $parsed -gt $part[2]) {
        $versionProblems += "$($part[0]) is $parsed (allowed range $($part[1])-$($part[2]))"
    }
}
if ($versionProblems.Count -gt 0) {
    Write-StepFail -Name "Version: version.props format" -Detail (($versionProblems | ForEach-Object { "  $_" }) -join "`n")
    exit 1
}
Write-StepOk -Name ("Version: version.props = {0}.{1}.{2}" -f $versionGroup.ChipestraMajor.Trim(), $versionGroup.ChipestraMinor.Trim(), $versionGroup.ChipestraPatch.Trim())

# 3. Tests
Invoke-BuildGateStep -Name "Tests: dotnet test (Release)" -ScriptBlock {
    dotnet test tests/Chipestra.Core.Tests -c Release --no-build @managedArgs
}
Invoke-BuildGateStep -Name "Tests: Chipestra.App.Tests (Release)" -ScriptBlock {
    dotnet test tests/Chipestra.App.Tests -c Release --no-build @managedArgs
}

# 4. No unexpected untracked/generated files left behind.
Write-StepHeader -Name "Git: unexpected file check (git status --porcelain)"
$global:LASTEXITCODE = 0
$gitStatus = git status --porcelain
if ($LASTEXITCODE -ne 0) {
    Write-StepFail -Name "Git: unexpected file check" -Detail "git status --porcelain failed (exit code $LASTEXITCODE)"
    exit $LASTEXITCODE
}
if ($gitStatus) {
    $detail = ($gitStatus | ForEach-Object { "  $_" }) -join "`n"
    Write-StepFail -Name "Git: unexpected file check" -Detail "Unexpected untracked/modified files:`n$detail"
    exit 1
}
Write-StepOk -Name "Git: no unexpected files"

# 5. No control characters in the tracked text files. A backslash escape that was interpreted on its way into a file
#    (a Windows path written through a shell or a script) leaves a control character or a stray carriage
#    return; tabs, line feeds and a carriage return that is part of CR LF are fine. Files under thirdparty/ are
#    upstream sources and are skipped.
Write-StepHeader -Name "Text: no control characters in tracked text files"
$textExtensions = @('.md', '.txt', '.xml', '.cpp', '.h', '.hpp', '.ipp', '.c', '.inc', '.cs', '.xaml', '.ps1', '.py', '.lua', '.cmake', '.props', '.csproj', '.json', '.slnx', '.cfg', '.gitignore')
$controlProblems = New-Object System.Collections.Generic.List[string]
$controlPattern = [regex]'[\x00-\x08\x0B\x0C\x0E-\x1F\x7F]|\r(?!\n)'
foreach ($file in (git ls-files)) {
    if ($file.StartsWith('thirdparty/')) { continue }
    if ($textExtensions -notcontains [System.IO.Path]::GetExtension($file).ToLowerInvariant() -and [System.IO.Path]::GetFileName($file) -ne '.gitignore') { continue }
    $path = Join-Path $RepoRoot $file
    if (-not (Test-Path -LiteralPath $path)) { continue }
    # (read as Latin-1 so that every byte is one character and the byte values can be matched directly)
    $content = [System.Text.Encoding]::GetEncoding(28591).GetString([System.IO.File]::ReadAllBytes($path))
    foreach ($m in $controlPattern.Matches($content)) {
        $lineNumber = 1 + ($content.Substring(0, $m.Index).Split("`n").Length - 1)
        $controlProblems.Add(("  {0}:{1}: byte 0x{2:X2}" -f $file, $lineNumber, [int][char]$m.Value))
        if ($controlProblems.Count -ge 50) { break }
    }
    if ($controlProblems.Count -ge 50) { break }
}
if ($controlProblems.Count -gt 0) {
    Write-StepFail -Name "Text: control characters" -Detail ("Control characters (or a carriage return that is not part of CR LF) in tracked text files:`n" + ($controlProblems -join "`n"))
    exit 1
}
Write-StepOk -Name "Text: no control characters"

Write-StepTimes
Write-Host ""
Write-Host "Build gate: PASS" -ForegroundColor Green
exit 0
