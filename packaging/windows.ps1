# Builds everything and packs it as dist\Gesture Synth 2 <version> Setup.exe
# Needs Inno Setup 6. Use -BuildDir for a folder that is already built.
param([string] $BuildDir = "")
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")

function Check { if ($LASTEXITCODE -ne 0) { throw "The last command failed." } }

if (-not $BuildDir) {
    $BuildDir = "build\release"
    cmake -B $BuildDir -DGS_BUILD_TESTS=OFF; Check
    cmake --build $BuildDir --config Release --parallel; Check
}
$made = Join-Path (Resolve-Path $BuildDir) "src\plugin\GestureSynth2_artefacts\Release"
$version = (Get-Content VERSION -Raw).Trim()

$iscc = Get-Command iscc -ErrorAction SilentlyContinue
$iscc = if ($iscc) { $iscc.Source } else { "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" }
& $iscc /Qp "/DVersion=$version" "/DMade=$made" packaging\windows.iss; Check
