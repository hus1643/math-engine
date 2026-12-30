#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <process.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine_d3d11.h"

#define PI 3.14159265358979323846f
#define BATCH_VERTICES 65532            /* multiple of 2 and 3 */
#define WM_ME_DESTROY (WM_APP + 1)
#define RELEASE(p) do { if (p) { (p)->lpVtbl->Release(p); (p) = NULL; } } while (0)

typedef struct { float x, y, z, r, g, b; } Vertex;
typedef struct { float row[4][4]; } Transform;

struct MEWindow {
    /* window thread */
    HANDLE thread, ready;
    HWND hwnd;
    const char *title;
    int init_w, init_h;
    /* shared between threads: Interlocked writes only */
    volatile LONG size, close_requested;
    volatile LONG down[256], hit[256];
    /* render thread only */
    bool keys[256], pressed[256];
    int width, height;
    bool visible;
    LARGE_INTEGER freq, last;
    float dt;
    char gpu[256];
    ID3D11Device *device;
    ID3D11DeviceContext *ctx;
    IDXGISwapChain1 *swap;
    ID3D11RenderTargetView *rtv;
    ID3D11VertexShader *vs;
    ID3D11PixelShader *ps;
    ID3D11InputLayout *layout;
    ID3D11RasterizerState *raster;
    ID3D11Buffer *vbo, *cbo;
    ID3D11DepthStencilView *dsv;
    ID3D11DepthStencilState *depth_on, *depth_off;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    int count;
    Vertex verts[BATCH_VERTICES];
    // mouse controls
    volatile LONG mouse_pos, mouse_down, wheel;
    MEVec2 mouse, mouse_delta;
    bool dragging;
    float wheel_move;
    ID3D11VertexShader *ivs;
    ID3D11InputLayout *ilayout;
    ID3D11Buffer *cube_vb, *inst_vb;
};

static const char *SHADER =
    "cbuffer T : register(b0) { float4 r0, r1, r2, r3; };\n"
    "struct V { float4 p : SV_POSITION; float3 c : COLOR; };\n"
    "V vs(float3 p : POSITION, float3 c : COLOR) {\n"
    "  float4 q = float4(p, 1); V o;\n"
    "  o.p = float4(dot(r0,q), dot(r1,q), dot(r2,q), dot(r3,q)); o.c = c; return o; }\n"
    "V vsi(float3 p : POSITION, float3 k : COLOR, float4 at : INSTPOS, float3 col : INSTCOL) {\n"
    "  return vs(p * at.w + at.xyz, k * col); }\n"
    "float4 ps(V i) : SV_TARGET { return float4(i.c, 1); }\n";
/* ---------------- window thread ---------------- */

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrA(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTA *)lp)->lpCreateParams);
    MEWindow *w = (MEWindow *)GetWindowLongPtrA(h, GWLP_USERDATA);
    if (!w) return DefWindowProcA(h, msg, wp, lp);

    switch (msg) {
    case WM_SIZE:
        InterlockedExchange(&w->size, MAKELONG(LOWORD(lp), HIWORD(lp)));
        return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (wp < 256) {
            InterlockedExchange(&w->down[wp], 1);
            if (!(lp & (1 << 30))) InterlockedExchange(&w->hit[wp], 1);
        }
        break;
    case WM_LBUTTONDOWN:
    InterlockedExchange(&w->mouse_down, 1);
    SetCapture(h);
    return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        InterlockedExchange(&w->mouse_down, 0);
        return 0;
    case WM_MOUSEMOVE:
        InterlockedExchange(&w->mouse_pos, (LONG)lp);
        return 0;
    case WM_MOUSEWHEEL:
        InterlockedExchangeAdd(&w->wheel, GET_WHEEL_DELTA_WPARAM(wp));
        return 0;
    case WM_KEYUP: case WM_SYSKEYUP:
        if (wp < 256) InterlockedExchange(&w->down[wp], 0);
        break;
    case WM_KILLFOCUS:
        for (int i = 0; i < 256; i++) InterlockedExchange(&w->down[i], 0);
        break;
    case WM_CLOSE:                       /* only flag it; render thread decides */
        InterlockedExchange(&w->close_requested, 1);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_ME_DESTROY:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

static unsigned __stdcall window_thread(void *arg) {
    MEWindow *w = arg;
    WNDCLASSEXA wc = { .cbSize = sizeof wc, .lpfnWndProc = wnd_proc,
                       .hInstance = GetModuleHandleA(NULL),
                       .hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW),
                       .lpszClassName = "MathEngineWindow" };
    RegisterClassExA(&wc);               /* harmless if already registered */

    RECT r = { 0, 0, w->init_w, w->init_h };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    w->hwnd = CreateWindowExA(0, wc.lpszClassName, w->title,
        WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
        r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, w);
    BOOL ok = w->hwnd != NULL;
    SetEvent(w->ready);
    if (!ok) return 1;

    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

/* ---------------- D3D11 ---------------- */

static bool create_target(MEWindow *w) {
    ID3D11Texture2D *back = NULL;
    if (FAILED(IDXGISwapChain1_GetBuffer(w->swap, 0, &IID_ID3D11Texture2D, (void **)&back)))
        return false;
    HRESULT hr = ID3D11Device_CreateRenderTargetView(w->device, (ID3D11Resource *)back, NULL, &w->rtv);
    ID3D11Texture2D_Release(back);
    if (FAILED(hr)) return false;

    D3D11_TEXTURE2D_DESC td = { .Width = w->width, .Height = w->height, .MipLevels = 1,
        .ArraySize = 1, .Format = DXGI_FORMAT_D24_UNORM_S8_UINT, .SampleDesc = { 1, 0 },
        .BindFlags = D3D11_BIND_DEPTH_STENCIL };
    ID3D11Texture2D *depth = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(w->device, &td, NULL, &depth))) return false;
    hr = ID3D11Device_CreateDepthStencilView(w->device, (ID3D11Resource *)depth, NULL, &w->dsv);
    ID3D11Texture2D_Release(depth);
    return SUCCEEDED(hr);
}

static ID3DBlob *compile(const char *entry, const char *target) {
    ID3DBlob *code = NULL, *err = NULL;
    if (FAILED(D3DCompile(SHADER, strlen(SHADER), NULL, NULL, NULL, entry, target, 0, 0, &code, &err)))
        fprintf(stderr, "Shader error: %s\n", err ? (char *)ID3D10Blob_GetBufferPointer(err) : "?");
    RELEASE(err);
    return code;
}

static bool init_d3d(MEWindow *w) {
    IDXGIFactory2 *factory = NULL;
    IDXGIFactory6 *f6 = NULL;
    IDXGIAdapter1 *adapter = NULL;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory2, (void **)&factory))) return false;

    /* prefer the discrete GPU on laptops */
    if (SUCCEEDED(IDXGIFactory2_QueryInterface(factory, &IID_IDXGIFactory6, (void **)&f6))) {
        IDXGIFactory6_EnumAdapterByGpuPreference(f6, 0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                 &IID_IDXGIAdapter1, (void **)&adapter);
        RELEASE(f6);
    }

    HRESULT hr = D3D11CreateDevice((IDXGIAdapter *)adapter,
        adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
        NULL, 0, NULL, 0, D3D11_SDK_VERSION, &w->device, NULL, &w->ctx);
    if (adapter) {
        DXGI_ADAPTER_DESC1 d;
        if (SUCCEEDED(IDXGIAdapter1_GetDesc1(adapter, &d)))
            WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, w->gpu, sizeof w->gpu - 1, NULL, NULL);
        RELEASE(adapter);
    }

    DXGI_SWAP_CHAIN_DESC1 sd = {
        .Width = w->width, .Height = w->height,
        .Format = DXGI_FORMAT_R8G8B8A8_UNORM, .SampleDesc = { 1, 0 },
        .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, .BufferCount = 2,
        .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD };
    if (SUCCEEDED(hr))
        hr = IDXGIFactory2_CreateSwapChainForHwnd(factory, (IUnknown *)w->device,
                                                  w->hwnd, &sd, NULL, NULL, &w->swap);
    if (SUCCEEDED(hr))
        IDXGIFactory2_MakeWindowAssociation(factory, w->hwnd, DXGI_MWA_NO_ALT_ENTER);
    RELEASE(factory);
    if (FAILED(hr) || !create_target(w)) return false;

    ID3DBlob *vsb = compile("vs", "vs_4_0"), *psb = compile("ps", "ps_4_0");
    bool ok = vsb && psb;
    if (ok) {
        D3D11_INPUT_ELEMENT_DESC el[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
        D3D11_RASTERIZER_DESC rd = { .FillMode = D3D11_FILL_SOLID, .CullMode = D3D11_CULL_NONE,
                                     .DepthClipEnable = TRUE };
        D3D11_BUFFER_DESC bd = { .ByteWidth = sizeof w->verts, .Usage = D3D11_USAGE_DYNAMIC,
            .BindFlags = D3D11_BIND_VERTEX_BUFFER, .CPUAccessFlags = D3D11_CPU_ACCESS_WRITE };
        D3D11_BUFFER_DESC cd = { .ByteWidth = sizeof(Transform), .Usage = D3D11_USAGE_DEFAULT,
            .BindFlags = D3D11_BIND_CONSTANT_BUFFER };
        D3D11_DEPTH_STENCIL_DESC on = { .DepthEnable = TRUE,
            .DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL, .DepthFunc = D3D11_COMPARISON_LESS_EQUAL };
        D3D11_DEPTH_STENCIL_DESC off = { .DepthEnable = FALSE };
        const void *vp = ID3D10Blob_GetBufferPointer(vsb);
        SIZE_T vn = ID3D10Blob_GetBufferSize(vsb);
        ok = SUCCEEDED(ID3D11Device_CreateVertexShader(w->device, vp, vn, NULL, &w->vs))
          && SUCCEEDED(ID3D11Device_CreatePixelShader(w->device, ID3D10Blob_GetBufferPointer(psb),
                       ID3D10Blob_GetBufferSize(psb), NULL, &w->ps))
          && SUCCEEDED(ID3D11Device_CreateInputLayout(w->device, el, 2, vp, vn, &w->layout))
          && SUCCEEDED(ID3D11Device_CreateRasterizerState(w->device, &rd, &w->raster))
          && SUCCEEDED(ID3D11Device_CreateBuffer(w->device, &bd, NULL, &w->vbo))
          && SUCCEEDED(ID3D11Device_CreateBuffer(w->device, &cd, NULL, &w->cbo))
          && SUCCEEDED(ID3D11Device_CreateDepthStencilState(w->device, &on, &w->depth_on))
          && SUCCEEDED(ID3D11Device_CreateDepthStencilState(w->device, &off, &w->depth_off));
    }
    RELEASE(vsb);
    RELEASE(psb);
    return ok;
}

/* ---------------- lifetime and frame ---------------- */

MEWindow *meInitWindow(int width, int height, const char *title) {
    MEWindow *w = calloc(1, sizeof *w);
    if (!w) return NULL;
    SetProcessDPIAware();
    w->init_w = width;
    w->init_h = height;
    w->title = title;
    w->ready = CreateEventA(NULL, TRUE, FALSE, NULL);
    if (w->ready)
        w->thread = (HANDLE)_beginthreadex(NULL, 0, window_thread, w, 0, NULL);
    if (w->thread) WaitForSingleObject(w->ready, INFINITE);
    if (!w->hwnd) { meCloseWindow(w); return NULL; }

    RECT r;
    GetClientRect(w->hwnd, &r);
    w->width = r.right;
    w->height = r.bottom;
    QueryPerformanceFrequency(&w->freq);
    QueryPerformanceCounter(&w->last);
    if (!init_d3d(w)) { meCloseWindow(w); return NULL; }
    return w;
}

void meCloseWindow(MEWindow *w) {
    if (!w) return;
    /* release D3D while the window thread is still alive */
    if (w->ctx) ID3D11DeviceContext_ClearState(w->ctx);
    RELEASE(w->vbo); RELEASE(w->raster); RELEASE(w->layout);
    RELEASE(w->ps);  RELEASE(w->vs);     RELEASE(w->rtv);
    RELEASE(w->cbo); RELEASE(w->dsv);    RELEASE(w->depth_on); RELEASE(w->depth_off);
    RELEASE(w->ivs); RELEASE(w->ilayout); RELEASE(w->cube_vb); RELEASE(w->inst_vb);
    RELEASE(w->swap); RELEASE(w->ctx);   RELEASE(w->device);
    if (w->hwnd) PostMessageA(w->hwnd, WM_ME_DESTROY, 0, 0);
    if (w->thread) {
        WaitForSingleObject(w->thread, INFINITE);
        CloseHandle(w->thread);
    }
    if (w->ready) CloseHandle(w->ready);
    free(w);
}

bool meWindowShouldClose(MEWindow *w) {
    return w->close_requested || w->pressed[ME_KEY_ESCAPE];
}

static void flush(MEWindow *w);

static void set_transform(MEWindow *w, const Transform *t, bool depth) {
    ID3D11DeviceContext_UpdateSubresource(w->ctx, (ID3D11Resource *)w->cbo, 0, NULL, t, 0, 0);
    ID3D11DeviceContext_OMSetDepthStencilState(w->ctx, depth ? w->depth_on : w->depth_off, 0);
}

static void set_2d(MEWindow *w) {
    Transform t = {{ { 1.0f / meGetAspect(w), 0, 0, 0 }, { 0, 1, 0, 0 },
                     { 0, 0, 0, 0 }, { 0, 0, 0, 1 } }};
    set_transform(w, &t, false);
}

void meBeginDrawing(MEWindow *w) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    w->dt = (float)(now.QuadPart - w->last.QuadPart) / (float)w->freq.QuadPart;
    w->last = now;
    w->count = 0;

    LONG s = w->size;
    int nw = LOWORD(s), nh = HIWORD(s);
    w->visible = nw > 0 && nh > 0;       /* false when minimised */
    if (!w->visible) return;

    if (nw != w->width || nh != w->height || !w->rtv || !w->dsv) {
        ID3D11DeviceContext_OMSetRenderTargets(w->ctx, 0, NULL, NULL);
        RELEASE(w->rtv);
        RELEASE(w->dsv);
        w->width = nw;
        w->height = nh;
        if (FAILED(IDXGISwapChain1_ResizeBuffers(w->swap, 0, nw, nh, DXGI_FORMAT_UNKNOWN, 0))
            || !create_target(w)) {
            w->visible = false;
            return;
        }
    }

    D3D11_VIEWPORT vp = { 0, 0, (float)w->width, (float)w->height, 0, 1 };
    UINT stride = sizeof(Vertex), offset = 0;
    ID3D11DeviceContext_OMSetRenderTargets(w->ctx, 1, &w->rtv, w->dsv);
    ID3D11DeviceContext_ClearDepthStencilView(w->ctx, w->dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(w->ctx, 0, 1, &w->cbo);
    ID3D11DeviceContext_RSSetViewports(w->ctx, 1, &vp);
    ID3D11DeviceContext_RSSetState(w->ctx, w->raster);
    ID3D11DeviceContext_IASetInputLayout(w->ctx, w->layout);
    ID3D11DeviceContext_IASetVertexBuffers(w->ctx, 0, 1, &w->vbo, &stride, &offset);
    ID3D11DeviceContext_VSSetShader(w->ctx, w->vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(w->ctx, w->ps, NULL, 0);
    set_2d(w);
}

void meClearBackground(MEWindow *w, MEColor c) {
    if (!w->visible) return;
    float rgba[4] = { c.r, c.g, c.b, 1.0f };
    w->count = 0;
    ID3D11DeviceContext_ClearRenderTargetView(w->ctx, w->rtv, rgba);
}

static void flush(MEWindow *w) {
    D3D11_MAPPED_SUBRESOURCE map;
    if (w->visible && w->count &&
        SUCCEEDED(ID3D11DeviceContext_Map(w->ctx, (ID3D11Resource *)w->vbo, 0,
                                          D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        memcpy(map.pData, w->verts, w->count * sizeof(Vertex));
        ID3D11DeviceContext_Unmap(w->ctx, (ID3D11Resource *)w->vbo, 0);
        ID3D11DeviceContext_IASetPrimitiveTopology(w->ctx, w->topology);
        ID3D11DeviceContext_Draw(w->ctx, w->count, 0);
    }
    w->count = 0;
}

void meEndDrawing(MEWindow *w) {
    flush(w);
    if (!w->visible || IDXGISwapChain1_Present(w->swap, 1, 0) == DXGI_STATUS_OCCLUDED)
        Sleep(10);
    for (int i = 0; i < 256; i++) {
        w->keys[i] = w->down[i] != 0;
        w->pressed[i] = InterlockedExchange(&w->hit[i], 0) != 0;
    }
    LONG p = w->mouse_pos;
    MEVec2 m = { (short)LOWORD(p), (short)HIWORD(p) };
    w->mouse_delta = (MEVec2){ m.x - w->mouse.x, m.y - w->mouse.y };
    w->mouse = m;
    w->dragging = w->mouse_down != 0;
    w->wheel_move = InterlockedExchange(&w->wheel, 0) / 120.0f;
}

/* ---------------- queries ---------------- */

int   meGetScreenWidth(const MEWindow *w)  { return w->width; }
int   meGetScreenHeight(const MEWindow *w) { return w->height; }
float meGetAspect(const MEWindow *w)    { return (float)w->width / (float)(w->height ? w->height : 1); }
float meGetFrameTime(const MEWindow *w) { return w->dt; }
const char *meGetGPUName(const MEWindow *w) { return w->gpu; }
bool meIsKeyDown(const MEWindow *w, int k)    { return k >= 0 && k < 256 && w->keys[k]; }
bool meIsKeyPressed(const MEWindow *w, int k) { return k >= 0 && k < 256 && w->pressed[k]; }
bool   meIsMouseDown(const MEWindow *w)   { return w->dragging; }
MEVec2 meGetMouseDelta(const MEWindow *w) { return w->mouse_delta; }
float  meGetMouseWheel(const MEWindow *w) { return w->wheel_move; }

/* ---------------- batching ---------------- */

static void push(MEWindow *w, D3D11_PRIMITIVE_TOPOLOGY top, const MEVec3 *p, int n, MEColor c) {
    if (w->topology != top || w->count + n > BATCH_VERTICES) flush(w);
    w->topology = top;
    for (int i = 0; i < n; i++)
        w->verts[w->count++] = (Vertex){ p[i].x, p[i].y, p[i].z, c.r, c.g, c.b };
}

void meDrawTriangle3D(MEWindow *w, MEVec3 a, MEVec3 b, MEVec3 c, MEColor col) {
    MEVec3 p[3] = { a, b, c };
    push(w, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, p, 3, col);
}

void meDrawLine3D(MEWindow *w, MEVec3 a, MEVec3 b, MEColor c) {
    MEVec3 p[2] = { a, b };
    push(w, D3D11_PRIMITIVE_TOPOLOGY_LINELIST, p, 2, c);
}

void meVertex(MEWindow *w, MEVec3 p, MEColor c) {
    push(w, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, &p, 1, c);
}

/* ---------------- 2D ---------------- */

static void tri2d(MEWindow *w, MEVec2 a, MEVec2 b, MEVec2 c, MEColor col) {
    meDrawTriangle3D(w, (MEVec3){ a.x, a.y, 0 }, (MEVec3){ b.x, b.y, 0 },
                        (MEVec3){ c.x, c.y, 0 }, col);
}

/* corner i of a regular polygon with a flat bottom edge */
static MEVec2 corner(MEVec2 o, float radius, int segments, int i) {
    float a = -PI * 0.5f - PI / segments + 2.0f * PI * i / segments;
    return (MEVec2){ o.x + cosf(a) * radius, o.y + sinf(a) * radius };
}

void meDrawLine2D(MEWindow *w, MEVec2 a, MEVec2 b, float thickness, MEColor c) {
    float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-6f) return;
    float nx = -dy / len * thickness * 0.5f, ny = dx / len * thickness * 0.5f;
    MEVec2 v1 = { a.x + nx, a.y + ny }, v2 = { a.x - nx, a.y - ny };
    MEVec2 v3 = { b.x + nx, b.y + ny }, v4 = { b.x - nx, b.y - ny };
    tri2d(w, v1, v2, v3, c);
    tri2d(w, v2, v4, v3, c);
}

void meDrawShape2D(MEWindow *w, MEVec2 o, float radius, int segments, float thickness, MEColor c) {
    if (segments < 3) return;
    for (int i = 0; i < segments; i++)
        meDrawLine2D(w, corner(o, radius, segments, i), corner(o, radius, segments, i + 1), thickness, c);
}

void meDrawShapeFilled2D(MEWindow *w, MEVec2 o, float radius, int segments, MEColor c) {
    if (segments < 3) return;
    for (int i = 0; i < segments; i++)
        tri2d(w, o, corner(o, radius, segments, i), corner(o, radius, segments, i + 1), c);
}

void meDrawAxis2D(MEWindow *w, MEColor c) {
    float a = meGetAspect(w);
    meDrawLine2D(w, (MEVec2){ -a, 0 }, (MEVec2){ a, 0 }, 0.005f, c);
    meDrawLine2D(w, (MEVec2){ 0, -1 }, (MEVec2){ 0, 1 }, 0.005f, c);
}

/* ---------------- 3D camera ---------------- */
static Transform camera_transform(const MEWindow *w, MECamera cam) {
    const float zn = 0.05f, zf = 1000.0f;
    MEVec3 f = meNorm3(meSub3(cam.target, cam.position));
    MEVec3 s = meNorm3(meCross3(f, cam.up));
    MEVec3 u = meCross3(s, f);
    float ky = 1.0f / tanf(cam.fovy * PI / 360.0f), kx = ky / meGetAspect(w);
    float q = zf / (zf - zn);
    return (Transform){{
        { s.x * kx, s.y * kx, s.z * kx, -meDot3(s, cam.position) * kx },
        { u.x * ky, u.y * ky, u.z * ky, -meDot3(u, cam.position) * ky },
        { f.x * q,  f.y * q,  f.z * q,  -meDot3(f, cam.position) * q - zn * q },
        { f.x,      f.y,      f.z,      -meDot3(f, cam.position) } }};
}

void meBeginMode3D(MEWindow *w, MECamera cam) {
    if (!w->visible) return;
    flush(w);
    Transform t = camera_transform(w, cam);
    set_transform(w, &t, true);
}

void meEndMode3D(MEWindow *w) {
    if (!w->visible) return;
    flush(w);
    set_2d(w);
}

bool meWorldTo2D(const MEWindow *w, MECamera cam, MEVec3 p, MEVec2 *out) {
    Transform t = camera_transform(w, cam);
    float v[4];
    for (int i = 0; i < 4; i++)
        v[i] = t.row[i][0] * p.x + t.row[i][1] * p.y + t.row[i][2] * p.z + t.row[i][3];
    if (v[3] <= 0.05f) return false;
    *out = (MEVec2){ v[0] / v[3] * meGetAspect(w), v[1] / v[3] };
    return true;
}

/* ---------------- 3D shapes ---------------- */

/* simple fixed directional light so solids look solid */
static MEColor shade(MEColor c, MEVec3 n) {
    float d = meDot3(meNorm3(n), meNorm3((MEVec3){ 0.4f, 1.0f, 0.6f }));
    float k = 0.35f + 0.65f * (d > 0 ? d : 0);
    return (MEColor){ c.r * k, c.g * k, c.b * k };
}

static void box_corners(MEVec3 o, MEVec3 s, MEVec3 v[8]) {
    for (int i = 0; i < 8; i++)
        v[i] = (MEVec3){ o.x + (i & 1 ? 0.5f : -0.5f) * s.x,
                         o.y + (i & 2 ? 0.5f : -0.5f) * s.y,
                         o.z + (i & 4 ? 0.5f : -0.5f) * s.z };
}

void meDrawCube(MEWindow *w, MEVec3 o, MEVec3 size, MEColor c) {
    static const int face[6][4] = { {1,3,7,5}, {0,4,6,2}, {2,6,7,3}, {0,1,5,4}, {4,5,7,6}, {0,2,3,1} };
    static const MEVec3 normal[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    MEVec3 v[8];
    box_corners(o, size, v);
    for (int i = 0; i < 6; i++) {
        MEColor col = shade(c, normal[i]);
        meDrawTriangle3D(w, v[face[i][0]], v[face[i][1]], v[face[i][2]], col);
        meDrawTriangle3D(w, v[face[i][0]], v[face[i][2]], v[face[i][3]], col);
    }
}

void meDrawCubeWires(MEWindow *w, MEVec3 o, MEVec3 size, MEColor c) {
    MEVec3 v[8];
    box_corners(o, size, v);
    for (int i = 0; i < 8; i++)
        for (int bit = 1; bit <= 4; bit <<= 1)
            if (!(i & bit)) meDrawLine3D(w, v[i], v[i | bit], c);
}

static MEVec3 sphere_dir(int ring, int slice, int rings, int slices) {
    float a = PI * ring / rings, b = 2.0f * PI * slice / slices;
    return (MEVec3){ sinf(a) * cosf(b), cosf(a), sinf(a) * sinf(b) };
}

void meDrawSphere(MEWindow *w, MEVec3 o, float radius, MEColor c) {
    enum { RINGS = 14, SLICES = 24 };
    for (int i = 0; i < RINGS; i++)
        for (int j = 0; j < SLICES; j++) {
            MEVec3 n[4] = { sphere_dir(i, j, RINGS, SLICES),     sphere_dir(i + 1, j, RINGS, SLICES),
                            sphere_dir(i + 1, j + 1, RINGS, SLICES), sphere_dir(i, j + 1, RINGS, SLICES) };
            MEVec3 p[4];
            for (int k = 0; k < 4; k++){
                p[k] = (MEVec3){ o.x + n[k].x * radius, o.y + n[k].y * radius, o.z + n[k].z * radius };
            }
            MEColor col = shade(c, meAdd3(n[0], n[2]));
            meDrawTriangle3D(w, p[0], p[1], p[2], col);
            meDrawTriangle3D(w, p[0], p[2], p[3], col);
        }
}

void meDrawGrid(MEWindow *w, int half, float spacing, MEColor c) {
    float e = half * spacing;
    for (int i = -half; i <= half; i++) {
        float t = i * spacing;
        meDrawLine3D(w, (MEVec3){ t, 0, -e }, (MEVec3){ t, 0, e }, c);
        meDrawLine3D(w, (MEVec3){ -e, 0, t }, (MEVec3){ e, 0, t }, c);
    }
}

// cubes
#define MAX_INSTANCES 100000

static bool init_cubes(MEWindow *w) {
    static const int face[6][4] = { {1,3,7,5}, {0,4,6,2}, {2,6,7,3}, {0,1,5,4}, {4,5,7,6}, {0,2,3,1} };
    static const MEVec3 normal[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    static const int order[6] = { 0, 1, 2, 0, 2, 3 };
    MEVec3 c[8];
    Vertex cube[36];
    box_corners((MEVec3){ 0, 0, 0 }, (MEVec3){ 1, 1, 1 }, c);
    for (int f = 0, n = 0; f < 6; f++) {
        float k = shade((MEColor){ 1, 1, 1 }, normal[f]).r;   /* brightness of this face */
        for (int i = 0; i < 6; i++, n++) {
            MEVec3 p = c[face[f][order[i]]];
            cube[n] = (Vertex){ p.x, p.y, p.z, k, k, k };
        }
    }

    D3D11_BUFFER_DESC cd = { .ByteWidth = sizeof cube, .Usage = D3D11_USAGE_IMMUTABLE,
        .BindFlags = D3D11_BIND_VERTEX_BUFFER };
    D3D11_SUBRESOURCE_DATA data = { .pSysMem = cube };
    D3D11_BUFFER_DESC id = { .ByteWidth = MAX_INSTANCES * sizeof(MECubeInstance),
        .Usage = D3D11_USAGE_DYNAMIC, .BindFlags = D3D11_BIND_VERTEX_BUFFER,
        .CPUAccessFlags = D3D11_CPU_ACCESS_WRITE };
    D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA,   0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA,   0 },
        { "INSTPOS",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INSTCOL",  0, DXGI_FORMAT_R32G32B32_FLOAT,    1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 } };

    ID3DBlob *vsb = compile("vsi", "vs_4_0");
    if (!vsb) return false;
    const void *vp = ID3D10Blob_GetBufferPointer(vsb);
    SIZE_T vn = ID3D10Blob_GetBufferSize(vsb);
    bool ok = SUCCEEDED(ID3D11Device_CreateVertexShader(w->device, vp, vn, NULL, &w->ivs))
           && SUCCEEDED(ID3D11Device_CreateInputLayout(w->device, el, 4, vp, vn, &w->ilayout))
           && SUCCEEDED(ID3D11Device_CreateBuffer(w->device, &cd, &data, &w->cube_vb))
           && SUCCEEDED(ID3D11Device_CreateBuffer(w->device, &id, NULL, &w->inst_vb));
    RELEASE(vsb);
    return ok;
}

void meDrawCubes(MEWindow *w, const MECubeInstance *cubes, int count) {
    if (!w->visible || count <= 0) return;
    if (!w->inst_vb && !init_cubes(w)) return;   /* set up on first use */
    if (count > MAX_INSTANCES) count = MAX_INSTANCES;
    flush(w);                                    /* draw anything waiting */

    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(ID3D11DeviceContext_Map(w->ctx, (ID3D11Resource *)w->inst_vb, 0,
                                       D3D11_MAP_WRITE_DISCARD, 0, &map))) return;
    memcpy(map.pData, cubes, count * sizeof *cubes);
    ID3D11DeviceContext_Unmap(w->ctx, (ID3D11Resource *)w->inst_vb, 0);

    ID3D11Buffer *buffers[2] = { w->cube_vb, w->inst_vb };
    UINT strides[2] = { sizeof(Vertex), sizeof(MECubeInstance) }, offsets[2] = { 0, 0 };
    ID3D11DeviceContext_IASetInputLayout(w->ctx, w->ilayout);
    ID3D11DeviceContext_IASetVertexBuffers(w->ctx, 0, 2, buffers, strides, offsets);
    ID3D11DeviceContext_IASetPrimitiveTopology(w->ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(w->ctx, w->ivs, NULL, 0);
    ID3D11DeviceContext_DrawInstanced(w->ctx, 36, count, 0, 0);

    /* put the normal drawing setup back */
    ID3D11DeviceContext_IASetInputLayout(w->ctx, w->layout);
    ID3D11DeviceContext_IASetVertexBuffers(w->ctx, 0, 1, &w->vbo, strides, offsets);
    ID3D11DeviceContext_VSSetShader(w->ctx, w->vs, NULL, 0);
}


/* ---------------- math ---------------- */

MEVec3 meAdd3(MEVec3 a, MEVec3 b) { 
    return (MEVec3){ 
        a.x + b.x, 
        a.y + b.y, 
        a.z + b.z 
    }; 
}
MEVec3 meSub3(MEVec3 a, MEVec3 b) { 
    return (MEVec3){ 
        a.x - b.x, 
        a.y - b.y, 
        a.z - b.z 
    }; 
}
float meDot3(MEVec3 a,MEVec3 b){
    return (a.x*b.x+a.y*b.y+a.z*b.z);
}
float meMag3(MEVec3 p){
    float mag = p.x*p.x + p.y*p.y + p.z*p.z;
    return sqrtf(mag);
}
MEVec3 meScale3(MEVec3 a,float b){
    return (MEVec3){
        a.x*b,a.y*b,a.z*b
    };
}
MEVec3 meNorm3(MEVec3 a) {
    float mag = meMag3(a);

    if (mag == 0.0f)
        return (MEVec3){0};

    return meScale3(a, 1.0f / mag);
}
MEVec3 meCross3(MEVec3 a, MEVec3 b) {
    return (MEVec3){
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}
float meDist3(MEVec3 a, MEVec3 b) {
    float x = b.x - a.x;
    float y = b.y - a.y;
    float z = b.z - a.z;
    return sqrtf(x * x + y * y + z * z);
}

MEVec3 meRotateY(MEVec3 o, MEVec3 p, float angle) {
    float c = cosf(angle), s = sinf(angle);
    float x = p.x - o.x, z = p.z - o.z;
    return (MEVec3){ x * c + z * s + o.x, p.y, -x * s + z * c + o.z };
}

float meRandom_f(float min, float max) {
    return min + (float)rand() / (float)RAND_MAX * (max - min);
}

//2d vectors
MEVec2 meAdd2(MEVec2 a, MEVec2 b) {
    return (MEVec2){
        a.x + b.x,
        a.y + b.y
    };
}

MEVec2 meSub2(MEVec2 a, MEVec2 b) {
    return (MEVec2){
        a.x - b.x,
        a.y - b.y
    };
}

float meDot2(MEVec2 a, MEVec2 b) {
    return (a.x * b.x + a.y * b.y);
}

float meMag2(MEVec2 p) {
    return sqrtf(p.x * p.x + p.y * p.y);
}

MEVec2 meScale2(MEVec2 a, float b) {
    return (MEVec2){
        a.x * b,
        a.y * b
    };
}

float meDist2(MEVec2 a, MEVec2 b) {
    float x = b.x - a.x;
    float y = b.y - a.y;
    return sqrtf(x * x + y * y);
}

MEVec2 meNorm2(MEVec2 a) {
    float mag = meMag2(a);
    if (mag == 0.0f)
        return (MEVec2){ 0 };
    return meScale2(a, 1.0f / mag);
}

/* 2D cross product (returns the signed z-component / area of the parallelogram) */
float meCross2(MEVec2 a, MEVec2 b) {
    return (a.x * b.y - a.y * b.x);
}

/* rotates p counter-clockwise around centre by angle (in radians) */
MEVec2 meRotate2(MEVec2 centre, MEVec2 p, float angle) {
    float c = cosf(angle), s = sinf(angle);
    float x = p.x - centre.x, y = p.y - centre.y;
    return (MEVec2){
        x * c - y * s + centre.x,
        x * s + y * c + centre.y
    };
}
