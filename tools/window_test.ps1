# 試験用のゲームのウィンドウを、外から操作する(大きさの変更、最小化と復帰、背面と前面、全画面との往復)。
# 使い方: window_test.ps1 -GameDir <試験用のゲームのフォルダ> [-FullScreen] [-Cursor] [-AltTab]
# -Cursor は、LockCursor=true のときに、カーソルが固定され、解かれるかを調べる(1〜2 秒の間、カーソルがゲームのウィンドウに閉じ込められる)。
# -AltTab は、ゲームを前面に出し、元のウィンドウへ戻すことを 3 回くり返す(キーは送らない。その間、ほかの作業のウィンドウが数秒だけ背面になる)。
# そのフォルダの SkyrimSE.exe だけを操作する。各操作の後に、応答しているかを調べる。
param([Parameter(Mandatory)][string]$GameDir, [switch]$FullScreen, [switch]$Cursor, [switch]$AltTab)
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int hh, uint f);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool PostMessageA(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern IntPtr SendMessageTimeoutA(IntPtr h, uint m, IntPtr w, IntPtr l, uint f, uint t, out IntPtr r);
  [DllImport("user32.dll")] public static extern bool GetClipCursor(out R r);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool ClipCursor(IntPtr r);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr p);
  [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint a, uint b, bool on);
  [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
  // 今の前面のウィンドウの入力に一時的につなぎ、前面を移す。
  public static bool Front(IntPtr h, bool force) {
    uint me = GetCurrentThreadId(), other = GetWindowThreadProcessId(GetForegroundWindow(), IntPtr.Zero);
    if (IsIconic(h)) ShowWindow(h, 9);
    AttachThreadInput(me, other, true); SetForegroundWindow(h); AttachThreadInput(me, other, false);
    System.Threading.Thread.Sleep(700);
    if (force && GetForegroundWindow() != h) { ShowWindow(h, 6); ShowWindow(h, 9); System.Threading.Thread.Sleep(700); }  // 断られたら、最小化から戻す
    return GetForegroundWindow() == h;
  }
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
if ($AltTab) {
  $before = [W]::GetForegroundWindow()
  foreach ($n in 1..3) {
    $in = [W]::Front($h, $true); $c = New-Object W+R; $null = [W]::GetClipCursor([ref]$c)
    Step "alt+tab in $n"
    $null = [W]::Front($before, $false); $out = [W]::GetForegroundWindow() -ne $h; $f = New-Object W+R; $null = [W]::GetClipCursor([ref]$f)
    Step "alt+tab out $n"
    "  front=$in clip=$($c.l),$($c.t),$($c.r),$($c.b) / back=$out clip=$($f.l),$($f.t),$($f.r),$($f.b) minimized=$([W]::IsIconic($h))"
    if (-not $in) { '  NOT RUN: Windows did not allow the switch' }
  }
}
if ($Cursor) {
  # 固定と解除のメッセージを直接送る(ウィンドウを前に出さずに調べる)。
  function Clip { $c = New-Object W+R; $null = [W]::GetClipCursor([ref]$c); "$($c.l),$($c.t),$($c.r),$($c.b)" }
  $w = New-Object W+R; $free = Clip
  $null = [W]::PostMessageA($h, 7, 0, 0); Start-Sleep -Milliseconds 300; $locked = Clip      # WM_SETFOCUS
  $null = [W]::GetWindowRect($h, [ref]$w)
  $null = [W]::PostMessageA($h, 8, 0, 0); Start-Sleep -Milliseconds 300; $released = Clip    # WM_KILLFOCUS
  "cursor free=$free window=$($w.l),$($w.t),$($w.r),$($w.b) locked=$locked released=$released"
  if ($released -ne $free) { $bad++; $null = [W]::ClipCursor([IntPtr]::Zero) }
}
"bad=$bad"; exit $bad
