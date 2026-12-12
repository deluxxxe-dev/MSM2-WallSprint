param([string]$Match='steam', [string]$Front='')
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class W {
  public delegate bool EP(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EP f, IntPtr l);
  [DllImport("user32.dll")] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L,T,R,B; }
}
"@
$list = New-Object System.Collections.ArrayList
[W]::EnumWindows({ param($h,$l)
  if ([W]::IsWindowVisible($h)) {
    $sb = New-Object System.Text.StringBuilder 256; [void][W]::GetWindowText($h,$sb,256)
    $p=0; [void][W]::GetWindowThreadProcessId($h,[ref]$p)
    $pn = (Get-Process -Id $p -ErrorAction SilentlyContinue).ProcessName
    if ($pn -match $Match) { $r = New-Object W+RECT; [void][W]::GetWindowRect($h,[ref]$r)
      [void]$list.Add([pscustomobject]@{H=$h;Proc=$pn;Title=$sb.ToString();L=$r.L;T=$r.T;R=$r.R;B=$r.B}) }
  }; $true }, [IntPtr]::Zero) | Out-Null
$list | Format-Table -AutoSize
if ($Front) { $w = $list | Where-Object { $_.Title -like "*$Front*" } | Select-Object -First 1
  if ($w) { [void][W]::ShowWindow($w.H,9); "front=" + [W]::SetForegroundWindow($w.H) } }
