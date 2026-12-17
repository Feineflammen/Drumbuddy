param([switch]$Elevated)
$ErrorActionPreference = 'Stop'
$ProjectDir = Split-Path $PSScriptRoot -Parent
$PluginSource = Join-Path $ProjectDir 'build-windows/VST3/Release/DrumBuddy.vst3'
$PluginRoot = Join-Path $env:CommonProgramFiles 'VST3'
$PluginDestination = Join-Path $PluginRoot 'DrumBuddy.vst3'
$Report = Join-Path $ProjectDir 'test-results/windows-install.json'
$BinaryRelative = 'Contents/x86_64-win/DrumBuddy.vst3'
if (!(Test-Path -LiteralPath (Join-Path $PluginSource $BinaryRelative))) {
    throw 'Windows Release build missing. Run build-windows.ps1 first.'
}
$Identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$Principal = New-Object Security.Principal.WindowsPrincipal($Identity)
if (!$Principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    if ($Elevated) { throw 'Administrator rights were not granted.' }
    $Process = Start-Process -FilePath 'powershell.exe' -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ArgumentList @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $PSCommandPath + '"'), '-Elevated'
    )
    if ($Process.ExitCode -ne 0) { throw "Installation failed (exit $($Process.ExitCode)). Close hosts that have loaded DrumBuddy and retry." }
    Get-Content -LiteralPath $Report
    exit 0
}
try {
    New-Item -ItemType Directory -Force -Path $PluginRoot | Out-Null
    Copy-Item -LiteralPath $PluginSource -Destination $PluginRoot -Recurse -Force
    $SourceHash = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $PluginSource $BinaryRelative)).Hash
    $InstalledHash = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $PluginDestination $BinaryRelative)).Hash
    if ($SourceHash -ne $InstalledHash) { throw 'Installed binary differs from the tested build.' }
    $Result = [ordered]@{ installed = $true; path = $PluginDestination; sha256 = $InstalledHash; utc = [DateTime]::UtcNow.ToString('o') }
    New-Item -ItemType Directory -Force -Path (Split-Path $Report -Parent) | Out-Null
    $Result | ConvertTo-Json | Set-Content -Encoding UTF8 -LiteralPath $Report
    Write-Host "Installed: $PluginDestination"
} catch {
    [ordered]@{ installed = $false; error = $_.Exception.Message; utc = [DateTime]::UtcNow.ToString('o') } | ConvertTo-Json | Set-Content -Encoding UTF8 -LiteralPath $Report
    throw
}
