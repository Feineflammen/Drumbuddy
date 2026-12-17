$ErrorActionPreference = 'Stop'
$ProjectDir = Split-Path $PSScriptRoot -Parent
$SdkDir = Join-Path $ProjectDir 'external/vst3sdk'
$SdkCommit = '3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96'

function Invoke-Git {
    & git @args
    if ($LASTEXITCODE -ne 0) { throw "git failed with exit code $LASTEXITCODE" }
}

if (!(Test-Path $SdkDir)) {
    New-Item -ItemType Directory -Force (Split-Path $SdkDir -Parent) | Out-Null
    Invoke-Git clone --branch v3.8.1_build_84 --depth 1 https://github.com/steinbergmedia/vst3sdk.git $SdkDir
}
if (Test-Path (Join-Path $SdkDir '.git')) {
    $ActualCommit = (& git -C $SdkDir rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $ActualCommit -ne $SdkCommit) {
        throw "Unexpected SDK commit. Expected $SdkCommit; found $ActualCommit. Existing SDK was not changed."
    }
    Invoke-Git -C $SdkDir submodule update --init --depth 1 base cmake pluginterfaces public.sdk
} else {
    $Marker = Join-Path $SdkDir 'DRUMBUDDY_SDK_COMMIT.txt'
    if (!(Test-Path $Marker) -or (Get-Content $Marker -Raw).Trim() -ne $SdkCommit) {
        throw 'Existing SDK has no matching version marker. See README.md.'
    }
}
Write-Host 'Official Steinberg VST3 SDK 3.8.1 is ready.'
