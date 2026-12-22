# The same checks as smoke.sh, for Windows.
param([string]$Exe, [string]$Shots)
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force $Shots | Out-Null
if (Get-Command erl -ErrorAction SilentlyContinue) { throw "Erlang is installed here, so this proves nothing" }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct P { public int X, Y; }
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr w, ref P p);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr w, int[] r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr w);
  [DllImport("user32.dll")] public static extern void mouse_event(int f, int x, int y, int d, IntPtr e);
}
"@
function WaitFor($what, $test) {
  foreach ($i in 1..60) { if (& $test) { "ok: $what"; return }; Start-Sleep 1 }
  throw "FAILED: $what"
}
function Shot($name) {
  $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
  $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
  [System.Drawing.Graphics]::FromImage($bmp).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
  $bmp.Save((Join-Path (Resolve-Path $Shots) "$name.png"))
}
function Http($path) { (curl.exe -s -m 2 "http://127.0.0.1:4000$path") -join "`n" }

$app = Start-Process $Exe -PassThru
try {
  WaitFor "server answers" { (Http "/health") -eq "ok" }
  WaitFor "browser version is served" { (Http "/") -match "canvas" }
  WaitFor "game is connected" { Get-NetTCPConnection -RemotePort 4000 -State Established -OwningProcess $app.Id -ErrorAction SilentlyContinue }
  Start-Sleep 5
  Shot "title"
  $app.Refresh()
  $w = $app.MainWindowHandle; $r = New-Object int[] 4
  [Win]::SetForegroundWindow($w) | Out-Null
  [Win]::GetClientRect($w, $r) | Out-Null
  $p = New-Object Win+P; $p.X = $r[2] * 0.188; $p.Y = $r[3] * 0.448  # Quick play
  [Win]::ClientToScreen($w, [ref]$p) | Out-Null
  [System.Windows.Forms.Cursor]::Position = New-Object System.Drawing.Point $p.X, $p.Y
  Start-Sleep -Milliseconds 300; [Win]::mouse_event(2, 0, 0, 0, 0); Start-Sleep -Milliseconds 200; [Win]::mouse_event(4, 0, 0, 0, 0)
  Start-Sleep 5
  Shot "room"
  if ($app.HasExited) { throw "FAILED: the game exited early" }
  $t = Get-Date
  $app.CloseMainWindow() | Out-Null
  WaitFor "game quit" { $app.HasExited }
  "closing took $([int]((Get-Date) - $t).TotalMilliseconds) ms"
  WaitFor "server quit" { -not (Get-Process erl, beam.smp -ErrorAction SilentlyContinue) }
} finally {
  Shot "end"
  Get-Content "$env:LOCALAPPDATA\Mistlefoe\server.log" -ErrorAction SilentlyContinue | Tee-Object (Join-Path $Shots "server.log")
}
