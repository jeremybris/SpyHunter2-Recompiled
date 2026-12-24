# Prints how loud the running game is, as Windows measures it: soundpeak.ps1 -At 12,34,50 [-Slot 1]
# each line is the highest level (0 to 1) in one second. Reads only; seconds count from this script's start.
param([string]$At = '12', [int]$Slot = 0)
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class Enumerator {}
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnum { int a(); [PreserveSig] int GetDefault(int flow, int role, out IDev d); }
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDev { [PreserveSig] int Activate(ref Guid id, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IMgr { int a(); int b(); [PreserveSig] int GetSessions(out IList l); }
[Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IList { [PreserveSig] int Count(out int n); [PreserveSig] int Get(int i, out ICtl c); }
[Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface ICtl { int a(); int b(); int c(); int d(); int e(); int f(); int g(); int h(); int i(); int j(); int k(); [PreserveSig] int Pid(out uint pid); }
[Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IMeter { [PreserveSig] int Peak(out float p); }
public static class Snd { public static float Peak(int pid) {
  IDev d; ((IEnum)(object)new Enumerator()).GetDefault(0, 1, out d); Guid g = typeof(IMgr).GUID; object o; d.Activate(ref g, 23, IntPtr.Zero, out o);
  IList l; ((IMgr)o).GetSessions(out l); int n; l.Count(out n); float best = -1;
  for (int i = 0; i < n; i++) { ICtl c; l.Get(i, out c); uint p; c.Pid(out p); if (p == pid) { float v; ((IMeter)(object)c).Peak(out v); best = Math.Max(best, v); } }
  return best; } }
'@
$start = Get-Date
foreach ($t in ($At -split ',' | ForEach-Object { [double]$_ })) {
    $w = $t - ((Get-Date) - $start).TotalSeconds; if ($w -gt 0) { Start-Sleep -Milliseconds ([int]($w * 1000)) }
    $game = Get-Process SpyHunter2 -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "*\sweep\$Slot\*" } | Select-Object -First 1
    if (-not $game) { "${t}s: the game is not running"; continue }
    $peak = -1.0; foreach ($i in 1..20) { $peak = [Math]::Max($peak, [Snd]::Peak($game.Id)); Start-Sleep -Milliseconds 50 }
    "${t}s: peak $([Math]::Round($peak, 4))"
}
