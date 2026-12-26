# 試験用のゲームのウィンドウを、外から操作する(大きさの変更、最小化と復帰、背面と前面、全画面との往復)。
# 使い方: window_test.ps1 -GameDir <試験用のゲームのフォルダ> [-FullScreen]
# そのフォルダの SkyrimSE.exe だけを操作する。各操作の後に、応答しているかを調べる。
param([Parameter(Mandatory)][string]$GameDir, [switch]$FullScreen)
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int hh, uint f);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool PostMessageA(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeoutA(IntPtr h, uint m, IntPtr w, IntPtr l, uint f, uint t, out IntPtr r);
  public struct R { public int l, t, r, b; }
}
'@
$game = Get-CimInstance Win32_Process -Filter "Name='SkyrimSE.exe'" | Where-Object { $_.ExecutablePath -like "$GameDir\*" } | Select-Object -First 1
if (-not $game) { 'no test game'; exit 1 }
$p = Get-Process -Id $game.ProcessId; $h = $p.MainWindowHandle; $bad = 0
function Step($name) {
  Start-Sleep -Milliseconds 1500
  $r = New-Object W+R; $null = [W]::GetClientRect($h, [ref]$r); $x = [IntPtr]::Zero
  $ok = [W]::SendMessageTimeoutA($h, 0, 0, 0, 2, 3000, [ref]$x) -ne [IntPtr]::Zero
  $p.Refresh(); if (-not $ok -or $p.HasExited) { $script:bad++ }
  "{0,-22} client {1}x{2} responding={3} exited={4}" -f $name, $r.r, $r.b, $ok, $p.HasExited
}
Step 'start'
foreach ($s in @(1296,759), @(1616,939), @(1936,1119)) { $null = [W]::SetWindowPos($h, 0, 0, 0, $s[0], $s[1], 0x14); Step "resize $($s[0])x$($s[1])" }
$null = [W]::ShowWindow($h, 6); Step 'minimize'
$null = [W]::ShowWindow($h, 9); Step 'restore'
if ($FullScreen) { foreach ($n in 'to full screen', 'back to window') { $null = [W]::PostMessageA($h, 0x104, [IntPtr]13, [IntPtr]0x201C0001); Start-Sleep 2; Step $n } }
"bad=$bad"; exit $bad
