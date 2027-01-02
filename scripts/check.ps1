# Builds and tests Zebra quietly on Windows, in the same words as scripts/check.sh: prints only
# compiler problems, the names of failing tests and one summary line. Full logs go to
# <build folder>/check-configure.log, check-build.log and check-test.log.
#
# usage: scripts\check.ps1 [-BuildOnly] [-Tests <regex>] [-Preset <name>]
#   -Preset picks the CMake configure preset (default windows). Run it from the x64 Native Tools
#   Command Prompt for VS 2022, where cl, cmake and ninja are on the PATH.
#   The soak tests (ctest label "soak") are left out. Exit status: 0 if everything passed, 1 if not.

param([switch]$BuildOnly, [string]$Tests = "", [string]$Preset = "windows")

$buildDir = "build"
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

# Prints each matching line once, in order, at most $max of them.
function Show-FirstDistinct([string]$file, [string[]]$patterns, [int]$max) {
    if (-not (Test-Path $file)) { return }
    $seen = @{}
    $count = 0
    foreach ($line in Get-Content $file) {
        foreach ($pattern in $patterns) {
            if ($line -match $pattern) {
                if (-not $seen.ContainsKey($line)) {
                    $seen[$line] = $true
                    Write-Output $line
                    $count++
                }
                break
            }
        }
        if ($count -ge $max) { break }
    }
}

if (-not (Test-Path (Join-Path $buildDir "CMakeCache.txt"))) {
    cmake --preset $Preset *> $configureLog
    if ($LASTEXITCODE -ne 0) {
        Show-FirstDistinct $configureLog @("CMake Error") 20
        Write-Output "configure failed · full log: $configureLog"
        exit 1
    }
}

cmake --build $buildDir -j $jobs *> $buildLog
if ($LASTEXITCODE -ne 0) {
    Show-FirstDistinct $buildLog @("error:", "warning:", "Undefined symbols", "ld: ") 20
    Write-Output "build FAILED · full log: $buildLog"
    exit 1
}

$warningCount = (Select-String -Path $buildLog -Pattern "warning:" -AllMatches).Count
if ($warningCount -ne 0) {
    Write-Output "($warningCount compiler warnings: grep warning: $buildLog)"
}

if ($BuildOnly) {
    Write-Output "build ok · full log: $buildLog"
    exit 0
}

$ctestArgs = @("--test-dir", $buildDir, "-j", $jobs, "--output-on-failure", "-LE", "soak")
if ($Tests -ne "") { $ctestArgs += @("-R", $Tests) }
ctest @ctestArgs *> $testLog
$testStatus = $LASTEXITCODE

$summaryLine = Select-String -Path $testLog -Pattern "tests passed, .* tests failed out of" | Select-Object -Last 1
if (-not $summaryLine) {
    # No tests at all: on Windows the drawing tests are off (GV_BUILD_DRAWING), and the pure tests
    # (gv_pure_tests) arrive in P1.4's second part. A clean build with nothing to run is a pass.
    if ($testStatus -eq 0) {
        Write-Output "build ok · no tests ran · full log: $testLog"
        exit 0
    }
    Get-Content $testLog -Tail 15
    Write-Output "build ok · tests did not run properly · full log: $testLog"
    exit 1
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
    exit 1
}

Write-Output "build ok · $total/$total tests passed · full log: $testLog"
exit 0