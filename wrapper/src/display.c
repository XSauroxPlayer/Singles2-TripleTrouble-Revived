/* The game's window: without a border over the whole monitor ([display] mode=borderless, default) or framed
   (mode=window). No display mode change; the cursor stays the game's. */
#include "port.h"
#include "log.h"
#include <stdlib.h>

DisplaySettings g_display;

static HWND g_wnd;
static WNDPROC g_wndproc;

static RECT monitor_rect(HWND w, BOOL work)
{
    char size[32], *x;
    if (g_test && GetEnvironmentVariableA("S2_SIZE", size, sizeof size) && (x = strchr(size, 'x')))
        return (RECT){ 0, 0, atoi(size), atoi(x + 1) };         /* tests: a monitor of any size */
    MONITORINFO mi = { sizeof mi };
    HMONITOR m = w ? MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    GetMonitorInfoA(m, &mi);
    return work ? mi.rcWork : mi.rcMonitor;
}

static BOOL borderless(void) { return g_display.mode == MODE_BORDERLESS; }

static DWORD window_style(void)
{
    return borderless() ? WS_POPUP : WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
}

/* The window's outer rectangle: the monitor, or a frame around width x height in the middle of the work area. */
static RECT window_rect(HWND w)
{
    if (borderless()) return monitor_rect(w, FALSE);
    RECT work = monitor_rect(w, TRUE), r = { 0, 0, g_display.width, g_display.height };
    AdjustWindowRectEx(&r, window_style(), FALSE, 0);
    int ow = r.right - r.left, oh = r.bottom - r.top;
    int x = work.left + max(0, (int)(work.right - work.left - ow) / 2), y = work.top + max(0, (int)(work.bottom - work.top - oh) / 2);
    SetRect(&r, x, y, x + ow, y + oh);
    return r;
}

BOOL display_active(void)
{
    return g_test || (g_wnd && GetForegroundWindow() == g_wnd);
}

static LRESULT CALLBACK wndproc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_WINDOWPOSCHANGING: {        /* the game moves its window to the monitor's corner: ours instead */
        WINDOWPOS *p = (WINDOWPOS *)lp;
        RECT r = window_rect(w);
        if (borderless()) {
            p->x = r.left;
            p->y = r.top;
            p->cx = r.right - r.left;
            p->cy = r.bottom - r.top;
            p->flags &= ~(SWP_NOMOVE | SWP_NOSIZE);
        } else if (!(p->flags & SWP_NOSIZE)) {     /* in a window: moves are the player's, sizes ours */
            p->cx = r.right - r.left;
            p->cy = r.bottom - r.top;
            if (!(p->flags & SWP_NOMOVE)) {
                p->x = r.left;
                p->y = r.top;
            }
        }
        break;
    }
    case WM_ERASEBKGND: {
        RECT c;
        GetClientRect(w, &c);
        FillRect((HDC)wp, &c, GetStockObject(BLACK_BRUSH));
        return 1;
    }
    case WM_DESTROY:
        log_line("display: the game's window is destroyed");
        g_wnd = NULL;
        break;
    }
    return CallWindowProcW(g_wndproc, w, msg, wp, lp);
}

/* The game is a Unicode program (Microsoft's layer for Windows 98 built in): not in its import table. */
static HWND WINAPI my_CreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h,
                                      HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    BOOL ours = !g_wnd && !parent;
    log_line("display: CreateWindowExW class %ls \"%ls\" style %08lx/%08lx at %d,%d %dx%d parent %p",
             HIWORD(cls) ? cls : L"(atom)", name ? name : L"", style, ex, x, y, w, h, parent);
    if (ours) {
        RECT r = window_rect(NULL);
        style = window_style();
        ex &= ~(WS_EX_TOPMOST | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE);
        x = r.left;
        y = r.top;
        w = r.right - r.left;
        h = r.bottom - r.top;
    }
    HWND hwnd = CreateWindowExW(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (ours && hwnd) {
        g_wnd = hwnd;
        g_wndproc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)wndproc);
        RECT c;
        GetClientRect(hwnd, &c);
        log_line("display: window %p %s, %dx%d at %d,%d, client %ldx%ld", hwnd, borderless() ? "borderless" : "framed",
                 w, h, x, y, c.right, c.bottom);
    }
    return hwnd;
}

/* The game puts a frame back on its window (FUN_007dd640): the style stays ours. */
static LONG WINAPI my_SetWindowLongW(HWND w, int index, LONG value)
{
    if (w == g_wnd && w && index == GWL_STYLE) value = (value & ~(WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_POPUP)) | window_style();
    if (w == g_wnd && w && index == GWL_EXSTYLE) value &= ~(WS_EX_TOPMOST | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE);
    return SetWindowLongW(w, index, value);
}

/* The layer looks its functions up in user32's export table at the first call: its pointers, set beforehand. */
void display_hook(void)
{
    void *create = my_CreateWindowExW, *style = my_SetWindowLongW;
    patch(0xb0b4b8, "\x6f\x61\x97\x00", (const char *)&create, 4, "CreateWindowExW");
    patch(0xb0b4c8, "\x94\x61\x97\x00", (const char *)&style, 4, "SetWindowLongW");
}

HWND display_window(void) { return g_wnd; }

/* [display] max_fps: a waitable high-resolution timer before each Present. */
void display_frame_limit(void)
{
    static LARGE_INTEGER freq, next;
    static HANDLE timer;
    if (g_display.max_fps <= 0) return;
    if (!freq.QuadPart) {
        QueryPerformanceFrequency(&freq);
        timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    }
    LONGLONG period = freq.QuadPart / g_display.max_fps;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!next.QuadPart || now.QuadPart - next.QuadPart > period * 4) next = now;
    LONGLONG wait = next.QuadPart - now.QuadPart;
    if (wait > 0) {
        if (timer) {
            LARGE_INTEGER due;
            due.QuadPart = -(wait * 10000000 / freq.QuadPart);
            SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE);
            WaitForSingleObject(timer, INFINITE);
        } else Sleep((DWORD)(wait * 1000 / freq.QuadPart));
    }
    next.QuadPart += period;
}

/* Settings, and the resolution. */
void display_init(void)
{
    char mode[32];
    GetPrivateProfileStringA("display", "mode", "borderless", mode, sizeof mode, g_ini);
    g_display.mode = !lstrcmpiA(mode, "window") ? MODE_WINDOW : MODE_BORDERLESS;
    g_display.vsync = ini_int("display", "vsync", 1);
    g_display.max_fps = ini_int("display", "max_fps", 60);
    g_display.anisotropy = ini_int("display", "anisotropy", 16);
    g_display.msaa = ini_int("display", "antialiasing", 0);

    RECT m = monitor_rect(NULL, FALSE), work = monitor_rect(NULL, TRUE);
    int mw = m.right - m.left, mh = m.bottom - m.top;
    int w = ini_int("display", "width", 0), h = ini_int("display", "height", 0);
    if (borderless()) {
        w = mw;
        h = mh;
    } else if (w < 640 || h < 480) {
        w = (work.right - work.left) * 5 / 6;
        h = (work.bottom - work.top) * 5 / 6;
    }
    if (!borderless()) {                /* never larger than what the taskbar leaves free */
        RECT f = { 0 };
        AdjustWindowRectEx(&f, window_style(), FALSE, 0);
        w = min(w, work.right - work.left - (f.right - f.left));
        h = min(h, work.bottom - work.top - (f.bottom - f.top));
    }
    g_display.width = w & ~1;
    g_display.height = h & ~1;
    log_line("display: monitor %dx%d, mode %s, resolution %dx%d, vsync %d, max_fps %d, anisotropy %d, antialiasing %d",
             mw, mh, borderless() ? "borderless" : "window", g_display.width, g_display.height, g_display.vsync,
             g_display.max_fps, g_display.anisotropy, g_display.msaa);
}
