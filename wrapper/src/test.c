/* Test runs on a hidden desktop, on a PC someone is using (tools/run_test.ps1).

   S2_NOSOUND=1: no sound card. DirectSoundCreate8 finds no driver, DirectShow (the films) gives no filter graph, and
   Windows' own sounds are not played.
   S2_TEST=1: the mouse and the keyboard are the messages the test posts, never the real ones, which the game must not
   move, confine or read; no window is brought to the front; message boxes are logged and answered. */
#include "port.h"
#include "log.h"
#include <objbase.h>
#include <mmsystem.h>
#include <dsound.h>

BOOL g_test;
BOOL g_nosound;
static BYTE g_keys[256];
static DWORD g_mouse;           /* the last posted mouse position, on the screen */

/* ---- no sound ---- */


static HRESULT WINAPI no_DirectSoundCreate8(LPCGUID guid, void **out, IUnknown *outer)
{
    log_line("test: DirectSoundCreate8: no sound card");
    if (out) *out = NULL;
    return DSERR_NODRIVER;
}

static BOOL WINAPI no_MessageBeep(UINT type) { return TRUE; }
static BOOL WINAPI no_Beep(DWORD f, DWORD ms) { return TRUE; }
static BOOL WINAPI no_PlaySoundA(LPCSTR s, HMODULE m, DWORD f) { return TRUE; }

/* ---- the mouse, the keyboard and the windows ---- */

static BOOL WINAPI test_PeekMessageA(LPMSG m, HWND w, UINT lo, UINT hi, UINT flags)
{
    if (!PeekMessageA(m, w, lo, hi, flags)) return FALSE;
    if (m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) g_keys[m->wParam & 255] = 1;
    if (m->message == WM_KEYUP || m->message == WM_SYSKEYUP) g_keys[m->wParam & 255] = 0;
    if (m->message >= WM_MOUSEFIRST && m->message < WM_MOUSEWHEEL && m->hwnd) {
        POINT p = { (short)LOWORD(m->lParam), (short)HIWORD(m->lParam) };
        ClientToScreen(m->hwnd, &p);
        g_mouse = MAKELONG(p.x, p.y);
    }
    return TRUE;
}

static DWORD WINAPI test_GetMessagePos(void) { return g_mouse; }
static SHORT WINAPI test_GetKeyState(int vk) { return vk >= 0 && vk < 256 && g_keys[vk] ? (SHORT)0x8000 : 0; }
static BOOL WINAPI test_GetCursorPos(LPPOINT p)
{
    p->x = (short)LOWORD(g_mouse);
    p->y = (short)HIWORD(g_mouse);
    return TRUE;
}
static BOOL WINAPI no_SetCursorPos(int x, int y) { log_once("test: SetCursorPos blocked"); return TRUE; }
static BOOL WINAPI no_ClipCursor(const RECT *r) { log_once("test: ClipCursor blocked"); return TRUE; }
static HWND WINAPI no_SetCapture(HWND w) { return NULL; }
static BOOL WINAPI no_TrackMouseEvent(LPTRACKMOUSEEVENT t) { return TRUE; }    /* the real mouse is elsewhere */
static BOOL WINAPI no_SetForegroundWindow(HWND w) { return TRUE; }
static LONG WINAPI no_ChangeDisplaySettingsA(DEVMODEA *m, DWORD f) { log_line("test: ChangeDisplaySettingsA blocked"); return DISP_CHANGE_FAILED; }

static int WINAPI test_MessageBoxA(HWND w, LPCSTR text, LPCSTR caption, UINT type)
{
    log_line("test: message box \"%s\": \"%s\" (type %x, answered OK/Yes)", caption ? caption : "", text ? text : "", type);
    return (type & 0xf) == MB_YESNO || (type & 0xf) == MB_YESNOCANCEL ? IDYES : IDOK;
}

static HINSTANCE WINAPI no_ShellExecuteA(HWND w, LPCSTR op, LPCSTR file, LPCSTR args, LPCSTR dir, int show)
{
    log_line("test: ShellExecuteA %s blocked", file ? file : "");
    return (HINSTANCE)33;
}
static BOOL WINAPI no_CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES a, LPSECURITY_ATTRIBUTES b, BOOL inh,
                                     DWORD fl, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    log_line("test: CreateProcessA %s %s blocked", app ? app : "", cmd ? cmd : "");
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

void test_hook(HMODULE mod)
{
    if (g_nosound) {
        hook_iat(mod, "dsound.dll", "#11", no_DirectSoundCreate8, NULL);
        hook_iat(mod, "dsound.dll", "DirectSoundCreate8", no_DirectSoundCreate8, NULL);
        hook_iat(mod, "user32.dll", "MessageBeep", no_MessageBeep, NULL);
        hook_iat(mod, "kernel32.dll", "Beep", no_Beep, NULL);
        hook_iat(mod, "winmm.dll", "PlaySoundA", no_PlaySoundA, NULL);
    }
    if (!g_test) return;
    hook_iat(mod, "user32.dll", "PeekMessageA", test_PeekMessageA, NULL);
    hook_iat(mod, "user32.dll", "GetMessagePos", test_GetMessagePos, NULL);
    hook_iat(mod, "user32.dll", "GetKeyState", test_GetKeyState, NULL);
    hook_iat(mod, "user32.dll", "GetAsyncKeyState", test_GetKeyState, NULL);
    hook_iat(mod, "user32.dll", "GetCursorPos", test_GetCursorPos, NULL);
    hook_iat(mod, "user32.dll", "SetCursorPos", no_SetCursorPos, NULL);
    hook_iat(mod, "user32.dll", "ClipCursor", no_ClipCursor, NULL);
    hook_iat(mod, "user32.dll", "SetCapture", no_SetCapture, NULL);
    hook_iat(mod, "user32.dll", "TrackMouseEvent", no_TrackMouseEvent, NULL);
    hook_iat(mod, "user32.dll", "SetForegroundWindow", no_SetForegroundWindow, NULL);
    hook_iat(mod, "user32.dll", "ChangeDisplaySettingsA", no_ChangeDisplaySettingsA, NULL);
    hook_iat(mod, "user32.dll", "MessageBoxA", test_MessageBoxA, NULL);
    hook_iat(mod, "shell32.dll", "ShellExecuteA", no_ShellExecuteA, NULL);
    hook_iat(mod, "kernel32.dll", "CreateProcessA", no_CreateProcessA, NULL);
}

void test_init(void)
{
    g_test = env_on("S2_TEST");
    g_nosound = env_on("S2_NOSOUND");
    if (g_test || g_nosound) log_line("test: hidden run %d, no sound %d", g_test, g_nosound);
}
