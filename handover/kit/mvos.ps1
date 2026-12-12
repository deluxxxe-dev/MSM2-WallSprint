Add-Type @"
using System; using System.Runtime.InteropServices;
public class MW { [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h,int x,int y,int w,int hh,bool r);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[StructLayout(LayoutKind.Sequential)] public struct R { public int l, t, r, b; }
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);}
"@
$p = Get-Process | Where-Object { $_.MainWindowTitle -eq 'Overstrike' } | Select-Object -First 1
for ($i = 0; $i -lt 10; $i++) { [MW]::MoveWindow($p.MainWindowHandle, 0, 0, 1000, 1000, $true) | Out-Null; Start-Sleep -Milliseconds 1500
  $r = New-Object MW+R; [MW]::GetWindowRect($p.MainWindowHandle, [ref]$r) | Out-Null; if ($r.l -eq 0 -and $r.t -eq 0) { break } }
[MW]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
"moved " + $p.Id + " rect " + $r.l + "," + $r.t
