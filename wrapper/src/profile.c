/* S2_PROFILE=<s> (tests): from that second of the run, the main thread is sampled every 2 ms for 8 s; the log then
   shows where it was (module+offset, by 64 bytes) and the first two calls of Singles2.exe on its stack. */
#include "port.h"
#include "log.h"
#include <mmsystem.h>
#include <psapi.h>
#include <stdlib.h>

typedef struct { DWORD eip, r1, r2, n; } Sample;
static HANDLE g_main;
static Sample g_s[5000];

static int by_all(const void *a, const void *b)
{
    const Sample *x = a, *y = b;
    if (x->eip != y->eip) return x->eip < y->eip ? -1 : 1;
    if (x->r1 != y->r1) return x->r1 < y->r1 ? -1 : 1;
    return x->r2 < y->r2 ? -1 : x->r2 > y->r2;
}
static int by_count(const void *a, const void *b) { return (int)((const Sample *)b)->n - (int)((const Sample *)a)->n; }

static const char *where(DWORD a)
{
    HMODULE m;
    char name[MAX_PATH];
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)(UINT_PTR)a, &m))
        return fmt("%08lx", a);
    GetModuleBaseNameA(GetCurrentProcess(), m, name, MAX_PATH);
    return fmt("%s+%lx", name, a - (DWORD)(UINT_PTR)m);
}

static DWORD WINAPI run(void *arg)
{
    static DWORD stack[1024];
    Sleep((DWORD)(UINT_PTR)arg * 1000);
    int n = 0;
    timeBeginPeriod(1);
    for (DWORD t0 = GetTickCount(); n < ARRAYSIZE(g_s) && GetTickCount() - t0 < 8000;) {
        Sleep(2);
        SuspendThread(g_main);
        CONTEXT c = { .ContextFlags = CONTEXT_CONTROL };
        GetThreadContext(g_main, &c);
        MEMORY_BASIC_INFORMATION mi;
        DWORD len = 0, *sp = (DWORD *)(UINT_PTR)c.Esp;
        if (VirtualQuery(sp, &mi, sizeof mi) && mi.State == MEM_COMMIT)
            len = min((DWORD)((BYTE *)mi.BaseAddress + mi.RegionSize - (BYTE *)sp) / 4, 1024);
        memcpy(stack, sp, len * 4);
        ResumeThread(g_main);
        Sample *s = &g_s[n++];
        s->eip = c.Eip & ~63u;
        for (DWORD i = 0; i < len && !s->r2; i++) {
            DWORD a = stack[i];
            if (a < 0x401010 || a >= 0xa0b000) continue;
            const BYTE *p = (const BYTE *)(UINT_PTR)a;
            if (p[-5] != 0xe8 && !(p[-2] == 0xff && (p[-1] & 0x38) == 0x10) && !(p[-3] == 0xff && (p[-2] & 0x38) == 0x10) &&
                !(p[-6] == 0xff && (p[-5] & 0x38) == 0x10)) continue;
            if (!s->r1) s->r1 = a; else s->r2 = a;
        }
        s->n = 1;
    }
    timeEndPeriod(1);
    if (!n) return 0;
    qsort(g_s, n, sizeof *g_s, by_all);
    int k = 0;
    for (int i = 1; i < n; i++)
        if (!by_all(&g_s[k], &g_s[i])) g_s[k].n++; else g_s[++k] = g_s[i];
    qsort(g_s, k + 1, sizeof *g_s, by_count);
    for (int i = 0; i <= k && i < 60; i++)
        log_line("profile: %5.1f%%  %-34s from %08lx, %08lx", g_s[i].n * 100.0 / n, where(g_s[i].eip), g_s[i].r1, g_s[i].r2);
    return 0;
}

void profile_init(void)
{
    char v[8];
    if (!GetEnvironmentVariableA("S2_PROFILE", v, sizeof v) || !atoi(v)) return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    log_line("profile: from second %s", v);
    CloseHandle(CreateThread(NULL, 0, run, (void *)(UINT_PTR)atoi(v), 0, NULL));
}
