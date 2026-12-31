/* Windows' own Direct3D 9, with hooks on the vtables of IDirect3D9 and IDirect3DDevice9:
   - CreateDevice and Reset: always a windowed device (never a display mode change), [display] vsync and antialiasing;
   - Present: [display] max_fps, the test frames (frames.c), the watchdog;
   - GetRenderTargetData: resolves the antialiased picture for the game's photos;
   - SetSamplerState: [display] anisotropy turns linear filtering of textures into anisotropic. */
#include "port.h"
#include "log.h"
#define COBJMACROS
#include <d3d9.h>

enum { D3D9_CREATE_DEVICE = 16 };
enum { DEV_RESET = 16, DEV_PRESENT = 17, DEV_GET_RENDER_TARGET_DATA = 32, DEV_SET_SAMPLER_STATE = 69 };

static HRESULT (WINAPI *real_CreateDevice)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *,
                                           IDirect3DDevice9 **);
static HRESULT (WINAPI *real_Reset)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static HRESULT (WINAPI *real_Present)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT (WINAPI *real_GetRenderTargetData)(IDirect3DDevice9 *, IDirect3DSurface9 *, IDirect3DSurface9 *);
static HRESULT (WINAPI *real_SetSamplerState)(IDirect3DDevice9 *, DWORD, D3DSAMPLERSTATETYPE, DWORD);

static IDirect3D9 *g_d3d;
static DWORD g_max_aniso;

static const char *module_of(const void *a)
{
    HMODULE m;
    char name[MAX_PATH];
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)a, &m) || !GetModuleFileNameA(m, name, MAX_PATH))
        return "?";
    return fmt("%s+%lx", strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name, (DWORD)((BYTE *)a - (BYTE *)m));
}

static void hook_slot(void *obj, int slot, void *ours, void **real)
{
    void **vtbl = *(void ***)obj;
    log_debug("d3d9: object %p vtable %p, slot %d %p %s", obj, vtbl, slot, vtbl[slot], module_of(vtbl[slot]));
    if (vtbl[slot] == ours) return;
    DWORD old;
    VirtualProtect(&vtbl[slot], sizeof *vtbl, PAGE_READWRITE, &old);
    /* Hooked before and the slot changed since: something hooked it over ours and calls ours as its original (Windows'
       apphelp.dll does on a copy of the game's first runs). Taking its hook as our real would make the two call each
       other until the stack runs out: ours goes back in front, still calling Direct3D's own function. */
    if (!*real) *real = vtbl[slot];
    else log_line("d3d9: slot %d hooked over ours by %s: ours back", slot, module_of(vtbl[slot]));
    vtbl[slot] = ours;
    VirtualProtect(&vtbl[slot], sizeof *vtbl, old, &old);
}

/* A hook on a device function, in its code: Direct3D gives a device a new vtable while the game runs, so a hook in the
   vtable is lost. The functions start with "mov edi, edi / push ebp / mov ebp, esp" or, with an exception frame,
   "push imm8 / mov eax, imm32"; if not, the vtable is hooked. */
static void hook_dev(void *dev, int slot, void *ours, void **real)
{
    static const BYTE start[5] = { 0x8b, 0xff, 0x55, 0x8b, 0xec };
    static BYTE *done[128];
    static BYTE *page;
    static DWORD used;
    BYTE *fn = (*(BYTE ***)dev)[slot];
    if (done[slot] == fn) return;
    if (!page) page = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD len = !memcmp(fn, start, sizeof start) ? 5 : fn[0] == 0x6a && fn[2] == 0xb8 ? 7 : 0;
    if (*real || !page || used + 16 > 4096 || !len) {
        hook_slot(dev, slot, ours, real);
        return;
    }
    BYTE *t = page + used;
    used += 16;
    memcpy(t, fn, len);
    t[len] = 0xe9;
    *(DWORD *)(t + len + 1) = (DWORD)(fn + len - (t + len + 5));
    *real = t;
    BYTE jmp[5] = { 0xe9 };
    *(DWORD *)(jmp + 1) = (DWORD)((BYTE *)ours - (fn + 5));
    DWORD old;
    VirtualProtect(fn, sizeof jmp, PAGE_EXECUTE_READWRITE, &old);
    memcpy(fn, jmp, sizeof jmp);
    VirtualProtect(fn, sizeof jmp, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, sizeof jmp);
    done[slot] = fn;
    log_debug("d3d9: device function %d hooked at %s", slot, module_of(fn));
}

static const char *fmt_pp(const D3DPRESENT_PARAMETERS *p)
{
    return fmt("%ux%u fmt %u x%u, ms %u/%lu, swap %u, window %p, windowed %d, depth %d/%u, flags %lx, refresh %u, "
               "interval %x", p->BackBufferWidth, p->BackBufferHeight, p->BackBufferFormat, p->BackBufferCount,
               p->MultiSampleType, p->MultiSampleQuality, p->SwapEffect, p->hDeviceWindow, p->Windowed,
               p->EnableAutoDepthStencil, p->AutoDepthStencilFormat, p->Flags, p->FullScreen_RefreshRateInHz,
               p->PresentationInterval);
}

/* Our changes to the game's presentation parameters. */
static void adjust(D3DPRESENT_PARAMETERS *p)
{
    if (!p->Windowed) {                 /* never a display mode change: the game asked for its full screen */
        log_line("d3d9: the game asks for full screen %ux%u: windowed instead", p->BackBufferWidth, p->BackBufferHeight);
        p->Windowed = TRUE;
        p->FullScreen_RefreshRateInHz = 0;
        p->BackBufferWidth = g_display.width;
        p->BackBufferHeight = g_display.height;
        if (p->BackBufferFormat != D3DFMT_UNKNOWN) p->BackBufferFormat = D3DFMT_X8R8G8B8;  /* it may pick 10 bits: wrong photos */
    }
    p->PresentationInterval = g_display.vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
    if (g_display.msaa >= 2 && p->SwapEffect == D3DSWAPEFFECT_DISCARD) {
        D3DMULTISAMPLE_TYPE ms = (D3DMULTISAMPLE_TYPE)min(g_display.msaa, 16);
        DWORD q = 0;
        while (ms >= 2 && (FAILED(IDirect3D9_CheckDeviceMultiSampleType(g_d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                                         p->BackBufferFormat, p->Windowed, ms, &q)) ||
                           (p->EnableAutoDepthStencil &&
                            FAILED(IDirect3D9_CheckDeviceMultiSampleType(g_d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                                         p->AutoDepthStencilFormat, p->Windowed, ms, &q)))))
            ms--;
        if (ms >= 2) {
            p->MultiSampleType = ms;
            p->MultiSampleQuality = 0;
            p->Flags &= ~D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;    /* not with antialiasing */
        }
    }
}

static HRESULT WINAPI my_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *p)
{
    log_line("d3d9: Reset %s", fmt_pp(p));
    D3DPRESENT_PARAMETERS mine = *p;
    adjust(&mine);
    HRESULT hr = real_Reset(dev, &mine);
    if (FAILED(hr) && mine.MultiSampleType) {
        mine.MultiSampleType = D3DMULTISAMPLE_NONE;
        hr = real_Reset(dev, &mine);
    }
    if (FAILED(hr)) log_line("d3d9: Reset failed: %08lx", hr);
    p->BackBufferWidth = mine.BackBufferWidth;
    p->BackBufferHeight = mine.BackBufferHeight;
    p->BackBufferFormat = mine.BackBufferFormat;
    p->BackBufferCount = mine.BackBufferCount;
    return hr;
}


/* S2_DRAWSTATS=1: once every 5 s, the draws of one frame by kind and vertex format, with the x range of the
   pre-transformed (screen space) vertices: a probe for how the game draws its 2D. */
static BOOL g_stats;
static HRESULT (WINAPI *real_SetFVF)(IDirect3DDevice9 *, DWORD);
static HRESULT (WINAPI *real_SetVertexDeclaration)(IDirect3DDevice9 *, IDirect3DVertexDeclaration9 *);
static HRESULT (WINAPI *real_SetVertexShader)(IDirect3DDevice9 *, IDirect3DVertexShader9 *);
static HRESULT (WINAPI *real_DrawPrimitive)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT);
static HRESULT (WINAPI *real_DrawIndexedPrimitive)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static HRESULT (WINAPI *real_DrawPrimitiveUP)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
static HRESULT (WINAPI *real_DrawIndexedPrimitiveUP)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT, UINT,
                                                     const void *, D3DFORMAT, const void *, UINT);
static DWORD g_fvf;
static BOOL g_decl_t;
static void *g_vs;
static float g_vsc[96][4];
static HRESULT (WINAPI *real_SetVertexShaderConstantF)(IDirect3DDevice9 *, UINT, const float *, UINT);
static struct { char kind; DWORD fvf; BOOL decl_t; void *vs; UINT stride, calls, prims; float x0, x1, c[96][4]; } g_st[64];
static int g_nst;

static void stat(char kind, UINT prims, const void *v, UINT stride, UINT nv)
{
    int i;
    for (i = 0; i < g_nst; i++)
        if (g_st[i].kind == kind && g_st[i].fvf == g_fvf && g_st[i].decl_t == g_decl_t && g_st[i].vs == g_vs &&
            g_st[i].stride == stride) break;
    if (i == g_nst) {
        if (g_nst == ARRAYSIZE(g_st)) return;
        g_nst++;
        g_st[i].kind = kind; g_st[i].fvf = g_fvf; g_st[i].decl_t = g_decl_t; g_st[i].vs = g_vs; g_st[i].stride = stride;
        g_st[i].calls = g_st[i].prims = 0; g_st[i].x0 = 1e9f; g_st[i].x1 = -1e9f;
        memcpy(g_st[i].c, g_vsc, sizeof g_vsc);
    }
    g_st[i].calls++;
    g_st[i].prims += prims;
    if (v && ((g_fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW || g_decl_t))
        for (UINT n = 0; n < nv; n++) {
            float x = *(const float *)((const BYTE *)v + n * stride);
            if (x < g_st[i].x0) g_st[i].x0 = x;
            if (x > g_st[i].x1) g_st[i].x1 = x;
        }
}

static void stats_frame(void)
{
    static DWORD last;
    DWORD now = GetTickCount();
    if (now - last >= 5000) {
        last = now;
        log_line("draws: ---- frame");
        for (int i = 0; i < g_nst; i++)
        {
            log_line("draws: %c vs %p stride %u: %u calls, %u prims", g_st[i].kind, g_st[i].vs, g_st[i].stride,
                     g_st[i].calls, g_st[i].prims);
            for (int r = 0, shown = 0; r < 96 && shown < 14; r++)
                if (g_st[i].c[r][0] || g_st[i].c[r][1] || g_st[i].c[r][2] || g_st[i].c[r][3]) shown++,
                log_line("draws:    c%d %g %g %g %g", r, g_st[i].c[r][0], g_st[i].c[r][1], g_st[i].c[r][2], g_st[i].c[r][3]);
        }
    }
    g_nst = 0;
}

static HRESULT WINAPI my_SetFVF(IDirect3DDevice9 *d, DWORD f) { g_fvf = f; g_decl_t = FALSE; return real_SetFVF(d, f); }
static HRESULT WINAPI my_SetVertexDeclaration(IDirect3DDevice9 *d, IDirect3DVertexDeclaration9 *decl)
{
    D3DVERTEXELEMENT9 e[MAXD3DDECLLENGTH + 1];
    UINT n = ARRAYSIZE(e);
    g_fvf = 0;
    g_decl_t = FALSE;
    if (decl && SUCCEEDED(IDirect3DVertexDeclaration9_GetDeclaration(decl, e, &n)))
        for (UINT i = 0; i < n && e[i].Stream != 0xff; i++)
            if (e[i].Usage == D3DDECLUSAGE_POSITIONT) g_decl_t = TRUE;
    return real_SetVertexDeclaration(d, decl);
}
static HRESULT WINAPI my_SetVertexShader(IDirect3DDevice9 *d, IDirect3DVertexShader9 *vs)
{
    g_vs = vs;
    return real_SetVertexShader(d, vs);
}
static HRESULT WINAPI my_SetVertexShaderConstantF(IDirect3DDevice9 *d, UINT r, const float *c, UINT n)
{
    for (UINT i = 0; i < n; i++)
        if (r + i < 96) memcpy(g_vsc[r + i], c + i * 4, 16);
    return real_SetVertexShaderConstantF(d, r, c, n);
}
static HRESULT WINAPI my_DrawPrimitive(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, UINT first, UINT n)
{
    stat('P', n, NULL, 0, 0);
    return real_DrawPrimitive(d, t, first, n);
}
static HRESULT WINAPI my_DrawIndexedPrimitive(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, INT base, UINT min, UINT nv,
                                              UINT start, UINT n)
{
    stat('I', n, NULL, 0, 0);
    return real_DrawIndexedPrimitive(d, t, base, min, nv, start, n);
}
static UINT vertices(D3DPRIMITIVETYPE t, UINT n)
{
    return t == D3DPT_TRIANGLELIST ? n * 3 : t == D3DPT_TRIANGLESTRIP || t == D3DPT_TRIANGLEFAN ? n + 2 :
           t == D3DPT_LINELIST ? n * 2 : t == D3DPT_LINESTRIP ? n + 1 : n;
}
static HRESULT WINAPI my_DrawPrimitiveUP(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, UINT n, const void *v, UINT stride)
{
    stat('U', n, v, stride, vertices(t, n));
    return real_DrawPrimitiveUP(d, t, n, v, stride);
}
static HRESULT WINAPI my_DrawIndexedPrimitiveUP(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, UINT min, UINT nv, UINT n,
                                                const void *idx, D3DFORMAT f, const void *v, UINT stride)
{
    stat('X', n, (const BYTE *)v + min * stride, stride, nv);
    return real_DrawIndexedPrimitiveUP(d, t, min, nv, n, idx, f, v, stride);
}

/* The game's photos read the back buffer: with antialiasing the picture must be resolved first. */
static HRESULT WINAPI my_GetRenderTargetData(IDirect3DDevice9 *dev, IDirect3DSurface9 *from, IDirect3DSurface9 *to)
{
    D3DSURFACE_DESC d;
    IDirect3DSurface9 *flat = NULL;
    if (from && SUCCEEDED(IDirect3DSurface9_GetDesc(from, &d)) && d.MultiSampleType &&
        SUCCEEDED(IDirect3DDevice9_CreateRenderTarget(dev, d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &flat, NULL)))
        IDirect3DDevice9_StretchRect(dev, from, NULL, flat, NULL, D3DTEXF_NONE);
    HRESULT hr = real_GetRenderTargetData(dev, flat ? flat : from, to);
    if (flat) IDirect3DSurface9_Release(flat);
    if (FAILED(hr)) log_once("d3d9: GetRenderTargetData failed: %08lx", hr);
    return hr;
}

static HRESULT WINAPI my_Present(IDirect3DDevice9 *dev, const RECT *src, const RECT *dst, HWND wnd, const RGNDATA *dirty)
{
    static DWORD frames, last;
    watchdog_frame();
    IDirect3DSurface9 *bb = NULL;
    if (g_test && SUCCEEDED(IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) {
        frames_capture(dev, bb);
        IDirect3DSurface9_Release(bb);
    }
    if (g_stats) stats_frame();
    display_frame_limit();
    HRESULT hr = real_Present(dev, src, dst, wnd, dirty);
    frames++;
    DWORD now = GetTickCount();
    if (!last) last = now;
    if (now - last >= 10000) {
        log_debug("d3d9: %.1f frames a second", frames * 1000.0 / (now - last));
        frames = 0;
        last = now;
    }
    if (FAILED(hr)) log_once("d3d9: Present failed: %08lx", hr);
    return hr;
}

static HRESULT WINAPI my_SetSamplerState(IDirect3DDevice9 *dev, DWORD s, D3DSAMPLERSTATETYPE t, DWORD v)
{
    if (g_max_aniso > 1 && t == D3DSAMP_MINFILTER && v == D3DTEXF_LINEAR) {
        real_SetSamplerState(dev, s, D3DSAMP_MAXANISOTROPY, g_max_aniso);
        v = D3DTEXF_ANISOTROPIC;
    }
    return real_SetSamplerState(dev, s, t, v);
}

/* ---- hidden test runs: no hardware device exists there for Direct3DCreate9, only for Direct3DCreate9Ex, whose devices
   have no managed pool: dynamic resources instead. The game is told that its buffers are managed all the same: at a Reset
   it makes the others again, with the size they had before it added to them. Never in a normal run. */
static HRESULT (WINAPI *real_CreateTexture)(IDirect3DDevice9 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                            IDirect3DTexture9 **, HANDLE *);
static HRESULT (WINAPI *real_CreateVolumeTexture)(IDirect3DDevice9 *, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                  IDirect3DVolumeTexture9 **, HANDLE *);
static HRESULT (WINAPI *real_CreateCubeTexture)(IDirect3DDevice9 *, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                IDirect3DCubeTexture9 **, HANDLE *);
static HRESULT (WINAPI *real_CreateVertexBuffer)(IDirect3DDevice9 *, UINT, DWORD, DWORD, D3DPOOL,
                                                 IDirect3DVertexBuffer9 **, HANDLE *);
static HRESULT (WINAPI *real_CreateIndexBuffer)(IDirect3DDevice9 *, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                IDirect3DIndexBuffer9 **, HANDLE *);

static void ex_pool(D3DPOOL *pool, DWORD *usage)
{
    if (*pool != D3DPOOL_MANAGED) return;
    *pool = D3DPOOL_DEFAULT;
    *usage |= D3DUSAGE_DYNAMIC;
}
static HRESULT ex_result(const char *what, HRESULT hr)
{
    if (FAILED(hr)) log_line("d3d9: %s failed: %08lx", what, hr);
    return hr;
}
static HRESULT WINAPI ex_CreateTexture(IDirect3DDevice9 *d, UINT w, UINT h, UINT n, DWORD u, D3DFORMAT f, D3DPOOL p,
                                       IDirect3DTexture9 **t, HANDLE *s)
{
    ex_pool(&p, &u);
    return ex_result(fmt("texture %ux%u levels %u usage %lx fmt %x", w, h, n, u, f),
                     real_CreateTexture(d, w, h, n, u, f, p, t, s));
}
static HRESULT WINAPI ex_CreateVolumeTexture(IDirect3DDevice9 *d, UINT w, UINT h, UINT dp, UINT n, DWORD u, D3DFORMAT f,
                                             D3DPOOL p, IDirect3DVolumeTexture9 **t, HANDLE *s)
{
    ex_pool(&p, &u);
    return ex_result("volume texture", real_CreateVolumeTexture(d, w, h, dp, n, u, f, p, t, s));
}
static HRESULT WINAPI ex_CreateCubeTexture(IDirect3DDevice9 *d, UINT w, UINT n, DWORD u, D3DFORMAT f, D3DPOOL p,
                                           IDirect3DCubeTexture9 **t, HANDLE *s)
{
    ex_pool(&p, &u);
    return ex_result("cube texture", real_CreateCubeTexture(d, w, n, u, f, p, t, s));
}
/* A failed lock ends the game: say why. */
static HRESULT (WINAPI *real_LockVB)(IDirect3DVertexBuffer9 *, UINT, UINT, void **, DWORD);
static HRESULT WINAPI ex_LockVB(IDirect3DVertexBuffer9 *b, UINT from, UINT len, void **out, DWORD flags)
{
    HRESULT hr = real_LockVB(b, from, len, out, flags);
    if (FAILED(hr)) {
        D3DVERTEXBUFFER_DESC v = { 0 };
        IDirect3DDevice9 *d;
        IDirect3DVertexBuffer9_GetDesc(b, &v);
        if (SUCCEEDED(IDirect3DVertexBuffer9_GetDevice(b, &d))) {
            log_line("d3d9: vertex buffer of %u, usage %lx, pool %d: lock %u+%u flags %lx failed: %08lx, device %08lx", v.Size,
                     v.Usage, v.Pool, from, len, flags, hr, IDirect3DDevice9_TestCooperativeLevel(d));
            IDirect3DDevice9_Release(d);
        }
    }
    return hr;
}
static const GUID EX_MANAGED = { 0x5f2a7c11, 0x8d3e, 0x4b0a, { 0x9c, 0x41, 0x2e, 0x77, 0x10, 0x5b, 0xd8, 0x36 } };

static void ex_mark(void *buffer)
{
    IDirect3DResource9_SetPrivateData((IDirect3DResource9 *)buffer, &EX_MANAGED, "m", 1, 0);
}
static void ex_desc(void *buffer, D3DPOOL *pool, DWORD *usage)
{
    char m;
    DWORD n = sizeof m;
    if (FAILED(IDirect3DResource9_GetPrivateData((IDirect3DResource9 *)buffer, &EX_MANAGED, &m, &n))) return;
    *pool = D3DPOOL_MANAGED;
    *usage &= ~D3DUSAGE_DYNAMIC;
}
static HRESULT (WINAPI *real_GetDescVB)(IDirect3DVertexBuffer9 *, D3DVERTEXBUFFER_DESC *);
static HRESULT WINAPI ex_GetDescVB(IDirect3DVertexBuffer9 *b, D3DVERTEXBUFFER_DESC *v)
{
    HRESULT hr = real_GetDescVB(b, v);
    if (SUCCEEDED(hr)) ex_desc(b, &v->Pool, &v->Usage);
    return hr;
}
static HRESULT (WINAPI *real_GetDescIB)(IDirect3DIndexBuffer9 *, D3DINDEXBUFFER_DESC *);
static HRESULT WINAPI ex_GetDescIB(IDirect3DIndexBuffer9 *b, D3DINDEXBUFFER_DESC *v)
{
    HRESULT hr = real_GetDescIB(b, v);
    if (SUCCEEDED(hr)) ex_desc(b, &v->Pool, &v->Usage);
    return hr;
}
static HRESULT WINAPI ex_CreateVertexBuffer(IDirect3DDevice9 *d, UINT len, DWORD u, DWORD fvf, D3DPOOL p,
                                            IDirect3DVertexBuffer9 **b, HANDLE *s)
{
    BOOL managed = p == D3DPOOL_MANAGED;
    log_trace("d3d9: vertex buffer of %u, usage %lx, pool %d for %s", len, u, p, module_of(_ReturnAddress()));
    ex_pool(&p, &u);
    HRESULT hr = ex_result("vertex buffer", real_CreateVertexBuffer(d, len, u, fvf, p, b, s));
    if (FAILED(hr)) return hr;
    if (!real_LockVB) hook_dev(*b, 11, ex_LockVB, (void **)&real_LockVB);
    if (!real_GetDescVB) hook_slot(*b, 13, ex_GetDescVB, (void **)&real_GetDescVB);
    if (managed) ex_mark(*b);
    return hr;
}
static HRESULT WINAPI ex_CreateIndexBuffer(IDirect3DDevice9 *d, UINT len, DWORD u, D3DFORMAT f, D3DPOOL p,
                                           IDirect3DIndexBuffer9 **b, HANDLE *s)
{
    BOOL managed = p == D3DPOOL_MANAGED;
    ex_pool(&p, &u);
    HRESULT hr = ex_result("index buffer", real_CreateIndexBuffer(d, len, u, f, p, b, s));
    if (FAILED(hr)) return hr;
    if (!real_GetDescIB) hook_slot(*b, 13, ex_GetDescIB, (void **)&real_GetDescIB);
    if (managed) ex_mark(*b);
    return hr;
}

static HRESULT WINAPI my_CreateDevice(IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                      D3DPRESENT_PARAMETERS *p, IDirect3DDevice9 **out)
{
    if (d3d != g_d3d) return real_CreateDevice(d3d, adapter, type, focus, flags, p, out);
    log_line("d3d9: CreateDevice adapter %u type %u focus %p flags %lx: %s", adapter, type, focus, flags, fmt_pp(p));
    D3DPRESENT_PARAMETERS mine = *p;
    adjust(&mine);
    /* without it Direct3D sets the FPU to single precision for the game's thread: timers built on the days since
       the PC's start then stutter */
    flags |= D3DCREATE_FPU_PRESERVE;
    HRESULT hr = real_CreateDevice(d3d, adapter, type, focus, flags, &mine, out);
    if (FAILED(hr) && mine.MultiSampleType) {
        log_line("d3d9: no device with antialiasing (%08lx): without", hr);
        mine.MultiSampleType = D3DMULTISAMPLE_NONE;
        hr = real_CreateDevice(d3d, adapter, type, focus, flags, &mine, out);
    }
    log_line("d3d9: CreateDevice => %08lx: %s", hr, fmt_pp(&mine));
    if (SUCCEEDED(hr) && *out) {
        IDirect3DDevice9 *dev = *out;
        D3DCAPS9 caps;
        g_max_aniso = 0;
        if (g_display.anisotropy > 1 && SUCCEEDED(IDirect3DDevice9_GetDeviceCaps(dev, &caps)) &&
            (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC))
            g_max_aniso = min((DWORD)g_display.anisotropy, caps.MaxAnisotropy);
        hook_dev(dev, DEV_RESET, my_Reset, (void **)&real_Reset);
        hook_dev(dev, DEV_PRESENT, my_Present, (void **)&real_Present);
        hook_dev(dev, DEV_GET_RENDER_TARGET_DATA, my_GetRenderTargetData, (void **)&real_GetRenderTargetData);
        hook_dev(dev, DEV_SET_SAMPLER_STATE, my_SetSamplerState, (void **)&real_SetSamplerState);
        if (g_test) {
            hook_dev(dev, 23, ex_CreateTexture, (void **)&real_CreateTexture);
            hook_dev(dev, 24, ex_CreateVolumeTexture, (void **)&real_CreateVolumeTexture);
            hook_dev(dev, 25, ex_CreateCubeTexture, (void **)&real_CreateCubeTexture);
            hook_dev(dev, 26, ex_CreateVertexBuffer, (void **)&real_CreateVertexBuffer);
            hook_dev(dev, 27, ex_CreateIndexBuffer, (void **)&real_CreateIndexBuffer);
        }
        if ((g_stats = env_on("S2_DRAWSTATS"))) {
            hook_dev(dev, 81, my_DrawPrimitive, (void **)&real_DrawPrimitive);
            hook_dev(dev, 82, my_DrawIndexedPrimitive, (void **)&real_DrawIndexedPrimitive);
            hook_dev(dev, 83, my_DrawPrimitiveUP, (void **)&real_DrawPrimitiveUP);
            hook_dev(dev, 84, my_DrawIndexedPrimitiveUP, (void **)&real_DrawIndexedPrimitiveUP);
            hook_dev(dev, 87, my_SetVertexDeclaration, (void **)&real_SetVertexDeclaration);
            hook_dev(dev, 89, my_SetFVF, (void **)&real_SetFVF);
            hook_dev(dev, 92, my_SetVertexShader, (void **)&real_SetVertexShader);
            hook_dev(dev, 94, my_SetVertexShaderConstantF, (void **)&real_SetVertexShaderConstantF);
        }
        D3DADAPTER_IDENTIFIER9 id;
        if (SUCCEEDED(IDirect3D9_GetAdapterIdentifier(d3d, adapter, 0, &id)))
            log_line("d3d9: %s (driver %s), anisotropy %lu", id.Description, id.Driver, g_max_aniso);
    }
    p->BackBufferWidth = mine.BackBufferWidth;
    p->BackBufferHeight = mine.BackBufferHeight;
    p->BackBufferFormat = mine.BackBufferFormat;
    p->BackBufferCount = mine.BackBufferCount;
    return hr;
}

static HRESULT (WINAPI *real_CheckDeviceFormat)(IDirect3D9 *, UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE,
                                                D3DFORMAT);
static HRESULT WINAPI my_CheckDeviceFormat(IDirect3D9 *d, UINT a, D3DDEVTYPE t, D3DFORMAT af, DWORD u, D3DRESOURCETYPE r,
                                           D3DFORMAT f)
{
    HRESULT hr = real_CheckDeviceFormat(d, a, t, af, u, r, f);
    if (FAILED(hr)) log_line("d3d9: CheckDeviceFormat adapter %u type %u fmt %u usage %lx res %u fmt %x: %08lx", a, t, af, u, r, f, hr);
    return hr;
}

void *d3d9_wrap(void *d3d9)
{
    g_d3d = d3d9;
    hook_slot(d3d9, 10, my_CheckDeviceFormat, (void **)&real_CheckDeviceFormat);
    hook_slot(d3d9, D3D9_CREATE_DEVICE, my_CreateDevice, (void **)&real_CreateDevice);
    return d3d9;
}
