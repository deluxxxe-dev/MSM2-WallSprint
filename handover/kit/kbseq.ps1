# Keyboard/mouse sequence via SendInput (test tooling). Steps: "down:W", "up:W", "down:RMB", "up:RMB", "wait:500".
param([string[]]$Steps, [string]$Log, [string]$StepList)
if ($StepList) { $Steps = $StepList.Split('|') }
& "$PSScriptRoot/wins.ps1" -Match Spider -Front Spider | Out-Null
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
public static class KB2 {
  [StructLayout(LayoutKind.Sequential)] public struct KEYBDINPUT { public ushort wVk; public ushort wScan; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
  [StructLayout(LayoutKind.Sequential)] public struct MOUSEINPUT { public int dx; public int dy; public uint mouseData; public uint dwFlags; public uint time; public IntPtr dwExtraInfo; }
  [StructLayout(LayoutKind.Explicit, Size=40)] public struct INPUT { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KEYBDINPUT ki; [FieldOffset(8)] public MOUSEINPUT mi; }
  [DllImport("user32.dll", SetLastError=true)] public static extern uint SendInput(uint n, INPUT[] i, int size);
  public static uint Key(ushort scan, bool up) { var a = new INPUT[1]; a[0].type = 1; a[0].ki.wScan = scan; a[0].ki.dwFlags = 0x0008u | (up ? 0x0002u : 0u); return SendInput(1, a, Marshal.SizeOf(typeof(INPUT))); }
  public static uint Mouse(uint flags) { var a = new INPUT[1]; a[0].type = 0; a[0].mi.dwFlags = flags; return SendInput(1, a, Marshal.SizeOf(typeof(INPUT))); }
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, System.Text.StringBuilder b, int n);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
  public static void Center() { SetCursorPos(GetSystemMetrics(0) / 2, GetSystemMetrics(1) / 2); }
  public static string FgTitle() { var b = new System.Text.StringBuilder(256); GetWindowText(GetForegroundWindow(), b, 256); return b.ToString(); }
  public static uint Move(int dx, int dy) { var a = new INPUT[1]; a[0].type = 0; a[0].mi.dx = dx; a[0].mi.dy = dy; a[0].mi.dwFlags = 0x0001u; return SendInput(1, a, Marshal.SizeOf(typeof(INPUT))); }
}
"@
$sc = @{ W = 0x11; A = 0x1E; S = 0x1F; D = 0x20; SPACE = 0x39; SHIFT = 0x2A; ESC = 0x01; CTRL = 0x1D; C = 0x2E; ALT = 0x38; Q = 0x10; E = 0x12; F = 0x21; R = 0x13; ENTER = 0x1C; TAB = 0x0F; X = 0x2D; Z = 0x2C; V = 0x2F; G = 0x22; F7 = 0x41; T = 0x14 }
$fgLog = "$PSScriptRoot/fg.log"
$down = @()
foreach ($s in $Steps) {
  $k, $v = $s.Split(':')
  if ($k -eq 'down') { $t = [KB2]::FgTitle(); if ($t -notmatch 'Spider') { Add-Content $fgLog ("{0} fg_not_game title=[{1}] step={2}" -f (Get-Date -Format 'HH:mm:ss.fff'), $t, $s); & "$PSScriptRoot/wins.ps1" -Match Spider -Front Spider | Out-Null; Start-Sleep -Milliseconds 150
    if ([KB2]::FgTitle() -notmatch 'Spider') { Start-Sleep -Milliseconds 400; & "$PSScriptRoot/wins.ps1" -Match Spider -Front Spider | Out-Null; Start-Sleep -Milliseconds 200 }
    if ([KB2]::FgTitle() -notmatch 'Spider') { Add-Content $fgLog ("{0} ABORTED not sent" -f (Get-Date -Format 'HH:mm:ss.fff')); foreach ($d in $down) { if ($d -eq 'RMB') { [void][KB2]::Mouse(0x0010) } elseif ($d -eq 'LMB') { [void][KB2]::Mouse(0x0004) } else { [void][KB2]::Key($sc[$d], $true) } }; Write-Output 'ABORTED: the game is not in front'; exit 3 } } }
  switch ($k) {
    'down' { $down += $v.ToUpper(); if ($v.ToUpper() -eq 'RMB') { [KB2]::Center(); $r = [KB2]::Mouse(0x0008) } elseif ($v.ToUpper() -eq 'LMB') { $r = [KB2]::Mouse(0x0002) } else { $r = [KB2]::Key($sc[$v.ToUpper()], $false) } }
    'up' { if ($v.ToUpper() -eq 'RMB') { $r = [KB2]::Mouse(0x0010) } elseif ($v.ToUpper() -eq 'LMB') { $r = [KB2]::Mouse(0x0004) } else { $r = [KB2]::Key($sc[$v.ToUpper()], $true) } }
    'wait' { Start-Sleep -Milliseconds ([int]$v) }
    'move' { $dx, $dy, $n = $v.Split(','); if (-not $n) { $n = 1 }; for ($i = 0; $i -lt [int]$n; $i++) { $r = [KB2]::Move([int]$dx, [int]$dy); Start-Sleep -Milliseconds 10 } }
  }
  if ($Log) { Add-Content $Log ("{0} {1}" -f (Get-Date -Format 'HH:mm:ss.fff'), $s) }
}
