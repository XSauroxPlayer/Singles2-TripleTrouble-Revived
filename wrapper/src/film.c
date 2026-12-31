/* The films (Video\*.mpg, MPEG-1, 800x600) play through DirectShow in the game's window (DirectShowPlayer.cpp:
   FUN_007bffc0). Here: the film of the chosen language, black bars instead of a stretched picture on wide screens and,
   in test runs, no sound device. */
#define COBJMACROS
#include "port.h"
#include "log.h"
#include <dshow.h>

static const GUID CLSID_GRAPH = { 0xe436ebb3, 0x524f, 0x11ce, { 0x9f, 0x53, 0x00, 0x20, 0xaf, 0x0b, 0xa7, 0x70 } };
static const GUID IID_GRAPH_CALLBACK = { 0x4995f511, 0x9ddb, 0x4f12, { 0xbd, 0x3b, 0xf0, 0x46, 0x11, 0x80, 0x7b, 0x79 } };
static const GUID IID_SITE = { 0xfc4801a3, 0x2ba9, 0x11cf, { 0xa2, 0x29, 0x00, 0xaa, 0x00, 0x3d, 0x73, 0x52 } };
static const GUID IID_UNKNOWN = { 0, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } };

/* ---- test runs: the graph asks before it takes a filter; the ones that open a sound device are refused ---- */

static HRESULT STDMETHODCALLTYPE cb_query(IAMGraphBuilderCallback *self, REFIID iid, void **out)
{
    if (IsEqualGUID(iid, &IID_UNKNOWN) || IsEqualGUID(iid, &IID_GRAPH_CALLBACK)) {
        *out = self;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE cb_ref(IAMGraphBuilderCallback *self) { (void)self; return 1; }
static HRESULT STDMETHODCALLTYPE cb_selected(IAMGraphBuilderCallback *self, IMoniker *mon)
{
    static const WCHAR *const sound[] = { L"{79376820-07D0-11CF-A24D-0020AFD79767}",      /* DirectSound */
                                          L"{E30629D1-27E5-11CE-875D-00608CB78066}",      /* waveOut */
                                          L"{E0F158E1-CB04-11D0-BD4E-00A0C911CE86}" };    /* any audio renderer */
    (void)self;
    IBindCtx *ctx;
    LPOLESTR name = NULL;
    if (FAILED(CreateBindCtx(0, &ctx))) return E_FAIL;
    HRESULT hr = IMoniker_GetDisplayName(mon, ctx, NULL, &name);
    IBindCtx_Release(ctx);
    if (FAILED(hr) || !name) return E_FAIL;
    BOOL refuse = FALSE;
    CharUpperW(name);
    for (int i = 0; i < ARRAYSIZE(sound); i++) refuse |= wcsstr(name, sound[i]) != NULL;
    log_trace("film: filter %ls%s", name, refuse ? " refused (test)" : "");
    CoTaskMemFree(name);
    return refuse ? E_FAIL : S_OK;
}
static HRESULT STDMETHODCALLTYPE cb_created(IAMGraphBuilderCallback *self, IBaseFilter *f) { (void)self; (void)f; return S_OK; }

static IAMGraphBuilderCallbackVtbl g_cb_vtbl = { cb_query, cb_ref, cb_ref, cb_selected, cb_created };
static IAMGraphBuilderCallback g_cb = { &g_cb_vtbl };

/* ---- the graph ---- */

static HRESULT (STDMETHODCALLTYPE *g_render_file)(IGraphBuilder *, LPCWSTR, LPCWSTR);

static HRESULT STDMETHODCALLTYPE my_RenderFile(IGraphBuilder *graph, LPCWSTR file, LPCWSTR list)
{
    WCHAR own[MAX_PATH];
    LPCWSTR film = language_file(file, own);
    if (g_test && !env_on("S2_FILMS")) return E_FAIL;       /* most tests need the menu at once */
    if (g_nosound) {
        IObjectWithSite *site;
        HRESULT hr = IGraphBuilder_QueryInterface(graph, &IID_SITE, (void **)&site);
        if (SUCCEEDED(hr)) {
            hr = IObjectWithSite_SetSite(site, (IUnknown *)&g_cb);
            IObjectWithSite_Release(site);
        }
        if (FAILED(hr)) {
            log_line("film: no way to keep it silent (%08lx), not played", hr);
            return hr;
        }
    }
    HRESULT hr = g_render_file(graph, film, list);
    log_line("film: %ls => %08lx", film, hr);
    return hr;
}

static HRESULT WINAPI my_CoCreateInstance(REFCLSID cls, LPUNKNOWN outer, DWORD ctx, REFIID iid, LPVOID *out)
{
    HRESULT hr = CoCreateInstance(cls, outer, ctx, iid, out);
    log_debug("CoCreateInstance %08lx => %08lx", cls->Data1, hr);
    if (SUCCEEDED(hr) && IsEqualGUID(cls, &CLSID_GRAPH)) {
        IGraphBuilderVtbl *v = ((IGraphBuilder *)*out)->lpVtbl;
        if (v->RenderFile != my_RenderFile) {
            DWORD old;
            g_render_file = v->RenderFile;
            VirtualProtect(&v->RenderFile, sizeof(void *), PAGE_READWRITE, &old);
            v->RenderFile = my_RenderFile;
            VirtualProtect(&v->RenderFile, sizeof(void *), old, &old);
        }
    }
    return hr;
}

/* FUN_007bf660(graph, window, out): puts the video renderer in the graph, drawing in the game's window; then its picture
   keeps its shape. The renderer paints the bars black. */
static HRESULT __fastcall my_add_renderer(void *self, void *unused, HWND wnd, IGraphBuilder *graph, IVMRWindowlessControl **out)
{
    (void)unused;
    HRESULT hr = ((HRESULT (__fastcall *)(void *, void *, HWND, IGraphBuilder *, IVMRWindowlessControl **))0x7bf660)
                 (self, NULL, wnd, graph, out);
    if (SUCCEEDED(hr) && out && *out) {
        HRESULT ar = IVMRWindowlessControl_SetAspectRatioMode(*out, VMR_ARMODE_LETTER_BOX);
        log_debug("film: letterbox => %08lx", ar);
    } else log_line("film: no windowless renderer: %08lx", hr);
    return hr;
}

void film_hook(HMODULE exe)
{
    hook_iat(exe, "ole32.dll", "CoCreateInstance", my_CoCreateInstance, NULL);
    /* FUN_007bffc0(window, file, full screen, , windowless): never DirectShow's own full screen, which changes the
       monitor's mode, and always the renderer above */
    patch(0x7c0008, "\x8a\x4d\x14", "\x30\xc9\x90", 3, "films never full screen on their own");     /* xor cl, cl */
    patch(0x7c000b, "\x8a\x55\x1c", "\xb2\x01\x90", 3, "films in the game's window");               /* mov dl, 1 */
    patch_call(0x7c00d6, 0x7bf660, my_add_renderer, "film's shape");
}
