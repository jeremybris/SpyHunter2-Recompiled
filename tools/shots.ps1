# Runs the port and saves its window as shown at times after launch (capture.ps1 saves the game's own image).
# usage: powershell -File tools\shots.ps1 -Name x -Script analysis\in.txt -At 6,14    saves analysis\x-w<s>.png
param([string]$Name, [string]$Script, [string]$At)
$root = Split-Path $PSScriptRoot; Set-Location $root; $out = "$root\out\build\release"
if (Get-Process SpyHunter2 -EA SilentlyContinue) { 'The game is already running: close it first.'; exit 1 }
Add-Type -AssemblyName System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public class S{[StructLayout(LayoutKind.Sequential)]public struct R{public int l,t,r,b;}[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();[DllImport("user32.dll")]public static extern bool GetClientRect(IntPtr h,out R r);[DllImport("user32.dll")]public static extern bool PrintWindow(IntPtr h,IntPtr d,uint f);}'
[void][S]::SetProcessDPIAware()
$env:XBE_VERBOSE = '1'; $env:SPY_INPUT_SCRIPT = (Resolve-Path $Script).Path
$env:SPY_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds(); $s = Get-Date
$p = Start-Process "$out\SpyHunter2.exe" -WorkingDirectory $out -PassThru
foreach ($t in $At -split ',') {
    $w = [double]$t - ((Get-Date) - $s).TotalSeconds; if ($w -gt 0) { Start-Sleep -m ([int]($w * 1000)) }
    $g = Get-Process -Id $p.Id -EA SilentlyContinue; if (!$g) { 'the game has ended'; break }
    $r = New-Object S+R; [void][S]::GetClientRect($g.MainWindowHandle, [ref]$r)
    $b = New-Object Drawing.Bitmap $r.r, $r.b; $c = [Drawing.Graphics]::FromImage($b); $d = $c.GetHdc()
    [void][S]::PrintWindow($g.MainWindowHandle, $d, 3); $c.ReleaseHdc($d); $b.Save("$root\analysis\$Name-w$t.png")
    "$t s: at $([math]::Round(((Get-Date) - $s).TotalSeconds, 1)) s"
}
if (!$p.HasExited) { Stop-Process -Id $p.Id; [void]$p.WaitForExit(8000) }
