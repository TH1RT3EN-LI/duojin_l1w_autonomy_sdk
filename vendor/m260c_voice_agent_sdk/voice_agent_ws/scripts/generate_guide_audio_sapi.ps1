param(
    [string]$Workspace = (Split-Path -Parent $PSScriptRoot),
    [string]$VoiceName = "Microsoft Huihui Desktop",
    [switch]$Overwrite
)

$ErrorActionPreference = "Stop"

Add-Type -AssemblyName System.Speech

$configPath = Join-Path $Workspace "site_content\guide_scenes.json"
if (-not (Test-Path $configPath)) {
    $configPath = Join-Path $Workspace "config\guide_scenes.json"
}
if (-not (Test-Path $configPath)) {
    throw "Guide scene config not found: $configPath"
}

$config = Get-Content -Raw -Encoding UTF8 $configPath | ConvertFrom-Json
$synth = New-Object System.Speech.Synthesis.SpeechSynthesizer
$installedVoice = $synth.GetInstalledVoices() | Where-Object { $_.VoiceInfo.Name -eq $VoiceName } | Select-Object -First 1
if (-not $installedVoice) {
    $available = ($synth.GetInstalledVoices() | ForEach-Object { $_.VoiceInfo.Name }) -join ", "
    throw "Voice '$VoiceName' is not installed. Available voices: $available"
}

$synth.SelectVoice($VoiceName)
$format = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo -ArgumentList 16000, ([System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen), ([System.Speech.AudioFormat.AudioChannel]::Mono)

foreach ($scene in $config.scenes) {
    if (-not $scene.audio_file) {
        Write-Host "skip scene without audio_file: $($scene.id)"
        continue
    }
    $relativeAudio = [string]$scene.audio_file
    $outputPath = Join-Path $Workspace ($relativeAudio -replace "/", "\")
    $outputDir = Split-Path -Parent $outputPath
    New-Item -ItemType Directory -Force -Path $outputDir | Out-Null
    if ((Test-Path $outputPath) -and -not $Overwrite) {
        Write-Host "exists: $outputPath"
        continue
    }
    $text = [string]$scene.text
    $synth.SetOutputToWaveFile($outputPath, $format)
    $synth.Speak($text) | Out-Null
    $synth.SetOutputToNull()
    Write-Host "generated: $outputPath"
}

$synth.Dispose()
