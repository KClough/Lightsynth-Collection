# Sends key presses to neon.exe's window for tests: brings it to the front, then presses each key for -HoldMs.
# Refuses (sends nothing) unless the foreground window belongs to neon.exe, so keys can't land in another app.
# -Chord presses all the keys together (down in order, held, released together).
# Usage: send_keys.ps1 -Keys Tab,Right,Right,Up [-HoldMs 100] [-GapMs 250] [-Chord] [-Process neon_native]
param([string[]]$Keys, [int]$HoldMs = 100, [int]$GapMs = 250, [switch]$Chord, [string]$Process = "neon")

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class KeyInput {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint mapType);
}
"@
$codes = @{ Tab = 0x09; Return = 0x0D; Escape = 0x1B; Space = 0x20; Left = 0x25; Up = 0x26; Right = 0x27; Down = 0x28;
           F11 = 0x7A; F1 = 0x70 }
$p = Get-Process -Name $Process -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
[KeyInput]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
Start-Sleep -Milliseconds 300
function Send([string]$key, [bool]$down) {
  $vk = if ($codes.ContainsKey($key)) { $codes[$key] } else { [byte][char]$key.ToUpper() }
  $extended = if ($vk -ge 0x25 -and $vk -le 0x28) { 1 } else { 0 }  # KEYEVENTF_EXTENDEDKEY for the arrows
  $scan = [byte][KeyInput]::MapVirtualKey([uint32]$vk, 0)  # SDL reads scan codes: a real one, as a keyboard sends
  [KeyInput]::keybd_event([byte]$vk, $scan, $(if ($down) { $extended } else { $extended -bor 2 }), [UIntPtr]::Zero)
}
function NeonInFront {
  $fgPid = 0
  [KeyInput]::GetWindowThreadProcessId([KeyInput]::GetForegroundWindow(), [ref]$fgPid) | Out-Null
  return $fgPid -eq $p.Id
}
if ($Chord) {
  if (-not (NeonInFront)) { "neon is not in front - not sending"; return }
  foreach ($key in $Keys) { Send $key $true; Start-Sleep -Milliseconds 30 }
  Start-Sleep -Milliseconds $HoldMs
  foreach ($key in $Keys) { Send $key $false }
} else {
  foreach ($key in $Keys) {
    if (-not (NeonInFront)) { "neon is not in front - not sending $key"; return }
    Send $key $true
    Start-Sleep -Milliseconds $HoldMs
    Send $key $false
    Start-Sleep -Milliseconds $GapMs
  }
}
"sent $($Keys -join ',')"
