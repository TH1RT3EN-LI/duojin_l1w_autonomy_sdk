<#
.SYNOPSIS
  Auto-detect and attach the M260C microphone and speaker USB endpoints to WSL with usbipd-win.

.DESCRIPTION
  The rules are based on docs/archived/legacy_intro/usbipd_wsl.html:
    - Microphone endpoint: 2207:0001, usually shown as Digital_Array_Mic / XFM-DP-V0.0.18.
    - Speaker endpoint: 0d8c:0012, usually shown as USB Audio Device / C-Media / 扬声器.
    - Optional serial endpoint: 1a86:55d4, usually shown as CH9102.

  Run in Windows PowerShell. Binding may require an elevated PowerShell window.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\m260c_usbipd_auto_attach.ps1

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\m260c_usbipd_auto_attach.ps1 -IncludeSerial -Verify

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\m260c_usbipd_auto_attach.ps1 -Distro Ubuntu-22.04 -Reset -ForceBind

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\m260c_usbipd_auto_attach.ps1 -ForceBind -ReleaseWindowsAudio -Verify

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\m260c_usbipd_auto_attach.ps1 -ElevateIfNeeded -ForceBind -Verify
#>

[CmdletBinding()]
param(
  [string]$Distro = "",
  [switch]$NoSpeaker,
  [switch]$IncludeSerial,
  [switch]$Reset,
  [switch]$ForceBind,
  [switch]$ReleaseWindowsAudio,
  [switch]$ElevateIfNeeded,
  [switch]$Verify,
  [switch]$ListOnly,
  [switch]$WhatIfOnly
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$AudioVidPid = "2207:0001"
$SpeakerVidPid = "0d8c:0012"
$SerialVidPid = "1a86:55d4"
$KnownWrongVidPid = $SpeakerVidPid

$AudioKeywords = @(
  "Digital_Array_Mic",
  "Digital Array Mic",
  "XFM-DP",
  "XFMDPV0018",
  "M260C"
)

$SpeakerKeywords = @(
  "USB Audio Device",
  "C-Media",
  "扬声器",
  "Speaker",
  "Playback"
)

$SerialKeywords = @(
  "CH9102",
  "USB-Enhanced-SERIAL",
  "QinHeng"
)

function Write-Step {
  param([string]$Message)
  Write-Host "[m260c-usbipd] $Message"
}

function Test-CommandAvailable {
  param([string]$Name)
  return $null -ne (Get-Command $Name -ErrorAction SilentlyContinue)
}

function Test-IsAdministrator {
  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($identity)
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Quote-Argument {
  param([string]$Value)
  if ($Value -match '[\s"]') {
    return '"' + ($Value -replace '"', '\"') + '"'
  }
  return $Value
}

function Get-SelfArgumentList {
  $arguments = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $PSCommandPath)
  if ($Distro -ne "") {
    $arguments += @("-Distro", $Distro)
  }
  if ($NoSpeaker) {
    $arguments += "-NoSpeaker"
  }
  if ($IncludeSerial) {
    $arguments += "-IncludeSerial"
  }
  if ($Reset) {
    $arguments += "-Reset"
  }
  if ($ForceBind) {
    $arguments += "-ForceBind"
  }
  if ($ReleaseWindowsAudio) {
    $arguments += "-ReleaseWindowsAudio"
  }
  if ($Verify) {
    $arguments += "-Verify"
  }
  if ($ListOnly) {
    $arguments += "-ListOnly"
  }
  if ($WhatIfOnly) {
    $arguments += "-WhatIfOnly"
  }
  return $arguments
}

function Start-ElevatedSelf {
  $argumentString = (Get-SelfArgumentList | ForEach-Object { Quote-Argument $_ }) -join " "
  Write-Step "Opening an elevated PowerShell window through UAC."
  $process = Start-Process -FilePath "powershell.exe" -Verb RunAs -ArgumentList $argumentString -Wait -PassThru
  return $process.ExitCode
}

function Invoke-Checked {
  param(
    [Parameter(Mandatory = $true)][string]$FilePath,
    [Parameter(Mandatory = $true)][string[]]$Arguments
  )

  $printable = "$FilePath $($Arguments -join ' ')"
  if ($WhatIfOnly) {
    Write-Step "DRY RUN: $printable"
    return
  }

  Write-Step $printable
  & $FilePath @Arguments
  if ($LASTEXITCODE -ne 0) {
    throw "Command failed with exit code ${LASTEXITCODE}: $printable"
  }
}

function ConvertFrom-UsbipdList {
  param([string[]]$Lines)

  $devices = @()
  foreach ($line in $Lines) {
    $trimmed = $line.Trim()
    if ($trimmed -eq "" -or $trimmed -match "^BUSID\s+" -or $trimmed -match "^Persisted:") {
      continue
    }
    if ($trimmed -match "^(?<busid>\d+-\d+(?:\.\d+)*)\s+(?<vidpid>[0-9a-fA-F]{4}:[0-9a-fA-F]{4})\s+(?<tail>.+?)\s{2,}(?<state>Not shared|Shared|Attached|Detached|Unavailable|Unknown)$") {
      $devices += [pscustomobject]@{
        BusId = $Matches.busid
        VidPid = $Matches.vidpid.ToLowerInvariant()
        Description = $Matches.tail.Trim()
        State = $Matches.state.Trim()
        Raw = $line
      }
      continue
    }
    if ($trimmed -match "^(?<busid>\d+-\d+(?:\.\d+)*)\s+(?<vidpid>[0-9a-fA-F]{4}:[0-9a-fA-F]{4})\s+(?<tail>.+)$") {
      $busid = $Matches.busid
      $vidpid = $Matches.vidpid.ToLowerInvariant()
      $tail = $Matches.tail.Trim()
      $state = ""
      $description = $tail
      if ($tail -match "^(?<desc>.+?)\s{2,}(?<state>\S.+)$") {
        $description = $Matches.desc.Trim()
        $state = $Matches.state.Trim()
      }
      $devices += [pscustomobject]@{
        BusId = $busid
        VidPid = $vidpid
        Description = $description
        State = $state
        Raw = $line
      }
    }
  }
  return $devices
}

function Get-UsbipdDevices {
  if (-not (Test-CommandAvailable "usbipd")) {
    throw "usbipd was not found. Install usbipd-win first, then retry in Windows PowerShell."
  }
  $previousErrorActionPreference = $ErrorActionPreference
  try {
    $script:ErrorActionPreference = "Continue"
    $lines = @(& usbipd list 2>&1 | ForEach-Object { $_.ToString() })
    $exitCode = $LASTEXITCODE
  } finally {
    $script:ErrorActionPreference = $previousErrorActionPreference
  }
  $devices = @(ConvertFrom-UsbipdList -Lines $lines)
  if ($exitCode -ne 0 -and $devices.Count -eq 0) {
    throw "usbipd list failed:`n$($lines -join [Environment]::NewLine)"
  }
  if ($exitCode -ne 0) {
    Write-Warning "usbipd list returned exit code $exitCode, but device rows were parseable. Continuing; this often happens with USB filter warnings such as 'hrdevmon'."
  }
  return $devices
}

function Test-DescriptionMatches {
  param(
    [string]$Description,
    [string[]]$Keywords
  )
  foreach ($keyword in $Keywords) {
    if ($Description -match [regex]::Escape($keyword)) {
      return $true
    }
  }
  return $false
}

function Select-M260CAudioDevice {
  param([object[]]$Devices)

  $byVidPid = @($Devices | Where-Object { $_.VidPid -eq $AudioVidPid })
  if ($byVidPid.Count -eq 1) {
    return $byVidPid[0]
  }
  if ($byVidPid.Count -gt 1) {
    $keywordMatches = @($byVidPid | Where-Object { Test-DescriptionMatches $_.Description $AudioKeywords })
    if ($keywordMatches.Count -eq 1) {
      return $keywordMatches[0]
    }
    throw "Multiple $AudioVidPid devices found. Replug M260C or pass the busid manually by editing the script selection rules.`n$($byVidPid.Raw -join [Environment]::NewLine)"
  }

  $keywordOnly = @($Devices | Where-Object {
    $_.VidPid -ne $KnownWrongVidPid -and (Test-DescriptionMatches $_.Description $AudioKeywords)
  })
  if ($keywordOnly.Count -eq 1) {
    return $keywordOnly[0]
  }
  if ($keywordOnly.Count -gt 1) {
    throw "Multiple microphone-like M260C candidates found:`n$($keywordOnly.Raw -join [Environment]::NewLine)"
  }

  return $null
}

function Select-M260CSpeakerDevice {
  param([object[]]$Devices)

  $byVidPid = @($Devices | Where-Object { $_.VidPid -eq $SpeakerVidPid })
  if ($byVidPid.Count -eq 1) {
    return $byVidPid[0]
  }
  if ($byVidPid.Count -gt 1) {
    $keywordMatches = @($byVidPid | Where-Object { Test-DescriptionMatches $_.Description $SpeakerKeywords })
    if ($keywordMatches.Count -eq 1) {
      return $keywordMatches[0]
    }
    throw "Multiple $SpeakerVidPid USB speaker/playback candidates found:`n$($byVidPid.Raw -join [Environment]::NewLine)"
  }

  $keywordOnly = @($Devices | Where-Object { Test-DescriptionMatches $_.Description $SpeakerKeywords })
  if ($keywordOnly.Count -eq 1) {
    return $keywordOnly[0]
  }
  return $null
}

function Select-M260CSerialDevice {
  param([object[]]$Devices)

  $byVidPid = @($Devices | Where-Object { $_.VidPid -eq $SerialVidPid })
  if ($byVidPid.Count -eq 1) {
    return $byVidPid[0]
  }
  if ($byVidPid.Count -gt 1) {
    $keywordMatches = @($byVidPid | Where-Object { Test-DescriptionMatches $_.Description $SerialKeywords })
    if ($keywordMatches.Count -eq 1) {
      return $keywordMatches[0]
    }
    throw "Multiple $SerialVidPid CH9102 candidates found:`n$($byVidPid.Raw -join [Environment]::NewLine)"
  }

  $keywordOnly = @($Devices | Where-Object { Test-DescriptionMatches $_.Description $SerialKeywords })
  if ($keywordOnly.Count -eq 1) {
    return $keywordOnly[0]
  }
  return $null
}

function Bind-DeviceIfNeeded {
  param([object]$Device)

  if ($Device.State -like "Shared*" -or $Device.State -like "Attached*") {
    Write-Step "BusId $($Device.BusId) is already $($Device.State)."
    return
  }

  $args = @("bind", "--busid", $Device.BusId)
  if ($ForceBind) {
    $args = @("bind", "--force", "--busid", $Device.BusId)
  }

  if (-not $WhatIfOnly -and -not (Test-IsAdministrator)) {
    throw "BusId $($Device.BusId) is '$($Device.State)', so usbipd bind is required. Re-run this script in an elevated PowerShell window."
  }

  Invoke-Checked -FilePath "usbipd" -Arguments $args
}

function Attach-Device {
  param([object]$Device)

  if ($Reset -and $Device.State -like "Attached*") {
    Invoke-Checked -FilePath "usbipd" -Arguments @("detach", "--busid", $Device.BusId)
  } elseif ($Device.State -like "Attached*") {
    Write-Step "BusId $($Device.BusId) is already attached; skipping attach."
    return
  }

  $args = @("attach", "--wsl")
  if ($Distro -ne "") {
    $args += $Distro
  }
  $args += @("--busid", $Device.BusId)
  Invoke-Checked -FilePath "usbipd" -Arguments $args
}

function Stop-WindowsAudioForUsbAttach {
  if ($NoSpeaker -or -not $ReleaseWindowsAudio) {
    return
  }
  if (-not (Test-IsAdministrator)) {
    throw "-ReleaseWindowsAudio requires an elevated PowerShell window."
  }
  if ($WhatIfOnly) {
    Write-Step "DRY RUN: Stop-Service Audiosrv -Force"
    return
  }
  Write-Step "Temporarily stopping Windows Audio service to release the USB speaker endpoint."
  Stop-Service -Name Audiosrv -Force -ErrorAction Stop
  Start-Sleep -Seconds 2
}

function Start-WindowsAudioAfterUsbAttach {
  if ($NoSpeaker -or -not $ReleaseWindowsAudio) {
    return
  }
  if ($WhatIfOnly) {
    Write-Step "DRY RUN: Start-Service Audiosrv"
    return
  }
  Write-Step "Starting Windows Audio service again."
  Start-Service -Name Audiosrv -ErrorAction Continue
}

function Invoke-WslVerification {
  if (-not (Test-CommandAvailable "wsl.exe")) {
    Write-Warning "wsl.exe was not found; skipping WSL verification."
    return
  }

  $command = @'
set -o pipefail
echo "[WSL] arecord -l"
arecord -l || true
echo
echo "[WSL] aplay -l"
aplay -l || true
echo
echo "[WSL] /proc/asound/cards"
cat /proc/asound/cards 2>/dev/null || true
echo
echo "[WSL] /dev/snd"
ls -la /dev/snd 2>/dev/null || true
'@

  $args = @()
  if ($Distro -ne "") {
    $args += @("-d", $Distro)
  }
  $args += @("--", "bash", "-lc", $command)
  Invoke-Checked -FilePath "wsl.exe" -Arguments $args
}

try {
  $devices = @(Get-UsbipdDevices)
  if ($devices.Count -eq 0) {
    throw "usbipd list returned no parseable USB devices."
  }

  Write-Step "usbipd devices:"
  $devices | Format-Table BusId, VidPid, State, Description -AutoSize

  $audio = Select-M260CAudioDevice -Devices $devices
  if ($null -eq $audio) {
    throw "Could not find M260C audio endpoint. Expected $AudioVidPid Digital_Array_Mic / XFM-DP-V0.0.18."
  }

  $targets = @($audio)
  Write-Step "Selected microphone endpoint: busid=$($audio.BusId), vidpid=$($audio.VidPid), state=$($audio.State), desc=$($audio.Description)"

  if (-not $NoSpeaker) {
    $speaker = Select-M260CSpeakerDevice -Devices $devices
    if ($null -eq $speaker) {
      throw "Could not find M260C speaker/playback endpoint. Expected $SpeakerVidPid USB Audio Device / C-Media."
    }
    $targets += $speaker
    Write-Step "Selected speaker endpoint: busid=$($speaker.BusId), vidpid=$($speaker.VidPid), state=$($speaker.State), desc=$($speaker.Description)"
  }

  if ($IncludeSerial) {
    $serial = Select-M260CSerialDevice -Devices $devices
    if ($null -eq $serial) {
      Write-Warning "Serial endpoint was requested but CH9102 ($SerialVidPid) was not found."
    } else {
      $targets += $serial
      Write-Step "Selected serial endpoint: busid=$($serial.BusId), vidpid=$($serial.VidPid), state=$($serial.State), desc=$($serial.Description)"
    }
  }

  $needsBind = @($targets | Where-Object { $_.State -notlike "Shared*" -and $_.State -notlike "Attached*" })
  $adminRequired = $needsBind.Count -gt 0 -or ($ReleaseWindowsAudio -and -not $NoSpeaker)
  if (-not $WhatIfOnly -and $adminRequired -and -not (Test-IsAdministrator)) {
    if ($ElevateIfNeeded) {
      $exitCode = Start-ElevatedSelf
      exit $exitCode
    }
    throw "One or more selected endpoints need elevated PowerShell before attach. Re-run with -ElevateIfNeeded or run this script in an elevated PowerShell window. Pending busids: $($needsBind.BusId -join ', ')"
  }

  if ($ListOnly) {
    Write-Step "ListOnly requested; not binding or attaching."
    exit 0
  }

  Stop-WindowsAudioForUsbAttach
  try {
    foreach ($target in $targets) {
      Bind-DeviceIfNeeded -Device $target
      Attach-Device -Device $target
    }
  } finally {
    Start-WindowsAudioAfterUsbAttach
  }

  Write-Step "Attach complete. Re-run 'usbipd list' if you want to confirm the Windows-side state."
  if ($Verify) {
    Invoke-WslVerification
  }
  exit 0
} catch {
  Write-Error $_.Exception.Message
  exit 1
}
