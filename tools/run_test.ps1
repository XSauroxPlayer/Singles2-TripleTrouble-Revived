# Runs the game contained (tools/deskrun.c: hidden desktop, low integrity, job object, no sound) and checks
# afterwards that Windows was not changed (tools/check_clean.py). Nothing appears on the user's screen; mouse and
# keyboard are untouched. Our DLL writes the frames the game drew to <game>\shots (every -FramesEvery seconds); the
# log is <game>\Singles2Revived.log.
# Usage: powershell -File tools/run_test.ps1 [-Game work\game] [-Seconds 30] [-FramesEvery 3] [-LogLevel 2]
#        [-Actions "10:lclickat <class> 320 240;12:key <class> 27"] [-WinShots 0] [-Watchdog] [-Stats]
param([string]$Game = "work\game", [int]$Seconds = 30, [double]$FramesEvery = 3, [int]$LogLevel = 2,
      [string]$Actions = "", [int]$WinShots = 0, [switch]$Debug, [switch]$Watchdog, [switch]$Stats)

if (Get-Process Singles2 -ErrorAction SilentlyContinue) { Write-Error "a Singles2 is running already: only one at a time"; exit 1 }
$root = Split-Path -Parent $PSScriptRoot
$work = Join-Path $root "work"
$dir = (Resolve-Path (Join-Path $root $Game)).Path
if (-not $dir.StartsWith($work + "\", [StringComparison]::OrdinalIgnoreCase)) { Write-Error "the game must be in $work"; exit 1 }
$deskrun = Join-Path $root "wrapper\build\Release\deskrun.exe"
$out = Join-Path $root "scratch\winshots"
New-Item -ItemType Directory -Force $out | Out-Null

Remove-Item (Join-Path $dir "shots") -Recurse -ErrorAction SilentlyContinue
Remove-Item (Join-Path $dir "Singles2Revived.log") -ErrorAction SilentlyContinue
Remove-Item (Join-Path $out "win_*.bmp") -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force (Join-Path $dir "shots") | Out-Null
$env:S2_TEST = "1"
$env:S2_NOSOUND = "1"
$env:S2_LOG_LEVEL = $LogLevel
$env:S2_FRAMES = $FramesEvery.ToString([Globalization.CultureInfo]::InvariantCulture)
$env:S2_FRAMES_DIR = Join-Path $dir "shots"
$env:S2_WATCHDOG = if ($Watchdog) { "1" } else { "" }
$env:S2_DRAWSTATS = if ($Stats) { "1" } else { "" }
$env:DESKRUN_WINDOW = ""
$env:DESKRUN_ACTIONS = $Actions
$env:DESKRUN_DESKTOP = ""
$env:DESKRUN_DEBUG = if ($Debug) { "1" } else { "" }
$env:DESKRUN_DIR = $dir
icacls $dir /setintegritylevel "(OI)(CI)low" | Out-Null
python -I (Join-Path $PSScriptRoot "check_clean.py") mark | Out-Null
# the area the real mouse may move in is one for the whole session, hidden desktop or not. The wrapper blocks the game's
# requests in a test; here the area is only watched, never set: the user's own programs may confine the mouse too
Add-Type -TypeDefinition @'
using System; using System.Diagnostics; using System.Runtime.InteropServices; using System.Threading;
public struct ClipRect { public int L, T, R, B; }
public static class MouseGuard {
    [DllImport("user32.dll")] static extern bool GetClipCursor(out ClipRect r);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint pid);
    static ClipRect was; static volatile bool stop; static Thread t; public static int Changes; public static string Last = "";
    static void Check() {
        ClipRect r;
        if (!GetClipCursor(out r) || (r.L == was.L && r.T == was.T && r.R == was.R && r.B == was.B)) return;
        was = r; Changes++;
        uint pid; string name = "?";
        GetWindowThreadProcessId(GetForegroundWindow(), out pid);
        try { name = Process.GetProcessById((int)pid).ProcessName; } catch (Exception) { }
        Last = r.L + "," + r.T + "-" + r.R + "," + r.B + " with " + name + " in front";
    }
    public static void Start() {
        GetClipCursor(out was);
        t = new Thread(() => { while (!stop) { Check(); Thread.Sleep(20); } }); t.IsBackground = true; t.Start();
    }
    public static void Stop() { stop = true; t.Join(); Check(); }
}
'@
[MouseGuard]::Start()
& $deskrun $Seconds $WinShots $out (Join-Path $dir "Singles2.exe")
$code = $LASTEXITCODE
[MouseGuard]::Stop()
"exit code $code"
"--- area of the real mouse changed during the test: $([MouseGuard]::Changes) times $([MouseGuard]::Last)"
"--- Singles2Revived.log"
Get-Content (Join-Path $dir "Singles2Revived.log") -Tail 60 -ErrorAction SilentlyContinue
"--- shots: " + (Get-ChildItem (Join-Path $dir "shots") -ErrorAction SilentlyContinue | Measure-Object).Count
"--- Windows untouched?"
python -I (Join-Path $PSScriptRoot "check_clean.py") check
