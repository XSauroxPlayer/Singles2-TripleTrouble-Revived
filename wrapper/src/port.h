#pragma once
#include <windows.h>

/* Folders and files, without a trailing backslash. */
extern char g_game[MAX_PATH];       /* the game folder (Singles2.exe) */
extern char g_ini[MAX_PATH];        /* <game>\\Singles2Revived.ini: the port's settings */

/* Replaces mod's import of dll!fn ("#11": by number); FALSE if mod does not import it. */
BOOL hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig);
int ini_int(const char *section, const char *key, int def);
/* Replaces len bytes at va when they are `old`; points the call at va (to `from`) to `to`. */
BOOL patch(DWORD va, const void *old, const void *new_bytes, SIZE_T len, const char *what);
void patch_call(DWORD va, DWORD from, void *to, const char *what);
/* The chosen language's own file for one of the game folder (written to out, MAX_PATH), or name itself. */
LPCWSTR language_file(LPCWSTR name, WCHAR *out);
BOOL env_on(const char *name);      /* an environment variable set to something other than 0 */

/* display.c: the game's window */
enum { MODE_BORDERLESS, MODE_WINDOW };
typedef struct {
    int mode, vsync, max_fps, anisotropy, msaa;
    int width, height;                  /* the game's resolution (its window's client area) */
} DisplaySettings;
extern DisplaySettings g_display;
void display_init(void);            /* settings and the resolution */
void display_hook(void);            /* the game's window: CreateWindowExW */
HWND display_window(void);          /* the game's main window, once made */
void display_frame_limit(void);     /* [display] max_fps: called before each Present */
BOOL display_active(void);          /* the game's window is the foreground window (tests: always) */

void film_hook(HMODULE exe);        /* film.c: the DirectShow films */
void *d3d9_wrap(void *d3d9);        /* d3d9.c: hooks on the game's IDirect3D9 and its device */
void frames_capture(void *dev9, void *surface9);   /* frames.c: S2_FRAMES */

/* test.c: runs on a hidden desktop (tools/deskrun.c sets S2_NOSOUND=1; tools/run_test.ps1 sets S2_TEST=1) */
extern BOOL g_test, g_nosound;
void test_init(void);
void test_hook(HMODULE mod);

void watchdog_init(void);           /* watchdog.c: S2_WATCHDOG, where the main thread hangs, every exception */
void watchdog_frame(void);
void profile_init(void);            /* profile.c: S2_PROFILE, where the main thread spends its time */
