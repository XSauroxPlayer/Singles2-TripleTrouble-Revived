/* Singles 2 - Triple Trouble Revived: the port's d3d9.dll.

   Singles2.exe 1.4 (RotoBee 2006, Direct3D 9) imports d3d9.dll, so Windows loads this DLL from the game folder before
   the game's code runs. It hands the game Windows' own Direct3D 9 with hooks on its device (d3d9.c), gives it a
   window of the monitor's size without a border instead of a display mode change (display.c) and, in test runs only,
   keeps it silent and away from the user's mouse (test.c). Nothing is written outside the game folder. */
#include "port.h"
#include "log.h"
#include <math.h>
#include <shlwapi.h>
#include <psapi.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <stdio.h>
#include <intrin.h>

char g_game[MAX_PATH];
char g_ini[MAX_PATH];

int ini_int(const char *section, const char *key, int def)
{
    return GetPrivateProfileIntA(section, key, def, g_ini);
}

BOOL env_on(const char *name)
{
    char v[8];
    return GetEnvironmentVariableA(name, v, sizeof v) && v[0] && v[0] != '0';
}

BOOL hook_iat(HMODULE mod, const char *dll, const char *fn, void *repl, void **orig)
{
    BYTE *base = (BYTE *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return FALSE;
    BOOL done = FALSE;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, dll)) continue;
        /* the unpacked exe's import table has no name list of its own: its FirstThunk was filled from the names */
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        if (!d->OriginalFirstThunk) {
            /* bound already: find the function by its address */
            HMODULE m = GetModuleHandleA(dll);
            FARPROC f = m ? GetProcAddress(m, fn) : NULL;
            for (; f && addrs->u1.Function; addrs++) {
                if (addrs->u1.Function != (ULONG_PTR)f) continue;
                DWORD old;
                VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
                if (orig && !done) *orig = (void *)addrs->u1.Function;
                addrs->u1.Function = (ULONG_PTR)repl;
                VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
                done = TRUE;
            }
            continue;
        }
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {     /* fn "#11": an import by number */
                if (fn[0] != '#' || IMAGE_ORDINAL(names->u1.Ordinal) != (WORD)atoi(fn + 1)) continue;
            } else {
                IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
                if (lstrcmpA((char *)ibn->Name, fn)) continue;
            }
            DWORD old;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (orig && !done) *orig = (void *)addrs->u1.Function;
            addrs->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            done = TRUE;
        }
    }
    return done;
}

/* ---- d3d9.dll ---- */

static HMODULE g_sys_d3d9;

static FARPROC sys_d3d9(const char *name)
{
    if (!g_sys_d3d9) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, MAX_PATH);
        lstrcatA(path, "\\d3d9.dll");
        g_sys_d3d9 = LoadLibraryA(path);
        if (!g_sys_d3d9) log_line("cannot load %s", path);
    }
    return g_sys_d3d9 ? GetProcAddress(g_sys_d3d9, name) : NULL;
}

HRESULT WINAPI Direct3DCreate9Ex(UINT sdk, void **out);

void *WINAPI Direct3DCreate9(UINT sdk)
{
    void *(WINAPI *f)(UINT) = (void *)sys_d3d9("Direct3DCreate9");
    void *d3d = NULL;
    if (g_test) Direct3DCreate9Ex(sdk, &d3d);       /* the only kind with a device on a hidden desktop (d3d9.c) */
    else if (f) d3d = f(sdk);
    /* Windows' film renderer comes here too: its object is not the game's, and is gone when the film ends. The game's
       call comes from the exe or, the first time a copy of the game runs, through Windows' apphelp.dll; it is the first
       one of all, before any film. */
    static BOOL called;
    HMODULE caller = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       _ReturnAddress(), &caller);
    BOOL game = caller == GetModuleHandleA(NULL) || (!called && caller && caller == GetModuleHandleA("apphelp.dll"));
    called = TRUE;
    log_line("Direct3DCreate9(%u) = %p%s", sdk, d3d,
             !game ? ", not for the game" : caller == GetModuleHandleA(NULL) ? "" : ", through apphelp.dll");
    return d3d && game ? d3d9_wrap(d3d) : d3d;
}

HRESULT WINAPI Direct3DCreate9Ex(UINT sdk, void **out)
{
    HRESULT (WINAPI *f)(UINT, void **) = (void *)sys_d3d9("Direct3DCreate9Ex");
    return f ? f(sdk, out) : E_NOTIMPL;
}

/* D3DPERF_*: PIX markers, for Windows' own */
int WINAPI D3DPERF_BeginEvent(DWORD col, LPCWSTR name)
{
    int (WINAPI *f)(DWORD, LPCWSTR) = (void *)sys_d3d9("D3DPERF_BeginEvent");
    return f ? f(col, name) : -1;
}
int WINAPI D3DPERF_EndEvent(void)
{
    int (WINAPI *f)(void) = (void *)sys_d3d9("D3DPERF_EndEvent");
    return f ? f() : -1;
}
DWORD WINAPI D3DPERF_GetStatus(void)
{
    DWORD (WINAPI *f)(void) = (void *)sys_d3d9("D3DPERF_GetStatus");
    return f ? f() : 0;
}
BOOL WINAPI D3DPERF_QueryRepeatFrame(void)
{
    BOOL (WINAPI *f)(void) = (void *)sys_d3d9("D3DPERF_QueryRepeatFrame");
    return f ? f() : FALSE;
}
void WINAPI D3DPERF_SetMarker(DWORD col, LPCWSTR name)
{
    void (WINAPI *f)(DWORD, LPCWSTR) = (void *)sys_d3d9("D3DPERF_SetMarker");
    if (f) f(col, name);
}
void WINAPI D3DPERF_SetOptions(DWORD options)
{
    void (WINAPI *f)(DWORD) = (void *)sys_d3d9("D3DPERF_SetOptions");
    if (f) f(options);
}
void WINAPI D3DPERF_SetRegion(DWORD col, LPCWSTR name)
{
    void (WINAPI *f)(DWORD, LPCWSTR) = (void *)sys_d3d9("D3DPERF_SetRegion");
    if (f) f(col, name);
}

/* ---- files and languages ---- */

/* [game] language: the texts exist in six languages, the narrator's voice and the films in Italian and English only.
   The game folder is the Italian one; Lang\<language> holds the files that take the place of its own, and Lang\English
   those of the other languages too. */
static const struct { const char *name; LANGID primary; } LANGUAGES[] = {
    { "Italian", LANG_ITALIAN }, { "English", LANG_ENGLISH }, { "French", LANG_FRENCH }, { "German", LANG_GERMAN },
    { "Spanish", LANG_SPANISH }, { "Hungarian", LANG_HUNGARIAN },
};
static int g_language;

/* On exit the game saves its settings in Config\user.cfg, the dictionary's name too, and prefers that to
   Config\gameLang.cfg at the next start: a language chosen since then goes in there. */
static void user_language(const char *lang)
{
    char path[MAX_PATH], part[MAX_PATH];
    snprintf(path, sizeof path, "%s\\Config\\user.cfg", g_game);
    snprintf(part, sizeof part, "%s.new", path);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    char *t = len > 0 && len < 1 << 20 ? malloc(len + 1) : NULL;
    size_t n = t ? fread(t, 1, len, f) : 0;
    fclose(f);
    if (!t || n != (size_t)len) { free(t); return; }
    t[n] = 0;
    char *sec = strstr(t, "\nTranslator"), *end = sec ? strchr(sec, '}') : NULL, name[64];
    snprintf(name, sizeof name, "= lang%s.cfg", lang);
    char *now = sec ? strstr(sec, name) : NULL;
    if (end && !(now && now < end) && (f = fopen(part, "wb"))) {
        BOOL ok = fwrite(t, 1, sec - t, f) == (size_t)(sec - t);
        ok &= fprintf(f, "\nTranslator\r\n{\r\n\tdictionary = lang%s.cfg\r\n\tmissing = lang%sMissingWords.cfg\r\n"
                         "\tsearchPaths = searchPaths.cfg\r\n%s", lang, lang, end) > 0;
        ok &= !fclose(f);
        ok = ok && MoveFileExA(part, path, MOVEFILE_REPLACE_EXISTING);
        log_line("language: Config\\user.cfg %s", ok ? "changed to it" : "not changed");
    }
    free(t);
}

static void language_init(void)
{
    char v[32];
    GetPrivateProfileStringA("game", "language", "auto", v, sizeof v, g_ini);
    int by_name = -1, by_windows = 1;                       /* auto: Windows' language, else English */
    for (int i = 0; i < ARRAYSIZE(LANGUAGES); i++) {
        if (!lstrcmpiA(v, LANGUAGES[i].name)) by_name = i;
        if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANGUAGES[i].primary) by_windows = i;
    }
    g_language = by_name >= 0 ? by_name : by_windows;
    log_line("language: %s (%s)", LANGUAGES[g_language].name, v);
    user_language(LANGUAGES[g_language].name);
}

/* The language's own file for one of the game folder, or name itself. */
LPCWSTR language_file(LPCWSTR name, WCHAR *out)
{
    WCHAR full[MAX_PATH], game[MAX_PATH];
    if (!g_language) return name;
    DWORD len = GetFullPathNameW(name[0] == L'\\' && name[1] == L'\\' && name[2] == L'?' ? name + 4 : name, MAX_PATH, full, NULL);
    int n = MultiByteToWideChar(CP_ACP, 0, g_game, -1, game, MAX_PATH) - 1;
    if (!len || len >= MAX_PATH || n <= 0 || _wcsnicmp(full, game, n) || full[n] != L'\\') return name;
    const char *from[] = { LANGUAGES[g_language].name, "English" };
    for (int i = 0; i < ARRAYSIZE(from); i++) {
        if (_snwprintf_s(out, MAX_PATH, _TRUNCATE, L"%s\\Lang\\%hs%s", game, from[i], full + n) > 0 &&
            GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) return out;
    }
    return name;
}

static HANDLE WINAPI my_CreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                    DWORD flags, HANDLE tmpl)
{
    WCHAR own[MAX_PATH];
    LPCWSTR file = access & GENERIC_WRITE ? name : language_file(name, own);
    HANDLE h = CreateFileW(file, access, share, sa, disp, flags, tmpl);
    DWORD err = GetLastError();
    log_trace("file %s %ls => %s", access & GENERIC_WRITE ? "write" : "read", file, h == INVALID_HANDLE_VALUE ? "failed" : "ok");
    SetLastError(err);
    return h;
}

/* ---- patches to Singles2.exe ---- */

/* Replaces len bytes at va when they are `old` (the exe the port knows). */
BOOL patch(DWORD va, const void *old, const void *new_bytes, SIZE_T len, const char *what)
{
    BYTE *p = (BYTE *)(UINT_PTR)va;
    if (memcmp(p, old, len)) {
        log_line("patch: %s: unexpected bytes at %08lx, not patched", what, va);
        return FALSE;
    }
    DWORD prot;
    VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &prot);
    memcpy(p, new_bytes, len);
    VirtualProtect(p, len, prot, &prot);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    log_debug("patch: %s", what);
    return TRUE;
}

/* Points the call at va (to `from`) to `to`. */
void patch_call(DWORD va, DWORD from, void *to, const char *what)
{
    BYTE old[5] = { 0xe8 }, mine[5] = { 0xe8 };
    *(DWORD *)(old + 1) = from - (va + 5);
    *(DWORD *)(mine + 1) = (DWORD)(UINT_PTR)to - (va + 5);
    patch(va, old, mine, 5, what);
}

/* The scene's projection, FUN_0089a0f0(aspect, fov): the field of view goes to the longer side, so on a screen wider
   than 4:3 the height would shrink. Here the height stays the one of 4:3 and the sides gain. */
static float *__fastcall my_projection(float *view, void *unused, float aspect, float fov)
{
    static float seen[16][2];
    static int n;
    float x = tanf(fov / 2), y = x;
    if (aspect > 4 / 3.f) {
        y = x * 3 / 4;
        x = y * aspect;
    } else if (aspect >= 1) y = x / aspect;
    else x = y * aspect;
    *(BYTE *)view = 1;
    view[1] = -x;
    view[2] = x;
    view[3] = -y;
    view[4] = y;
    view[7] = view[8] = 0;
    int i = 0;
    while (i < n && (fabsf(seen[i][0] - aspect) > .01f || fabsf(seen[i][1] - fov) > .02f)) i++;
    if (i == n && n < ARRAYSIZE(seen)) {
        seen[n][0] = aspect;
        seen[n++][1] = fov;
        log_debug("projection: aspect %.3f, field of view %.1f degrees, from %p", aspect, fov * 57.29578f, _ReturnAddress());
    }
    return view;
}

static void patch_exe(HMODULE exe)
{
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x455b3a70 || (UINT_PTR)exe != 0x400000) {
        log_line("patch: Singles2.exe with time stamp %08lx is not the one the port knows (1.4): no patches",
                 nt->FileHeader.TimeDateStamp);
        return;
    }
    /* Effect\shaderConfig.fxi compiles the characters' shaders for the processor (vs_2_sw) when the macro VENDOR_ID,
       which the game defines, is nVidia's: a way round the cards of 2005 that takes most of a frame's time. Under
       another name the macro is undefined, and nVidia cards get the hardware version the others always had (vs_2_0). */
    if (!env_on("S2_CPU_CHARACTERS"))
        patch(0xa77c7c, "VENDOR_ID", "VENDOR_NO", 9, "characters' vertex shaders on the graphics card");
    /* [Graphic] screenAspect, the monitor's shape, is 4:3 unless user.cfg says otherwise: a wide desktop was then taken
       for one with narrow pixels, and everything stretched sideways. The default becomes the desktop's own shape. */
    DWORD w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    patch(0x43c952, "\4\0\0", &w, 4, "screenAspect, width");
    patch(0x43c95c, "\3\0\0", &h, 4, "screenAspect, height");
    patch_call(0x89a268, 0x89a0f0, my_projection, "projection");
    patch(0x89a26d, "\x8b\xc1", "\x90\x90", 2, "projection, result");   /* mov eax, ecx: ours returns it in eax */
    /* The free video memory comes from DirectDraw in a signed number, below zero with today's cards: the options warned
       that it was running out. Now always 1 GB, what the game assumes when it cannot tell. */
    patch(0x478d80, "\x55\x8b\xec\x83\xe4\xf8", "\xb8\0\0\0\x40\xc3", 6, "free video memory");
    /* the game's Unicode layer looks CreateFileW up at the first call: its pointer, set beforehand */
    void *create_file = my_CreateFileW;
    patch(0xb0b458, "\x75\x63\x97\x00", &create_file, 4, "CreateFileW");
    film_hook(exe);
    display_hook();
}

/* ---- modules of the game folder ---- */

static HMODULE g_hooked[64];
static int g_nhooked;
static CRITICAL_SECTION g_mod_lock;

static BOOL in_game_folder(HMODULE mod)
{
    char path[MAX_PATH];
    if (!GetModuleFileNameA(mod, path, MAX_PATH)) return FALSE;
    int n = lstrlenA(g_game);
    return !_strnicmp(path, g_game, n) && path[n] == '\\';
}

static void hook_new_modules(void);

static HMODULE WINAPI my_LoadLibraryA(LPCSTR name)
{
    HMODULE m = LoadLibraryA(name);
    if (m) hook_new_modules();
    else log_debug("LoadLibraryA(%s) failed: %lu", name, GetLastError());
    return m;
}

static FARPROC WINAPI my_GetProcAddress(HMODULE mod, LPCSTR name)
{
    FARPROC f = GetProcAddress(mod, name);
    if (!f || (UINT_PTR)name < 0x10000) return f;
    void *ours = !lstrcmpA(name, "LoadLibraryA") ? (void *)my_LoadLibraryA : NULL;
    log_trace("GetProcAddress %s%s", name, ours ? " (ours)" : "");
    return ours ? (FARPROC)ours : f;
}

/* who ends the game, for the log */
static void WINAPI my_ExitProcess(UINT code)
{
    log_line("ExitProcess(%u) called from %p", code, _ReturnAddress());
    log_close();
    ExitProcess(code);
}

static BOOL WINAPI my_TerminateProcess(HANDLE p, UINT code)
{
    if (p == GetCurrentProcess() || GetProcessId(p) == GetCurrentProcessId()) {
        log_line("TerminateProcess(self, %u) called from %p", code, _ReturnAddress());
        log_close();
    }
    return TerminateProcess(p, code);
}

static void hook_module(HMODULE mod)
{
    hook_iat(mod, "kernel32.dll", "LoadLibraryA", my_LoadLibraryA, NULL);
    hook_iat(mod, "kernel32.dll", "GetProcAddress", my_GetProcAddress, NULL);
    hook_iat(mod, "kernel32.dll", "ExitProcess", my_ExitProcess, NULL);
    hook_iat(mod, "kernel32.dll", "TerminateProcess", my_TerminateProcess, NULL);
    test_hook(mod);
}

/* Every module of the game folder not hooked yet (ours aside): Singles2.exe and its DLLs. */
static void hook_new_modules(void)
{
    HMODULE mods[512], self = NULL;
    DWORD need;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)hook_new_modules, &self);
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return;
    EnterCriticalSection(&g_mod_lock);
    for (DWORD i = 0; i < need / sizeof *mods && i < ARRAYSIZE(mods); i++) {
        BOOL seen = mods[i] == self;
        for (int j = 0; j < g_nhooked && !seen; j++) seen = g_hooked[j] == mods[i];
        if (seen || !in_game_folder(mods[i]) || g_nhooked == ARRAYSIZE(g_hooked)) continue;
        g_hooked[g_nhooked++] = mods[i];
        char path[MAX_PATH];
        GetModuleFileNameA(mods[i], path, MAX_PATH);
        hook_module(mods[i]);
        log_debug("hooked %s", path + lstrlenA(g_game) + 1);
    }
    LeaveCriticalSection(&g_mod_lock);
}

/* ---- start-up ---- */

static void init(void)
{
    GetModuleFileNameA(NULL, g_game, MAX_PATH);
    *strrchr(g_game, '\\') = 0;
    wsprintfA(g_ini, "%s\\Singles2Revived.ini", g_game);

    g_log_level = ini_int("port", "log", 1);
    char env[16];
    if (GetEnvironmentVariableA("S2_LOG_LEVEL", env, sizeof env)) g_log_level = atoi(env);
    if (g_log_level > 0) {
        char path[MAX_PATH];
        wsprintfA(path, "%s\\Singles2Revived.log", g_game);
        log_open(path);
    }
    HMODULE exe = GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((BYTE *)exe + ((IMAGE_DOS_HEADER *)exe)->e_lfanew);
    log_line("Singles 2 Revived: game %s, exe time stamp %08lx", g_game,
             nt->FileHeader.TimeDateStamp);
    log_line("command line: %ls", GetCommandLineW());

    InitializeCriticalSection(&g_mod_lock);
    /* real pixels: the monitor's own size, and no scaling of the window by Windows */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    timeBeginPeriod(1);
    language_init();
    test_init();
    display_init();
    watchdog_init();
    profile_init();
    patch_exe(exe);
    hook_new_modules();
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        init();
    } else if (reason == DLL_PROCESS_DETACH) {
        log_line("exit");
        log_close();
    }
    return TRUE;
}
