# Builds and tests Zebra quietly on Windows, in the same words as scripts/check.sh: prints only
# compiler problems, the names of failing tests and one summary line. Full logs go to
# <build folder>/check-configure.log, check-build.log and check-test.log.
#
# usage: scripts\check.ps1 [-BuildOnly] [-Tests <regex>] [-Preset <name>]
#   -Preset picks the CMake configure preset (default windows). Run it from the x64 Native Tools
#   Command Prompt for VS 2022, where cl, cmake and ninja are on the PATH.
#   The soak tests (ctest label "soak") are left out. Exit status: 0 if everything passed, 1 if not.

param([switch]$BuildOnly, [string]$Tests = "", [string]$Preset = "windows")

# Work from the repository's top folder, wherever this is run from, as check.sh does.
Push-Location (Join-Path $PSScriptRoot "..")

# MSVC writes "error C2065:" and "warning C4100:"; clang writes "error:" and "warning:". Match both.
$errorPattern = '\berror(:| [A-Z]+\d+:)'
$warningPattern = '\bwarning(:| [A-Z]+\d+:)'

# The windows and linux presets build into "build"; a preset named windows-<x> builds into "build-<x>"
# (windows-vulkan -> build-vulkan).
$buildDir = "build"
if ($Preset -like "windows-*") {
    $buildDir = "build-" + $Preset.Substring("windows-".Length)
}

$jobs = 2
if ($env:GV_BUILD_JOBS) {
    $jobs = [int]$env:GV_BUILD_JOBS
}
elseif ([Environment]::ProcessorCount -gt 2) {
    $jobs = [Environment]::ProcessorCount
}

$configureLog = Join-Path $buildDir "check-configure.log"
$buildLog = Join-Path $buildDir "check-build.log"
$testLog = Join-Path $buildDir "check-test.log"

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

# The distinct lines of $file matching $pattern, in order, at most $max of them.
function Get-FirstDistinct([string]$file, [string]$pattern, [int]$max) {
    $lines = @()
    if (-not (Test-Path $file)) { return $lines }
    $seen = @{}
    foreach ($line in Get-Content $file) {
        if ($line -match $pattern -and -not $seen.ContainsKey($line)) {
            $seen[$line] = $true
            $lines += $line
            if ($lines.Count -ge $max) { break }
        }
    }
    return $lines
}

# A failed configure leaves CMakeCache.txt behind, so test for build.ninja instead: when it is
# missing, configure. Testing for CMakeCache.txt would skip configuring after a failed configure.
if (-not (Test-Path (Join-Path $buildDir "build.ninja"))) {
    cmake --preset $Preset *> $configureLog
    if ($LASTEXITCODE -ne 0) {
        $problems = Select-String -Path $configureLog -Pattern "CMake Error" -Context 0,3
        foreach ($problem in ($problems | Select-Object -First 5)) {
            Write-Output $problem.Line
            $problem.Context.PostContext | Write-Output
        }
        Write-Output "configure failed · full log: $configureLog"
        Pop-Location
        exit 1
    }
}

cmake --build $buildDir -j $jobs *> $buildLog
if ($LASTEXITCODE -ne 0) {
    # Errors first, then warnings while there is room in the 20 lines; the last 15 if nothing matched.
    $errors = Get-FirstDistinct $buildLog $errorPattern 20
    foreach ($line in $errors) { Write-Output $line }
    $warnings = Get-FirstDistinct $buildLog $warningPattern 20
    if ($errors.Count -lt 20) {
        foreach ($line in ($warnings | Select-Object -First (20 - $errors.Count))) { Write-Output $line }
    }
    if ($errors.Count -eq 0 -and $warnings.Count -eq 0) {
        Get-Content $buildLog -Tail 15
    }
    $warningCount = (Select-String -Path $buildLog -Pattern $warningPattern -AllMatches).Count
    if ($warningCount -ne 0) {
        Write-Output "($warningCount compiler warnings: grep warning: $buildLog)"
    }
    Write-Output "build FAILED · full log: $buildLog"
    Pop-Location
    exit 1
}

$warningCount = (Select-String -Path $buildLog -Pattern $warningPattern -AllMatches).Count
if ($warningCount -ne 0) {
    Write-Output "($warningCount compiler warnings: grep warning: $buildLog)"
}

if ($BuildOnly) {
    Write-Output "build ok · full log: $buildLog"
    Pop-Location
    exit 0
}

$ctestArgs = @("--test-dir", $buildDir, "-j", $jobs, "--output-on-failure", "-LE", "soak")
if ($Tests -ne "") { $ctestArgs += @("-R", $Tests) }
ctest @ctestArgs *> $testLog
$testStatus = $LASTEXITCODE

# CMake 3.31 ends "100% tests passed, 0 tests failed out of 12"; newer end "100% tests passed out of
# 1767". Match both. The failed count is 0 when no "tests failed" is there.
$summaryLine = Select-String -Path $testLog -Pattern "tests passed.* out of (\d+)" | Select-Object -Last 1
if (-not $summaryLine) {
    # No summary line. With -Tests given, the pattern matched nothing, which is a failure. Without it,
    # a clean build with nothing to run is a pass, because the drawing tests are off on Windows.
    if ($Tests -ne "" -or $testStatus -ne 0) {
        Get-Content $testLog -Tail 15
        Write-Output "build ok · tests did not run properly · full log: $testLog"
        Pop-Location
        exit 1
    }
    Write-Output "build ok · no tests ran · full log: $testLog"
    Pop-Location
    exit 0
}

$total = [int]($summaryLine.Line -replace '.*out of (\d+).*', '$1')
$failedMatch = [regex]::Match($summaryLine.Line, '(\d+) tests failed')
$failed = 0
if ($failedMatch.Success) { $failed = [int]$failedMatch.Groups[1].Value }

if ($testStatus -ne 0) {
    $inFailed = $false
    foreach ($line in Get-Content $testLog) {
        if ($line -match "The following tests FAILED") { $inFailed = $true; continue }
        if ($inFailed -and $line.Trim() -ne "") { Write-Output $line }
    }
    Write-Output "build ok · $($total - $failed)/$total tests passed, $failed FAILED · full log: $testLog"
    Pop-Location
    exit 1
}

Write-Output "build ok · $total/$total tests passed · full log: $testLog"
Pop-Location
exit 0
