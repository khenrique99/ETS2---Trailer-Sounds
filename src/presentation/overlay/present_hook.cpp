#include "presentation/overlay/present_hook.h"

#include <MinHook.h>
#include <d3d11.h>

namespace aa::presenthook {

namespace {

// Posicoes na vtable de IDXGISwapChain / IDXGISwapChain1 (IUnknown 0-2, IDXGIObject 3-6,
// IDXGIDeviceSubObject 7, IDXGISwapChain 8..17, IDXGISwapChain1 18..).
constexpr int kSlotPresent = 8;
constexpr int kSlotPresent1 = 22;

struct Targets {
    void *present = nullptr;
    void *present1 = nullptr;
};

// Cria uma swap chain descartavel (janela escondida) so para ler os enderecos das funcoes no dxgi.dll.
Targets findTargets() {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"TrailerSoundsDummyDx";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 16, 16, nullptr, nullptr,
                                wc.hInstance, nullptr);
    Targets targets;
    if (hwnd) {
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 1;
        sd.BufferDesc.Width = 16;
        sd.BufferDesc.Height = 16;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hwnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        IDXGISwapChain *sc = nullptr;
        ID3D11Device *dev = nullptr;
        ID3D11DeviceContext *ctx = nullptr;
        D3D_FEATURE_LEVEL level{};
        const D3D_DRIVER_TYPE types[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
        for (D3D_DRIVER_TYPE t : types) {
            if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, t, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd,
                                                        &sc, &dev, &level, &ctx))) {
                break;
            }
        }
        if (sc) {
            void **vtable = *reinterpret_cast<void ***>(sc);
            targets.present = vtable[kSlotPresent];
            targets.present1 = vtable[kSlotPresent1];
            sc->Release();
        }
        if (ctx) ctx->Release();
        if (dev) dev->Release();
        DestroyWindow(hwnd);
    }
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return targets;
}

bool pinThisModule() {
    HMODULE self = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCWSTR>(&pinThisModule), &self) != FALSE;
}

bool hook(void *target, void *detour, void **original) {
    return target && MH_CreateHook(target, detour, original) == MH_OK && MH_EnableHook(target) == MH_OK;
}

} // namespace

Installed install(PresentFn detour, PresentFn *original, Present1Fn detour1, Present1Fn *original1) {
    Installed done;
    const Targets targets = findTargets();
    if (!targets.present && !targets.present1) return done;
    if (!pinThisModule()) return done;
    const MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) return done;
    done.present = hook(targets.present, reinterpret_cast<void *>(detour), reinterpret_cast<void **>(original));
    done.present1 = hook(targets.present1, reinterpret_cast<void *>(detour1), reinterpret_cast<void **>(original1));
    return done;
}

} // namespace aa::presenthook
