# WallSprint test helper: scripted gamepad input for automated in-game tests. Two backends:
#   -Backend Shm (default): writes the pad state into the shared memory "Local\MSM2WS_TestPad". WallSprint's WGI read
#     hook (camera_ref.cpp testPadApply) replaces the reading of the game's real pad with it while active=1, so the game
#     and the MOD see the scripted input. Needs a real pad plugged in (left idle) so the game keeps reading. Without this
#     tool running nothing changes in the game.
#   -Backend Inject: the built-in Windows input injection pad (InputInjector, "XBOX Synthetic Gamepad Bus"). VERIFIED
#     2026-12-07 on the owner PC: the pad device appears but Windows.Gaming.Input lists 0 gamepads, so the game never
#     sees it. Kept only for other machines.
#
# Usage:
#   virtual-pad.ps1 -Sequence <file> [-Log <f>]  play a sequence file, then release the pad (active=0 / pad removed)
#   virtual-pad.ps1 -Serve <dir> [-Log <f>]      stay running and play <dir>/next.seq whenever it appears (it is renamed
#                                                to playing.seq, then deleted); between sequences the real pad is used
#   virtual-pad.ps1 -Probe [-Backend Inject]     injection backend only: create the pad and list what WGI sees
# Sequence file: one step per line, "<duration_ms> [tokens...]", '#' starts a comment.
#   Axes: LX= LY= RX= RY= (-1..1), triggers LT= RT= (0..1). Buttons: A B X Y LB RB UP DOWN LEFT RIGHT MENU VIEW LS RS.
#   A step holds its state for its duration (re-sent every 16 ms); tokens not given are neutral.
#   "!label text" lines only write the label to the log (used to align with the game log).
# Stop: create a file named virtual-pad.stop next to the sequence / in the serve folder (or press Ctrl+C); the pad is
# always released.
[CmdletBinding()]
param([switch]$Probe, [string]$Sequence, [string]$Serve, [string]$Log, [ValidateSet('Shm', 'Inject')][string]$Backend = 'Shm')
$ErrorActionPreference = 'Stop'
# Windows.Gaming.Input.GamepadButtons values
$Buttons = @{ MENU = 1; VIEW = 2; A = 4; B = 8; X = 16; Y = 32; UP = 64; DOWN = 128; LEFT = 256; RIGHT = 512; LB = 1024; RB = 2048;
  LS = 4096; RS = 8192 }

function Write-PadLog([string]$text) {
  $line = (Get-Date).ToString('HH:mm:ss.fff') + ' ' + $text
  Write-Output $line
  if ($Log) { Add-Content -LiteralPath $Log -Value $line -Encoding UTF8 }
}
function Limit-Value([double]$v, [double]$lo, [double]$hi) { [Math]::Max($lo, [Math]::Min($hi, $v)) }
function New-PadState([string[]]$tokens) {
  $s = @{ Buttons = 0; LT = 0.0; RT = 0.0; LX = 0.0; LY = 0.0; RX = 0.0; RY = 0.0 }
  foreach ($t in $tokens) {
    if (-not $t) { continue }
    if ($t -match '^(LX|LY|RX|RY|LT|RT)=(-?[0-9.]+)$') {
      $lo = if ($Matches[1] -in 'LT', 'RT') { 0 } else { -1 }
      $s[$Matches[1]] = Limit-Value ([double]$Matches[2]) $lo 1
    } elseif ($Buttons.ContainsKey($t.ToUpperInvariant())) {
      $s.Buttons = $s.Buttons -bor $Buttons[$t.ToUpperInvariant()]
    } else { throw "unknown token '$t'" }
  }
  return $s
}

# --- backends: Open-Pad, Send-Pad <state>, Close-Pad ---
$script:seq = 0
if ($Backend -eq 'Shm') {
  Add-Type -AssemblyName System.Core
  $script:mmf = [IO.MemoryMappedFiles.MemoryMappedFile]::CreateOrOpen('Local\MSM2WS_TestPad', 64)
  $script:acc = $script:mmf.CreateViewAccessor(0, 64)
  function Send-Pad($s, [int]$active = 1) {
    $a = $script:acc; $script:seq++
    $a.Write(12, [uint32]$s.Buttons); $a.Write(16, [double]$s.LT); $a.Write(24, [double]$s.RT); $a.Write(32, [double]$s.LX)
    $a.Write(40, [double]$s.LY); $a.Write(48, [double]$s.RX); $a.Write(56, [double]$s.RY); $a.Write(8, [uint32]$script:seq)
    $a.Write(4, [uint32]$active); $a.Write(0, [uint32]0x44505354)
  }
  function Release-Pad { Send-Pad (New-PadState @()) 0 }
  function Close-Pad { Release-Pad; $script:acc.Dispose(); $script:mmf.Dispose() }
  Write-PadLog 'VPAD backend=shm map=Local\MSM2WS_TestPad'
} else {
  $null = [Windows.UI.Input.Preview.Injection.InputInjector, Windows.UI.Input.Preview.Injection, ContentType = WindowsRuntime]
  $null = [Windows.Gaming.Input.Gamepad, Windows.Gaming.Input, ContentType = WindowsRuntime]
  $script:inj = [Windows.UI.Input.Preview.Injection.InputInjector]::TryCreate()
  if (-not $script:inj) { throw 'InputInjector.TryCreate returned null (injection not available)' }
  $script:inj.InitializeGamepadInjection()
  function Send-Pad($s, [int]$active = 1) {
    $g = New-Object Windows.UI.Input.Preview.Injection.InjectedInputGamepadInfo
    $g.Buttons = [Windows.Gaming.Input.GamepadButtons]$s.Buttons; $g.LeftTrigger = $s.LT; $g.RightTrigger = $s.RT
    $g.LeftThumbstickX = $s.LX; $g.LeftThumbstickY = $s.LY; $g.RightThumbstickX = $s.RX; $g.RightThumbstickY = $s.RY
    $script:inj.InjectGamepadInput($g)
  }
  function Release-Pad { Send-Pad (New-PadState @()) }
  function Close-Pad { Release-Pad; $script:inj.UninitializeGamepadInjection() }
  Start-Sleep -Milliseconds 1200
  Write-PadLog ('VPAD backend=inject wgi_gamepads=' + @([Windows.Gaming.Input.Gamepad]::Gamepads).Count)
}

function Invoke-PadSequence([string]$file, [string]$stop) {
  $n = 0
  foreach ($raw in (Get-Content -LiteralPath $file)) {
    $line = ($raw -replace '#.*$', '').Trim()
    if (-not $line) { continue }
    if (Test-Path -LiteralPath $stop) { Write-PadLog 'VPAD stop file found'; break }
    if ($line.StartsWith('!')) { Write-PadLog ('VPAD label ' + $line.Substring(1).Trim()); continue }
    $parts = $line -split '\s+'
    $ms = [int]$parts[0]; $tokens = @($parts | Select-Object -Skip 1); $state = New-PadState $tokens
    $n++; Write-PadLog ("VPAD step $n ms=$ms " + ($tokens -join ' '))
    $sw = [Diagnostics.Stopwatch]::StartNew()
    do { Send-Pad $state; Start-Sleep -Milliseconds 16 } while ($sw.ElapsedMilliseconds -lt $ms)
  }
  Release-Pad
}

try {
  if ($Probe) {
    if ($Backend -ne 'Inject') { throw '-Probe needs -Backend Inject' }
    Send-Pad (New-PadState @('LY=0.5', 'A')); Start-Sleep -Milliseconds 300
    foreach ($g in [Windows.Gaming.Input.Gamepad]::Gamepads) { $r = $g.GetCurrentReading(); Write-PadLog ("VPAD read ly=" + $r.LeftThumbstickY + " buttons=" + $r.Buttons) }
  }
  if ($Sequence) {
    $stop = Join-Path (Split-Path -Parent (Resolve-Path -LiteralPath $Sequence)) 'virtual-pad.stop'
    Invoke-PadSequence $Sequence $stop
  }
  if ($Serve) {
    $dir = (Resolve-Path -LiteralPath $Serve).Path
    $stop = Join-Path $dir 'virtual-pad.stop'; $next = Join-Path $dir 'next.seq'; $playing = Join-Path $dir 'playing.seq'
    Release-Pad
    Write-PadLog "VPAD serve dir=$dir"
    while (-not (Test-Path -LiteralPath $stop)) {
      if (Test-Path -LiteralPath $next) {
        Move-Item -LiteralPath $next -Destination $playing -Force
        Write-PadLog 'VPAD serve play'
        try { Invoke-PadSequence $playing $stop } catch { Write-PadLog ('VPAD serve error ' + $_.Exception.Message) }
        Remove-Item -LiteralPath $playing -Force
        Write-PadLog 'VPAD serve done'
      }
      if ($Backend -eq 'Inject') { Release-Pad }
      Start-Sleep -Milliseconds 50
    }
    Write-PadLog 'VPAD stop file found'
  }
} finally {
  Close-Pad
  Write-PadLog 'VPAD released'
}
