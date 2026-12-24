# Saves the port's window as shown, bars included (capture.ps1 saves the game's own image). usage: winshot.ps1 <out.png>
param([string]$To = 'analysis\window.png')
Add-Type -AssemblyName System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public class WinShot{[StructLayout(LayoutKind.Sequential)]public struct R{public int l,t,r,b;}[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();[DllImport("user32.dll")]public static extern bool GetClientRect(IntPtr h,out R r);[DllImport("user32.dll")]public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint f);}'
[void][WinShot]::SetProcessDPIAware()
$p = Get-Process SpyHunter2 -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
$r = New-Object WinShot+R; [void][WinShot]::GetClientRect($p.MainWindowHandle, [ref]$r)
$b = New-Object System.Drawing.Bitmap $r.r, $r.b; $g = [System.Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc()
[void][WinShot]::PrintWindow($p.MainWindowHandle, $dc, 3); $g.ReleaseHdc($dc); $b.Save((Join-Path (Get-Location) $To)); "$($r.r)x$($r.b)"
