#include "presentation/overlay/overlay.h"

#include "infrastructure/log.h"
#include "presentation/overlay/input_hook.h"
#include "presentation/overlay/overlay_ui.h"
#include "presentation/overlay/present_hook.h"
#include "shared/ipc.h"

#include <windows.h>

#include <d3d11.h>
#include <dxgi1_2.h>

#include <backends/imgui_impl_dx11.h>
#include <backends/imgui_impl_win32.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <mutex>

// Declarada em imgui_impl_win32.cpp dentro de "#if 0".
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace aa {

namespace {

// Tudo que os hooks (funcoes soltas) precisam ver. Vive o tempo da DLL (fixada na memoria depois do desvio).
struct Hooks {
    presenthook::PresentFn origPresent = nullptr;
    presenthook::Present1Fn origPresent1 = nullptr;
    bool installed = false; // escrito pela thread de instalacao; lido depois do join dela
    std::atomic<int> inflight{0};
    std::atomic<bool> failed{false};
    std::atomic<bool> shuttingDown{false};
    std::atomic<unsigned long long> lastFrameMs{0}; // GetTickCount64 do ultimo Present que passou por nos
    bool refusalLogged = false;                    // thread de render

    // ImGui + janela. Protegidos por mtx (WndProc e render rodam em threads diferentes).
    std::recursive_mutex mtx;
    std::atomic<bool> imguiReady{false};
    bool leftDown = false; // thread de render: ultimo estado do botao esquerdo entregue ao ImGui
    bool ownCursor = false;  // o ponteiro do painel e movido pelo DirectInput (thread de render, como os abaixo)
    ImVec2 cursor{0.0f, 0.0f};
    std::deque<bool> clicks; // mudancas do botao que ainda faltam entregar
    HWND hwnd = nullptr;
    WNDPROC origWndProc = nullptr;
    bool unicodeWindow = true;
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *context = nullptr;
    IDXGISwapChain *swap = nullptr; // a swap chain da janela do jogo (as outras sao ignoradas)
    ui::Fonts fonts;
    ui::Context uiCtx;
    float fontScale = 0.0f;
    bool wasOpen = false; // thread de render: o painel estava aberto no quadro anterior
};

Hooks g;

thread_local bool tlInPresent = false;

struct InflightGuard {
    InflightGuard() { ++g.inflight; }
    ~InflightGuard() { --g.inflight; }
};

// ------------------------------------------------------------------ janela do jogo (mouse/teclado)

bool isRawMouseButtonUp(HRAWINPUT h) {
    RAWINPUT ri{};
    UINT size = sizeof(ri);
    if (GetRawInputData(h, RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) return true;
    if (ri.header.dwType != RIM_TYPEMOUSE) return true; // teclado/HID: segue para o jogo
    constexpr USHORT kUps = RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP |
                            RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP;
    return (ri.data.mouse.usButtonFlags & kUps) != 0;
}

LRESULT callOriginal(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g.unicodeWindow) return CallWindowProcW(g.origWndProc, h, m, w, l);
    return CallWindowProcA(g.origWndProc, h, m, w, l);
}

LRESULT defProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    return g.unicodeWindow ? DefWindowProcW(h, m, w, l) : DefWindowProcA(h, m, w, l);
}

LRESULT gameWndProcImpl(HWND h, UINT m, WPARAM w, LPARAM l) {
    Overlay &ov = Overlay::instance();
    if (!ov.isOpen() || !g.imguiReady || g.shuttingDown.load()) return callOriginal(h, m, w, l);

    {
        std::lock_guard<std::recursive_mutex> lk(g.mtx);
        ImGui_ImplWin32_WndProcHandler(h, m, w, l);
    }

    switch (m) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        // Esc fecha; setas, Tab e Ctrl+S sao a alternativa ao mouse. O resto nao chega ao jogo.
        if (w == VK_ESCAPE) ov.close();
        else if (w == VK_UP) g.uiCtx.keyNav.fetch_add(-1);
        else if (w == VK_DOWN) g.uiCtx.keyNav.fetch_add(1);
        else if (w == VK_LEFT) g.uiCtx.keyAdjust.fetch_add(-1);
        else if (w == VK_RIGHT) g.uiCtx.keyAdjust.fetch_add(1);
        else if (w == VK_TAB) g.uiCtx.keyTab.store((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        else if (w == 'S' && (GetKeyState(VK_CONTROL) & 0x8000)) g.uiCtx.keySave.store(true);
        return 0;
    case WM_CHAR:
    case WM_SYSCHAR:
    case WM_DEADCHAR:
    case WM_UNICHAR:
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONDBLCLK:
    case WM_MOUSEMOVE:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        return 0;
    case WM_INPUT:
        // Movimento/clique do mouse nao chegam ao jogo; soltar de botao e teclado passam, para
        // nao deixar tecla ou botao "preso" no jogo.
        if (!isRawMouseButtonUp(reinterpret_cast<HRAWINPUT>(l))) return defProc(h, m, w, l);
        break;
    case WM_SETCURSOR:
        SetCursor(nullptr); // o ImGui desenha o proprio cursor
        return TRUE;
    default:
        break;
    }
    return callOriginal(h, m, w, l);
}

void logFailure(const char *where, bool cppException);
int recordSeh(EXCEPTION_POINTERS *info);

LRESULT guardedWndProc(HWND h, UINT m, WPARAM w, LPARAM l, bool &cppException) {
    try {
        return gameWndProcImpl(h, m, w, l);
    } catch (...) {
        cppException = true;
        return callOriginal(h, m, w, l);
    }
}

// Roda na thread da janela do jogo: qualquer falha nossa desliga o painel e devolve a mensagem ao jogo,
// em vez de derrubar o processo.
LRESULT CALLBACK gameWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    bool cppException = false;
    __try {
        const LRESULT r = guardedWndProc(h, m, w, l, cppException);
        if (!cppException) return r;
    } __except (recordSeh(GetExceptionInformation())) {
    }
    g.failed = true;
    Overlay::instance().close();
    logFailure("tratamento de teclado/mouse", cppException);
    return callOriginal(h, m, w, l);
}

void subclassWindow(HWND hwnd) {
    if (g.origWndProc) return;
    g.unicodeWindow = IsWindowUnicode(hwnd) != FALSE;
    const LONG_PTR proc = reinterpret_cast<LONG_PTR>(&gameWndProc);
    LONG_PTR prev = g.unicodeWindow ? SetWindowLongPtrW(hwnd, GWLP_WNDPROC, proc)
                                    : SetWindowLongPtrA(hwnd, GWLP_WNDPROC, proc);
    g.origWndProc = reinterpret_cast<WNDPROC>(prev);
}

void unsubclassWindow() {
    if (!g.origWndProc || !g.hwnd) return;
    const LONG_PTR now = g.unicodeWindow ? GetWindowLongPtrW(g.hwnd, GWLP_WNDPROC) : GetWindowLongPtrA(g.hwnd, GWLP_WNDPROC);
    if (now == reinterpret_cast<LONG_PTR>(&gameWndProc)) {
        const LONG_PTR orig = reinterpret_cast<LONG_PTR>(g.origWndProc);
        if (g.unicodeWindow) SetWindowLongPtrW(g.hwnd, GWLP_WNDPROC, orig);
        else SetWindowLongPtrA(g.hwnd, GWLP_WNDPROC, orig);
        g.origWndProc = nullptr;
    }
    // Se outro programa se pendurou depois de nos, nao da para sair da cadeia: o proc continua
    // existindo e so repassa (shuttingDown).
}

// ------------------------------------------------------------------ ImGui

void releaseImGui() {
    if (!g.imguiReady) return;
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (g.context) g.context->Release();
    if (g.device) g.device->Release();
    g.context = nullptr;
    g.device = nullptr;
    g.swap = nullptr;
    g.imguiReady = false;
    g.fontScale = 0.0f;
}

float scaleFor(HWND hwnd) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float h = static_cast<float>(rc.bottom - rc.top);
    // Um pouco maior que o app externo: o painel e lido de longe, sentado no banco do caminhao.
    return std::clamp(h / 1080.0f * 1.15f, 0.7f, 3.5f);
}

// Janela principal do jogo: a swap chain que aponta para uma janela visivel deste processo.
bool isGameSwapChain(IDXGISwapChain *swap, HWND &hwnd) {
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swap->GetDesc(&desc)) || !desc.OutputWindow) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(desc.OutputWindow, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(desc.OutputWindow)) return false;
    if (desc.BufferDesc.Width < 640 || desc.BufferDesc.Height < 360) return false;
    hwnd = desc.OutputWindow;
    return true;
}

// Painel aberto e nada na tela: o motivo vai para o log, uma vez so.
void logRefusal(IDXGISwapChain *swap, const char *why) {
    if (g.refusalLogged) return;
    g.refusalLogged = true;
    DXGI_SWAP_CHAIN_DESC desc{};
    swap->GetDesc(&desc);
    log::warn("Painel no jogo: nao desenhei (%s; janela %p, %ux%u).", why, static_cast<void *>(desc.OutputWindow),
              desc.BufferDesc.Width, desc.BufferDesc.Height);
}

bool ensureImGui(IDXGISwapChain *swap) {
    ID3D11Device *dev = nullptr;
    if (FAILED(swap->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void **>(&dev))) || !dev) {
        logRefusal(swap, "a swap chain nao e DirectX 11");
        return false;
    }

    if (g.imguiReady && (g.device != dev || g.swap != swap)) {
        // Outra swap chain: so a primeira valida e nossa. Dispositivo novo (troca de video): recomeca.
        if (g.device == dev) {
            dev->Release();
            return false;
        }
        releaseImGui();
    }
    if (!g.imguiReady) {
        HWND hwnd = nullptr;
        if (!isGameSwapChain(swap, hwnd)) {
            logRefusal(swap, "nao e a janela do jogo");
            dev->Release();
            return false;
        }
        ID3D11DeviceContext *ctx = nullptr;
        dev->GetImmediateContext(&ctx);
        if (!ctx) {
            dev->Release();
            return false;
        }
        // Cada etapa vai para o log: se o jogo cair aqui, a ultima linha mostra onde.
        DXGI_SWAP_CHAIN_DESC desc{};
        swap->GetDesc(&desc);
        log::info("Painel no jogo: iniciando o ImGui (janela %p, %ux%u, formato %d, buffers %u, efeito %d).",
                  static_cast<void *>(hwnd), desc.BufferDesc.Width, desc.BufferDesc.Height,
                  static_cast<int>(desc.BufferDesc.Format), desc.BufferCount, static_cast<int>(desc.SwapEffect));
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.MouseDrawCursor = true;
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        ImGui::StyleColorsLight();
        g.hwnd = hwnd;
        const float scale = scaleFor(hwnd);
        g.fonts = ui::loadFonts(scale);
        g.fontScale = scale;
        log::info("Painel no jogo: fontes carregadas (Segoe UI: %s).", g.fonts.unicode ? "sim" : "nao");
        if (!ImGui_ImplWin32_Init(hwnd) || !ImGui_ImplDX11_Init(dev, ctx)) {
            log::error("Painel no jogo: o ImGui nao iniciou (Win32/DX11).");
            ImGui::DestroyContext();
            ctx->Release();
            dev->Release();
            return false;
        }
        subclassWindow(hwnd);
        g.device = dev; // fica com a referencia do GetDevice
        g.context = ctx;
        g.swap = swap;
        g.imguiReady = true;
        log::info("Painel no jogo: pronto (janela %p).", static_cast<void *>(hwnd));
        return true;
    }
    dev->Release();
    return true;
}

// Com o DirectInput o clique nao chega como mensagem na janela do jogo: le o botao direto. So manda quando
// muda, para nao brigar com as mensagens quando elas chegam.
void pollMouseButton() {
    const int left = GetSystemMetrics(SM_SWAPBUTTON) != 0 ? VK_RBUTTON : VK_LBUTTON;
    const bool down = GetForegroundWindow() == g.hwnd && (GetAsyncKeyState(left) & 0x8000) != 0;
    if (down == g.leftDown) return;
    g.leftDown = down;
    ImGui::GetIO().AddMouseButtonEvent(0, down);
}

// O jogo prende o cursor do Windows no centro da tela: quando ele le o mouse pelo DirectInput, o ponteiro do
// painel e nosso. Chamada logo depois do NewFrame do backend, antes do NewFrame do ImGui.
void feedMouse() {
    input::MouseMotion motion;
    if (!inputhook::takeMouse(motion)) {
        pollMouseButton();
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    if (!g.ownCursor) {
        g.ownCursor = true;
        g.cursor = ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    }
    g.cursor.x = std::clamp(g.cursor.x + static_cast<float>(motion.dx), 0.0f, io.DisplaySize.x - 1.0f);
    g.cursor.y = std::clamp(g.cursor.y + static_cast<float>(motion.dy), 0.0f, io.DisplaySize.y - 1.0f);
    g.clicks.insert(g.clicks.end(), motion.clicks.begin(), motion.clicks.end());

    io.ClearEventsQueue(); // a posicao e os cliques que vieram do Windows nao valem
    io.AddMousePosEvent(g.cursor.x, g.cursor.y);
    if (motion.wheel != 0) io.AddMouseWheelEvent(0.0f, static_cast<float>(motion.wheel) / WHEEL_DELTA);
    if (!g.clicks.empty()) { // uma mudanca por quadro: apertar e soltar no mesmo quadro nao viraria clique
        g.leftDown = g.clicks.front();
        g.clicks.pop_front();
        io.AddMouseButtonEvent(0, g.leftDown);
    }
}

// Lido pelo desvio do DirectInput, na thread do jogo: o painel esta na tela?
bool blocksGameInput() { return Overlay::instance().isOpen() && g.imguiReady.load() && !g.shuttingDown.load(); }

// Desenha o painel por cima do quadro, na thread de render. Sem objetos com destrutor (SEH fora).
void renderFrame(IDXGISwapChain *swap) {
    std::lock_guard<std::recursive_mutex> lk(g.mtx);
    if (!ensureImGui(swap)) return;
    if (swap != g.swap) return;

    const float scale = scaleFor(g.hwnd);
    if (std::fabs(scale - g.fontScale) > 0.04f) {
        ImGui_ImplDX11_InvalidateDeviceObjects();
        g.fonts = ui::loadFonts(scale);
        g.fontScale = scale;
    }

    PanelHost *host = Overlay::instance().host();
    if (!host) return;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    feedMouse();
    ImGui::NewFrame();
    ui::draw(host->snapshot(), *host, g.uiCtx, g.fonts, g.fontScale);
    ImGui::Render();

    ID3D11Texture2D *back = nullptr;
    if (SUCCEEDED(swap->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&back))) && back) {
        ID3D11RenderTargetView *rtv = nullptr;
        if (SUCCEEDED(g.device->CreateRenderTargetView(back, nullptr, &rtv)) && rtv) {
            g.context->OMSetRenderTargets(1, &rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            rtv->Release();
        }
        back->Release();
    }

    if (g.uiCtx.closeRequested) {
        g.uiCtx.closeRequested = false;
        Overlay::instance().close();
    }
}

// Codigo e endereco da ultima falha do Windows (SEH) pegada nos nossos desvios, para o log.
std::atomic<unsigned long> lastSehCode{0};
std::atomic<const void *> lastSehAddress{nullptr};

int recordSeh(EXCEPTION_POINTERS *info) {
    if (info && info->ExceptionRecord) {
        lastSehCode = info->ExceptionRecord->ExceptionCode;
        lastSehAddress = info->ExceptionRecord->ExceptionAddress;
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void logFailure(const char *where, bool cppException) {
    if (cppException) {
        log::error("Painel no jogo: excecao C++ em %s.", where);
    } else {
        log::error("Painel no jogo: falha do Windows em %s (codigo 0x%08lX, endereco %p).", where,
                   lastSehCode.load(), lastSehAddress.load());
    }
}

// Excecao C++ nao e pega por __except; o try/catch fica separado para o __try nao misturar com destrutores.
bool renderGuarded(IDXGISwapChain *swap, bool &cppException) {
    try {
        renderFrame(swap);
        return true;
    } catch (...) {
        cppException = true;
        return false;
    }
}

bool renderSafe(IDXGISwapChain *swap, bool &cppException) {
    __try {
        return renderGuarded(swap, cppException);
    } __except (recordSeh(GetExceptionInformation())) {
        return false;
    }
}

// Painel acabou de fechar (Esc, atalho, botao): manda o que ficou pendente de um controle arrastado.
void flushPending() {
    std::lock_guard<std::recursive_mutex> lk(g.mtx);
    PanelHost *host = Overlay::instance().host();
    inputhook::resetMouse();
    g.ownCursor = false;
    g.clicks.clear();
    if (g.imguiReady && g.leftDown) { // fechou com o botao apertado: nao deixa preso para a proxima vez
        g.leftDown = false;
        ImGui::GetIO().AddMouseButtonEvent(0, false);
    }
    if (g.imguiReady && host) ui::flush(*host, g.uiCtx);
}

void maybeRender(IDXGISwapChain *swap, UINT flags) {
    if (g.shuttingDown.load() || (flags & DXGI_PRESENT_TEST)) return;
    if (g.lastFrameMs.exchange(GetTickCount64()) == 0) log::info("Painel no jogo: recebendo os quadros do jogo.");
    if (g.failed.load()) return;
    if (!Overlay::instance().isOpen()) {
        if (g.wasOpen) {
            g.wasOpen = false;
            flushPending();
        }
        return;
    }
    g.wasOpen = true;
    bool cppException = false;
    if (!renderSafe(swap, cppException)) {
        g.failed = true;
        Overlay::instance().close();
        logFailure("desenho do painel", cppException);
        log::error("Painel no jogo: desligado nesta sessao.");
    }
}

HRESULT STDMETHODCALLTYPE presentHook(IDXGISwapChain *swap, UINT sync, UINT flags) {
    InflightGuard guard;
    const bool outer = !tlInPresent;
    if (outer) {
        tlInPresent = true;
        maybeRender(swap, flags);
    }
    const HRESULT hr = g.origPresent(swap, sync, flags);
    if (outer) tlInPresent = false;
    return hr;
}

HRESULT STDMETHODCALLTYPE present1Hook(IDXGISwapChain1 *swap, UINT sync, UINT flags,
                                       const DXGI_PRESENT_PARAMETERS *params) {
    InflightGuard guard;
    const bool outer = !tlInPresent;
    if (outer) {
        tlInPresent = true;
        maybeRender(swap, flags);
    }
    const HRESULT hr = g.origPresent1(swap, sync, flags, params);
    if (outer) tlInPresent = false;
    return hr;
}

// Os outros plugins que desviam o DirectX (ex.: multiplayer) copiam o Present e so depois gravam o gancho
// deles; se o nosso entrar no meio, o deles o apaga e o painel nunca desenha. Esperar resolve a ordem.
constexpr DWORD kHookDelayMs = 10000;
// O jogo desenha sem parar, ate no menu e na pausa: sem quadro por este tempo, o desvio nao esta valendo.
constexpr unsigned long long kFrameTimeoutMs = 3000;

DWORD hookDelayMs() {
    wchar_t text[16] = {};
    if (GetEnvironmentVariableW(ipc::kHookDelayEnv, text, 16) > 0) return static_cast<DWORD>(_wtoi(text));
    return kHookDelayMs;
}

// Teste (fake_game --overlay): o painel abre sozinho assim que o desvio vale.
bool openedByTest() {
    wchar_t testMode[8] = {};
    return GetEnvironmentVariableW(ipc::kOverlayTestEnv, testMode, 8) > 0 && testMode[0] == L'1';
}

} // namespace

// ------------------------------------------------------------------ Overlay

Overlay &Overlay::instance() {
    static Overlay *inst = new Overlay; // de proposito nunca destruido (ver overlay.h)
    return *inst;
}

bool Overlay::blockedByMultiplayer() {
    // TruckersMP: nada de hook de video (risco de banimento). Convoy (SCS) pode.
    return GetModuleHandleW(L"core_ets2mp.dll") != nullptr || GetModuleHandleW(L"core_atsmp.dll") != nullptr;
}

void Overlay::configure(bool enabled, PanelHost *host) {
    host_ = host;
    enabled_ = enabled;
    if (!enabled) {
        close();
        return;
    }
    if (started_.exchange(true)) return;
    if (blockedByMultiplayer()) {
        log::warn("Painel no jogo: desligado no TruckersMP. Usando o app externo.");
        return;
    }
    g.shuttingDown = false;
    if (g.installed) { // o jogo recarregou o plugin: o desvio continuou no lugar
        hooked_ = true;
        log::info("Painel no jogo: desvio ja instalado, reaproveitado.");
        if (openedByTest()) open_ = true;
        return;
    }
    installThread_ = std::thread([this] {
        for (DWORD left = hookDelayMs(); left > 0 && !g.shuttingDown.load(); left -= std::min<DWORD>(left, 50)) {
            Sleep(std::min<DWORD>(left, 50));
        }
        if (g.shuttingDown.load()) return;
        const presenthook::Installed done =
            presenthook::install(&presentHook, &g.origPresent, &present1Hook, &g.origPresent1);
        if (!done.present && !done.present1) {
            log::warn("Painel no jogo: nao consegui instalar o desvio do Present (o jogo esta em DX11?). "
                      "Usando o app externo.");
            return;
        }
        g.installed = true;
        hooked_ = true;
        log::info("Painel no jogo: instalado (Present%s%s).", done.present ? "" : " sem Present",
                  done.present1 ? " + Present1" : "");
        if (!inputhook::install(&blocksGameInput)) {
            log::warn("Painel no jogo: nao consegui bloquear o mouse/teclado do jogo (DirectInput).");
        }
        if (openedByTest()) open_ = true;
    });
}

void Overlay::shutdown() {
    enabled_ = false;
    open_ = false;
    g.shuttingDown = true;
    if (installThread_.joinable()) installThread_.join();
    // O desvio fica (ver present_hook.h): com shuttingDown os hooks so repassam o quadro.
    hooked_ = false;
    started_ = false;
    // Espera quem ainda estiver dentro dos nossos hooks (antes de o host ser destruido).
    for (int i = 0; i < 200 && g.inflight.load() > 0; ++i) Sleep(5);
    // Se um erro de SEH interrompeu o desenho com o mutex preso, nao trava o fechamento do jogo.
    std::unique_lock<std::recursive_mutex> lk(g.mtx, std::try_to_lock);
    if (lk.owns_lock()) {
        if (g.imguiReady && host_.load()) ui::flush(*host_.load(), g.uiCtx);
        unsubclassWindow();
        releaseImGui();
    }
    host_ = nullptr; // o host (AppBridge) pode ser destruido a partir daqui
}

bool Overlay::active() const {
    if (!hooked_.load() || !enabled_.load() || blockedByMultiplayer()) return false;
    const unsigned long long last = g.lastFrameMs.load();
    if (last != 0 && GetTickCount64() - last < kFrameTimeoutMs) return true;
    log::warn("Painel no jogo: os quadros do jogo nao chegam (outro programa regravou o Present?). "
              "Usando o app externo.");
    return false;
}

void Overlay::toggle() {
    if (!active() || g.failed.load()) return;
    const bool now = !open_.load();
    if (now) {
        g.uiCtx.keyNav = 0;
        g.uiCtx.keyAdjust = 0;
        g.uiCtx.keyTab = 0;
        g.uiCtx.keySave = false;
        g.uiCtx.messageArmed = false;
    }
    open_ = now;
    log::info("Painel no jogo: %s pelo atalho.", now ? "aberto" : "fechado");
}

void Overlay::close() { open_ = false; }

} // namespace aa
