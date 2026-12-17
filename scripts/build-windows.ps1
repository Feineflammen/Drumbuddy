param([ValidateSet('Debug', 'Release')][string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$ProjectDir = Split-Path $PSScriptRoot -Parent
$BuildDir = Join-Path $ProjectDir 'build-windows'

function Find-BuildTool {
    param([string]$Name)
    $Command = Get-Command $Name -ErrorAction SilentlyContinue
    if ($Command) { return $Command.Source }
    $VisualStudioTool = Get-ChildItem -LiteralPath "${env:ProgramFiles(x86)}\Microsoft Visual Studio" -Filter "$Name.exe" -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match 'Microsoft\\CMake\\CMake\\bin' } | Select-Object -First 1 -ExpandProperty FullName
    if (!$VisualStudioTool) { throw "$Name was not found. Install the Visual Studio C++ CMake tools." }
    return $VisualStudioTool
}

function Invoke-Checked {
    param([string]$Executable, [string[]]$Arguments)
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Executable failed with exit code $LASTEXITCODE" }
}

& (Join-Path $PSScriptRoot 'fetch-sdk.ps1')
$CMake = Find-BuildTool 'cmake'
$CTest = Find-BuildTool 'ctest'
Invoke-Checked $CMake @('-S', $ProjectDir, '-B', $BuildDir, '-G', 'Visual Studio 17 2022', '-A', 'x64')
Invoke-Checked $CMake @('--build', $BuildDir, '--config', $Configuration, '--parallel', '2')
Invoke-Checked $CTest @('--test-dir', $BuildDir, '-C', $Configuration, '--output-on-failure')
Write-Host "Build and tests finished. Plugin folder: $BuildDir/VST3/$Configuration/DrumBuddy.vst3"
Write-Host 'Copy the entire DrumBuddy.vst3 folder to your DAW plugin location. No automatic installation was performed.'
