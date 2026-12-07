# WallSprint test helper: virtual gamepad through the built-in Windows input injection API
# (Windows.UI.Input.Preview.Injection.InputInjector, "XBOX Synthetic Gamepad Bus"). No driver is installed.
# The injected pad is a Windows.Gaming.Input gamepad, the same API the game and WallSprint read.
#
# Usage:
#   virtual-pad.ps1 -Probe                       create the pad, push the left stick, read it back, remove the pad
#   virtual-pad.ps1 -Sequence <file> [-Log <f>]  play a sequence file, then remove the pad
# Sequence file: one step per line, "<duration_ms> [tokens...]", '#' starts a comment.
#   Axes: LX= LY= RX= RY= (-1..1), triggers LT= RT= (0..1). Buttons: A B X Y LB RB UP DOWN LEFT RIGHT MENU VIEW LS RS.
#   A step holds its state for its duration (re-injected every 16 ms); tokens not given are neutral.
#   "!label text" lines only write the label to the log (used to align with the game log).
# Stop: create a file named virtual-pad.stop next to the sequence (or press Ctrl+C); the pad is always removed.
[CmdletBinding()]
param([switch]$Probe, [string]$Sequence, [string]$Log)
$ErrorActionPreference = 'Stop'
$null = [Windows.UI.Input.Preview.Injection.InputInjector, Windows.UI.Input.Preview.Injection, ContentType = WindowsRuntime]
$null = [Windows.Gaming.Input.Gamepad, Windows.Gaming.Input, ContentType = WindowsRuntime]
$Buttons = @{ A = 'A'; B = 'B'; X = 'X'; Y = 'Y'; LB = 'LeftShoulder'; RB = 'RightShoulder'; UP = 'DPadUp'; DOWN = 'DPadDown';
  LEFT = 'DPadLeft'; RIGHT = 'DPadRight'; MENU = 'Menu'; VIEW = 'View'; LS = 'LeftThumbstick'; RS = 'RightThumbstick' }

function Write-PadLog([string]$text) {
  $line = (Get-Date).ToString('HH:mm:ss.fff') + ' ' + $text
  Write-Output $line
  if ($Log) { Add-Content -LiteralPath $Log -Value $line -Encoding UTF8 }
}
function Limit-Value([double]$v, [double]$lo, [double]$hi) { [Math]::Max($lo, [Math]::Min($hi, $v)) }
function New-PadState([string[]]$tokens) {
  $s = New-Object Windows.UI.Input.Preview.Injection.InjectedInputGamepadInfo
  $mask = 0
  foreach ($t in $tokens) {
    if (-not $t) { continue }
    if ($t -match '^(LX|LY|RX|RY|LT|RT)=(-?[0-9.]+)$') {
      $v = [double]$Matches[2]
      switch ($Matches[1]) {
        'LX' { $s.LeftThumbstickX = Limit-Value $v -1 1 } 'LY' { $s.LeftThumbstickY = Limit-Value $v -1 1 }
        'RX' { $s.RightThumbstickX = Limit-Value $v -1 1 } 'RY' { $s.RightThumbstickY = Limit-Value $v -1 1 }
        'LT' { $s.LeftTrigger = Limit-Value $v 0 1 } 'RT' { $s.RightTrigger = Limit-Value $v 0 1 } }
    } elseif ($Buttons.ContainsKey($t.ToUpperInvariant())) {
      $mask = $mask -bor [int][Windows.Gaming.Input.GamepadButtons]::($Buttons[$t.ToUpperInvariant()])
    } else { throw "unknown token '$t'" }
  }
  $s.Buttons = [Windows.Gaming.Input.GamepadButtons]$mask
  return $s
}

$inj = [Windows.UI.Input.Preview.Injection.InputInjector]::TryCreate()
if (-not $inj) { throw 'InputInjector.TryCreate returned null (injection not available)' }
$before = [Windows.Gaming.Input.Gamepad]::Gamepads.Count
$inj.InitializeGamepadInjection()
try {
  Start-Sleep -Milliseconds 1200
  Write-PadLog ("VPAD init gamepads_before=$before after=" + [Windows.Gaming.Input.Gamepad]::Gamepads.Count)
  if ($Probe) {
    $inj.InjectGamepadInput((New-PadState @('LY=0.5', 'A')))
    Start-Sleep -Milliseconds 300
    foreach ($g in [Windows.Gaming.Input.Gamepad]::Gamepads) { $r = $g.GetCurrentReading(); Write-PadLog ("VPAD read ly=" + $r.LeftThumbstickY + " buttons=" + $r.Buttons) }
    $inj.InjectGamepadInput((New-PadState @()))
  }
  if ($Sequence) {
    $stop = Join-Path (Split-Path -Parent (Resolve-Path -LiteralPath $Sequence)) 'virtual-pad.stop'
    $n = 0
    foreach ($raw in (Get-Content -LiteralPath $Sequence)) {
      $line = ($raw -replace '#.*$', '').Trim()
      if (-not $line) { continue }
      if (Test-Path -LiteralPath $stop) { Write-PadLog 'VPAD stop file found'; break }
      if ($line.StartsWith('!')) { Write-PadLog ('VPAD label ' + $line.Substring(1).Trim()); continue }
      $parts = $line -split '\s+'
      $ms = [int]$parts[0]; $tokens = @($parts | Select-Object -Skip 1); $state = New-PadState $tokens
      $n++; Write-PadLog ("VPAD step $n ms=$ms " + ($tokens -join ' '))
      $sw = [Diagnostics.Stopwatch]::StartNew()
      do { $inj.InjectGamepadInput($state); Start-Sleep -Milliseconds 16 } while ($sw.ElapsedMilliseconds -lt $ms)
    }
    $inj.InjectGamepadInput((New-PadState @()))
  }
} finally {
  $inj.UninitializeGamepadInjection()
  Write-PadLog 'VPAD removed'
}
