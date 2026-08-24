param(
  [string]$HostName = "127.0.0.1",
  [int]$Port = 17777,
  [string]$Device = "",
  [switch]$List
)

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$Py = Join-Path $ScriptDir "windows_mic_bridge.py"

$ArgsList = @("--host", $HostName, "--port", "$Port")
if ($Device -ne "") {
  $ArgsList += @("--device", $Device)
}
if ($List) {
  $ArgsList += "--list"
}

python $Py @ArgsList
