[CmdletBinding()]
param([Parameter(Mandatory)][string]$Executable, [switch]$GracefulOnly)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ([IO.Path]::GetFileName($Executable) -ine 'WHAT.exe') {
    throw 'Specify the WHAT.exe that needs to be rebuilt.'
}
if ($GracefulOnly -and !(Test-Path -LiteralPath $Executable -PathType Leaf)) { return }
$targetPath = (Resolve-Path -LiteralPath $Executable).Path

function Initialize-WhatBuildShutdown {
    if ('WhatBuildShutdown' -as [type]) { return }
    Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class WhatBuildShutdown {
    private delegate bool WindowCallback(IntPtr window, IntPtr parameter);
    [DllImport("user32.dll")] private static extern bool EnumWindows(WindowCallback callback, IntPtr parameter);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern IntPtr GetProp(IntPtr window, string name);
    [DllImport("user32.dll")] private static extern bool PostThreadMessage(uint thread, uint message, UIntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr window, uint message, UIntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern uint RegisterWindowMessage(string message);

    public static bool RequestQuit(uint processId) {
        bool requested = false;
        EnumWindows((window, parameter) => {
            uint owner;
            uint thread = GetWindowThreadProcessId(window, out owner);
            if (owner == processId && GetProp(window, "WHAT.MainWindow") != IntPtr.Zero) {
                // Prefer the same explicit shutdown request as Setup. Older
                // builds retain their bounded WM_QUIT/termination fallback.
                requested = GetProp(window, "WHAT.InstallerQuit") != IntPtr.Zero
                    ? PostMessage(window, RegisterWindowMessage("WHAT.QuitForInstaller.1"), UIntPtr.Zero, IntPtr.Zero)
                    : PostThreadMessage(thread, 0x0012, UIntPtr.Zero, IntPtr.Zero);
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return requested;
    }
}
'@
}

foreach ($appProcess in @(Get-Process -Name WHAT -ErrorAction SilentlyContinue)) {
    try {
        # Match the complete executable path, including when several builds exist.
        if ($appProcess.Path -ine $targetPath) { continue }
        $null = $appProcess.Handle
        if ($appProcess.HasExited) { continue }
        Initialize-WhatBuildShutdown
        Write-Output "Closing WHAT process $($appProcess.Id): $targetPath"
        # A copy launched just before the build may still be creating its window.
        $timer = [Diagnostics.Stopwatch]::StartNew()
        do {
            if ([WhatBuildShutdown]::RequestQuit($appProcess.Id)) {
                $remaining = [int][Math]::Max(0, 15000 - $timer.ElapsedMilliseconds)
                $null = $appProcess.WaitForExit($remaining)
                break
            }
        } while (!$appProcess.WaitForExit(100) -and $timer.ElapsedMilliseconds -lt 15000)
        if (!$appProcess.HasExited) {
            if ($GracefulOnly) {
                throw "WHAT did not close in time. Quit $targetPath and rebuild."
            }
            Write-Warning 'WHAT did not finish shutting down; stopping this build process.'
            $appProcess.Kill()
            if (!$appProcess.WaitForExit(5000)) { throw 'WHAT is still running.' }
        }
    } finally {
        $appProcess.Dispose()
    }
}
