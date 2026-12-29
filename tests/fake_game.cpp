// "Jogo falso": carrega a DLL do plugin pelo SDK de telemetria, simula pedal/velocidade e
// conversa com o plugin como o app faria (command.txt / status.json). Roda sem o ETS2.
// Uso: fake_game <caminho da trailer_sounds.dll> --selftest
//      fake_game <caminho da trailer_sounds.dll> --overlay <foto.bmp> [--mouse]   (painel dentro do jogo; precisa de tela;
//        --mouse leva o cursor real ate os controles por uns instantes)
#include "json.h"
#include "infrastructure/scs_sdk_min.h"
#include "shared/ipc.h"

#define DIRECTINPUT_VERSION 0x0800
#include <MinHook.h>
#include <windows.h>

#include <d3d11.h>
#include <dinput.h>
#include <dxgi1_2.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void check(bool cond, const char *what, int line) {
    if (!cond) {
        ++g_failures;
        std::printf("FALHOU (linha %d): %s\n", line, what);
    }
}
#define CHECK(c) check((c), #c, __LINE__)

// ---- o "jogo": guarda o que o plugin registrou
std::map<scs_event_t, scs_telemetry_event_callback_t> g_events;
struct ChannelReg {
    scs_telemetry_channel_callback_t callback;
    scs_context_t context;
};
std::map<std::string, ChannelReg> g_channels;
std::string g_log;
std::mutex g_logMutex; // as threads do plugin tambem logam

void gameLog(const scs_log_type_t, const scs_string_t message) {
    std::lock_guard<std::mutex> lock(g_logMutex);
    g_log += message;
    g_log += '\n';
}

bool waitLog(const char *text) {
    for (int i = 0; i < 100; ++i) {
        {
            std::lock_guard<std::mutex> lock(g_logMutex);
            if (g_log.find(text) != std::string::npos) return true;
        }
        Sleep(50);
    }
    return false;
}
scs_result_t registerEvent(const scs_event_t e, const scs_telemetry_event_callback_t cb, const scs_context_t) {
    g_events[e] = cb;
    return SCS_RESULT_ok;
}
scs_result_t unregisterEvent(const scs_event_t) { return SCS_RESULT_ok; }
scs_result_t registerChannel(const scs_string_t name, const scs_u32_t, const scs_value_type_t,
                             const scs_u32_t, const scs_telemetry_channel_callback_t cb, const scs_context_t ctx) {
    g_channels[name] = {cb, ctx};
    return SCS_RESULT_ok;
}
scs_result_t unregisterChannel(const scs_string_t, const scs_u32_t, const scs_value_type_t) { return SCS_RESULT_ok; }

void setChannel(const char *name, float value) {
    const ChannelReg &c = g_channels[name];
    scs_value_t v{};
    v.type = SCS_VALUE_TYPE_float;
    v.value_float = value;
    c.callback(name, SCS_U32_NIL, &v, c.context);
}

void setBoolChannel(const char *name, bool value) {
    const ChannelReg &c = g_channels[name];
    scs_value_t v{};
    v.type = SCS_VALUE_TYPE_bool;
    v.value_bool = value ? 1 : 0;
    c.callback(name, SCS_U32_NIL, &v, c.context);
}

void fire(scs_event_t e) {
    if (g_events.count(e)) g_events[e](e, nullptr, nullptr);
}

void frames(int n) {
    for (int i = 0; i < n; ++i) {
        fire(SCS_TELEMETRY_EVENT_frame_end);
        Sleep(16);
    }
}

// ---- conversa com o plugin
bool readStatus(aa::json::Value &out) {
    std::string text;
    return aa::ipc::readAll(aa::ipc::statusPath(), text) && aa::json::parse(text, out);
}

long long g_seq = 0;
void sendCommand(const std::string &action) {
    std::string text;
    aa::ipc::readAll(aa::ipc::commandPath(), text);
    text += std::to_string(++g_seq) + " " + action + "\n";
    aa::ipc::writeAtomic(aa::ipc::commandPath(), text);
}

// Espera o plugin responder o comando (ele publica a cada 50 ms quando ha comando).
bool waitReply(long long seq, aa::json::Value &status) {
    for (int i = 0; i < 100; ++i) {
        Sleep(50);
        frames(1); // o jogo consome as configuracoes novas no frame_end
        if (readStatus(status) && status["last_command"]["seq"].asInt(0) >= seq) return true;
    }
    return false;
}

const aa::json::Value *findField(const aa::json::Value &status, const std::string &id) {
    static aa::json::Value holder;
    const aa::json::Value &fields = status["fields"];
    for (size_t i = 0; i < fields.size(); ++i) {
        if (fields[i]["id"].asString() == id) {
            holder = fields[i];
            return &holder;
        }
    }
    return nullptr;
}

std::wstring makeTempDir() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"aa_selftest_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

using InitFn = scs_result_t (*)(scs_u32_t, const scs_telemetry_init_params_v100_t *);
using ShutdownFn = void (*)();

scs_telemetry_init_params_v100_t makeParams() {
    scs_telemetry_init_params_v100_t params{};
    params.common.game_name = "Fake";
    params.common.game_id = "fake";
    params.common.log = gameLog;
    params.register_for_event = registerEvent;
    params.unregister_from_event = unregisterEvent;
    params.register_for_channel = registerChannel;
    params.unregister_from_channel = unregisterChannel;
    return params;
}

// ---- o desvio do Present e os outros overlays
// Swap chain do "jogo", numa janela escondida, para ver o que o plugin faz com o DirectX.
struct GameSwapChain {
    HWND hwnd = nullptr;
    IDXGISwapChain *swap = nullptr;
    ID3D11Device *device = nullptr;

    bool create() {
        hwnd = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 1;
        sd.BufferDesc.Width = 64;
        sd.BufferDesc.Height = 64;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hwnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        for (D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
            if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd,
                                                        &swap, &device, nullptr, nullptr))) {
                return true;
            }
        }
        return false;
    }
    void *slot(int index) const { return (*reinterpret_cast<void ***>(swap))[index]; }
    bool present() const { return SUCCEEDED(swap->Present(0, 0)); }
};
constexpr int kSlotPresent = 8;
constexpr int kSlotPresent1 = 22;

// "Outro overlay" na mesma cadeia do Present (como um mod de multiplayer).
using PresentFn = HRESULT(STDMETHODCALLTYPE *)(IDXGISwapChain *, UINT, UINT);
PresentFn g_otherNext = nullptr;
int g_otherCalls = 0;
HRESULT STDMETHODCALLTYPE otherOverlayPresent(IDXGISwapChain *swap, UINT sync, UINT flags) {
    ++g_otherCalls;
    return g_otherNext(swap, sync, flags);
}

// Como o mod de multiplayer: copia o Present antes de o plugin ligar e so grava o gancho um pouco depois.
bool prepareOtherOverlay(void *target) {
    return MH_Initialize() == MH_OK && MH_CreateHook(target, reinterpret_cast<void *>(&otherOverlayPresent),
                                                     reinterpret_cast<void **>(&g_otherNext)) == MH_OK;
}

// Devolve true se o desvio foi instalado com o outro overlay na cadeia (para conferir depois do descarregamento).
bool selftest(HMODULE dll, const GameSwapChain &game) {
    auto init = reinterpret_cast<InitFn>(GetProcAddress(dll, "scs_telemetry_init"));
    auto shutdown = reinterpret_cast<ShutdownFn>(GetProcAddress(dll, "scs_telemetry_shutdown"));
    CHECK(init && shutdown);
    // Espera curta para o desvio (no jogo sao 10 s); so vale se o teste nao a definiu por fora.
    if (GetEnvironmentVariableW(aa::ipc::kHookDelayEnv, nullptr, 0) == 0) SetEnvironmentVariableW(aa::ipc::kHookDelayEnv, L"800");
    if (!init || !shutdown) return false;

    const scs_telemetry_init_params_v100_t params = makeParams();

    CHECK(init(SCS_MAKE_VERSION(9, 9), &params) == SCS_RESULT_unsupported); // versao nao suportada

    // Com o airbrake_audio.dll (nome antigo) ao lado, o plugin novo se recusa: os dois abririam o mesmo
    // atalho e desviariam o mesmo Present. Um arquivo falso na pasta da DLL basta.
    {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(dll, path, MAX_PATH);
        std::wstring legacy = path;
        legacy = legacy.substr(0, legacy.find_last_of(L"\\/") + 1) + L"airbrake_audio.dll";
        HANDLE f = CreateFileW(legacy.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        CHECK(f != INVALID_HANDLE_VALUE);
        if (f != INVALID_HANDLE_VALUE) {
            CloseHandle(f);
            g_log.clear();
            CHECK(init(SCS_TELEMETRY_VERSION_1_01, &params) == SCS_RESULT_generic_error);
            CHECK(g_log.find("airbrake_audio.dll") != std::string::npos);
            DeleteFileW(legacy.c_str());
        }
    }

    void *const present = game.swap ? game.slot(kSlotPresent) : nullptr;
    void *const present1 = game.swap ? game.slot(kSlotPresent1) : nullptr;
    bool otherOnTop = game.swap && prepareOtherOverlay(present);
    CHECK(!game.swap || otherOnTop);
    CHECK(init(SCS_TELEMETRY_VERSION_1_01, &params) == SCS_RESULT_ok);
    if (otherOnTop) {
        Sleep(200);
        CHECK(MH_EnableHook(present) == MH_OK);
    }

    // A vtable NAO pode mudar: um ponteiro novo nela faz o overlay do Steam desviar a funcao do plugin e os
    // dois se chamam ate estourar a pilha (crash da 1.0.1).
    if (game.swap) {
        CHECK(waitLog("Painel no jogo: instalado"));
        const bool untouched = game.slot(kSlotPresent) == present && game.slot(kSlotPresent1) == present1;
        CHECK(untouched);
        // Os dois ganchos na mesma cadeia: o quadro passa pelo outro e chega ao plugin.
        CHECK(game.present() && g_otherCalls == 1);
        CHECK(waitLog("recebendo os quadros do jogo"));
    }

    CHECK(g_events.count(SCS_TELEMETRY_EVENT_frame_end) == 1);
    CHECK(g_channels.count("truck.input.brake") == 1 && g_channels.count("truck.speed") == 1);

    // O plugin carrega mesmo sem placa de som (CI): so mostra o motivo na tela.
    fire(SCS_TELEMETRY_EVENT_started);
    setChannel("truck.speed", 20.0f);
    setChannel("truck.input.brake", 0.8f);
    frames(5);
    setChannel("truck.input.brake", 0.0f);
    frames(5);

    aa::json::Value status;
    bool published = false;
    for (int i = 0; i < 60 && !published; ++i) {
        Sleep(50);
        published = readStatus(status);
    }
    CHECK(published);
    CHECK(status["protocol"].asInt(0) == aa::ipc::kProtocolVersion);
    CHECK(!status["plugin_version"].asString().empty());
    CHECK(status["timestamp_ms"].asNumber(0) > 0);
    CHECK(status["fields"].size() > 10);

    // Sem a janela do app nao ha gravacao periodica: o status.json fica como esta (nada de escrever em Documentos
    // o tempo todo). Com a janela, o plugin nota e publica na hora.
    const double firstStamp = status["timestamp_ms"].asNumber(0);
    Sleep(1500);
    aa::json::Value idle;
    CHECK(readStatus(idle) && idle["timestamp_ms"].asNumber(0) == firstStamp);
    {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = aa::ipc::kAppWindowClass;
        RegisterClassExW(&wc);
        HWND appWindow = CreateWindowExW(0, wc.lpszClassName, L"app falso", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr,
                                         wc.hInstance, nullptr);
        CHECK(appWindow != nullptr);
        bool published2 = false;
        aa::json::Value live;
        for (int i = 0; i < 40 && !published2; ++i) {
            Sleep(50);
            published2 = readStatus(live) && live["timestamp_ms"].asNumber(0) > firstStamp;
        }
        CHECK(published2);
        // com a janela aberta ele segue atualizando (batimento rapido)
        const double stamp = live["timestamp_ms"].asNumber(0);
        Sleep(400);
        CHECK(readStatus(live) && live["timestamp_ms"].asNumber(0) > stamp);
        if (appWindow) DestroyWindow(appWindow);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        Sleep(400); // o plugin percebe que a janela fechou e para
        readStatus(live);
        const double closedStamp = live["timestamp_ms"].asNumber(0);
        Sleep(800);
        CHECK(readStatus(live) && live["timestamp_ms"].asNumber(0) == closedStamp);
    }

    // definir -> o plugin confirma e o valor volta no status
    sendCommand("definir brake.volume_max 0.5");
    CHECK(waitReply(g_seq, status));
    CHECK(status["last_command"]["ok"].asBool(false));
    const aa::json::Value *f = findField(status, "brake.volume_max");
    CHECK(f && f->operator[]("value").asNumber(0) > 0.49 && f->operator[]("value").asNumber(0) < 0.51);
    CHECK(status["unsaved"].asBool(false));

    // valor fora da faixa e limitado
    sendCommand("definir brake.volume_max 7");
    CHECK(waitReply(g_seq, status));
    f = findField(status, "brake.volume_max");
    CHECK(f && f->operator[]("value").asNumber(0) <= 1.0);

    // erros: ajuste desconhecido, valor invalido, acao desconhecida
    sendCommand("definir nao.existe 1");
    CHECK(waitReply(g_seq, status) && !status["last_command"]["ok"].asBool(true));
    sendCommand("definir brake.volume_max abc");
    CHECK(waitReply(g_seq, status) && !status["last_command"]["ok"].asBool(true));
    sendCommand("formatar");
    CHECK(waitReply(g_seq, status) && !status["last_command"]["ok"].asBool(true));

    // padrao
    sendCommand("padrao");
    CHECK(waitReply(g_seq, status) && status["last_command"]["ok"].asBool(false));
    f = findField(status, "brake.volume_max");
    CHECK(f && f->operator[]("value").asNumber(0) > 0.99);

    // alarme da seta: canais registrados, ajuste na tela e pisca/engate sem derrubar nada
    CHECK(g_channels.count("truck.light.lblinker") == 1 && g_channels.count("truck.light.rblinker") == 1);
    CHECK(g_channels.count("trailer.0.connected") == 1);
    f = findField(status, "blinker.volume");
    CHECK(f && f->operator[]("value").asNumber(0) > 0.59 && f->operator[]("value").asNumber(0) < 0.61); // padrao
    setBoolChannel("trailer.0.connected", true);
    for (int i = 0; i < 3; ++i) {
        setBoolChannel("truck.light.lblinker", true);
        frames(2);
        setBoolChannel("truck.light.lblinker", false);
        frames(2);
    }
    sendCommand("definir blinker.volume 0.3");
    CHECK(waitReply(g_seq, status) && status["last_command"]["ok"].asBool(false));
    f = findField(status, "blinker.volume");
    CHECK(f && f->operator[]("value").asNumber(0) > 0.29 && f->operator[]("value").asNumber(0) < 0.31);
    setBoolChannel("truck.light.rblinker", true);
    frames(2);
    setBoolChannel("trailer.0.connected", false); // soltou o reboque com a seta acesa
    frames(2);

    // jogo pausa e volta
    fire(SCS_TELEMETRY_EVENT_paused);
    fire(SCS_TELEMETRY_EVENT_started);
    frames(3);

    shutdown();
    CHECK(g_log.find("[TrailerSounds]") != std::string::npos);
    // Os sons carregam em segundo plano: no fim ja terminou (carregou, ou explicou por que nao)
    CHECK(g_log.find("Sons carregados") != std::string::npos || g_log.find("Sem som") != std::string::npos);

    // Plugin desligado com outro overlay na cadeia: o quadro segue passando pela cadeia. Recarregar o plugin
    // reaproveita o mesmo desvio.
    if (otherOnTop) {
        CHECK(game.present() && g_otherCalls == 2);
        g_log.clear();
        CHECK(init(SCS_TELEMETRY_VERSION_1_01, &params) == SCS_RESULT_ok);
        CHECK(waitLog("desvio ja instalado"));
        CHECK(game.present() && g_otherCalls == 3);
        shutdown();
    }
    return otherOnTop;
}

// ---- teste do painel dentro do jogo: janela DX11 de verdade; abre com Ctrl + Q, tira "foto" da tela,
// ajusta controles pelo teclado (e, se pedido, clica num ponto) e confere o status.json. Sem o ETS2.
LRESULT CALLBACK testWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

bool saveScreenBmp(HWND hwnd, const std::wstring &path) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    POINT origin{0, 0};
    ClientToScreen(hwnd, &origin);
    const int w = rc.right, h = rc.bottom;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, w, h, screen, origin.x, origin.y, SRCCOPY | CAPTUREBLT);
    BITMAPINFOHEADER bi{sizeof(bi), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    std::vector<unsigned char> px(static_cast<size_t>(w) * h * 4);
    GetDIBits(mem, bmp, 0, static_cast<UINT>(h), px.data(), reinterpret_cast<BITMAPINFO *>(&bi), DIB_RGB_COLORS);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);

    BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof(fh) + sizeof(bi) + px.size()), 0, 0, sizeof(fh) + sizeof(bi)};
    FILE *f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&bi, sizeof(bi), 1, f);
    fwrite(px.data(), 1, px.size(), f);
    fclose(f);
    return true;
}

// Componente verde do pixel (10,10) da area do jogo: o cenario e 82; com o painel aberto fica escurecido.
int backdropGreen(HWND hwnd) {
    POINT o{10, 10};
    ClientToScreen(hwnd, &o);
    HDC screen = GetDC(nullptr);
    const COLORREF c = GetPixel(screen, o.x, o.y);
    ReleaseDC(nullptr, screen);
    return GetGValue(c);
}

// Teclas e cliques vao por mensagem direta para a janela do teste: nunca para outro programa.
void postKey(HWND hwnd, WORD vk) {
    PostMessageW(hwnd, WM_KEYDOWN, vk, 0);
    PostMessageW(hwnd, WM_KEYUP, vk, 0);
}

void sendKey(WORD vk, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
}

// Atalho de verdade (Ctrl + Q), pelo teclado do Windows. So se a janela do teste estiver em primeiro plano:
// senao a entrada iria para outro programa.
bool sendDefaultCombo(HWND hwnd) {
    if (GetForegroundWindow() != hwnd) return false;
    sendKey(VK_CONTROL, true);
    sendKey('Q', true);
    Sleep(120);
    sendKey('Q', false);
    sendKey(VK_CONTROL, false);
    return true;
}

// O "jogo" lendo o teclado pelo DirectInput, como o ETS2.
struct GameKeyboard {
    IDirectInput8W *input = nullptr;
    IDirectInputDevice8W *device = nullptr;
    bool create(HWND hwnd) {
        return SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                            reinterpret_cast<void **>(&input), nullptr)) &&
               SUCCEEDED(input->CreateDevice(GUID_SysKeyboard, &device, nullptr)) &&
               SUCCEEDED(device->SetDataFormat(&c_dfDIKeyboard)) &&
               SUCCEEDED(device->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE));
    }
    // 1 = o jogo ve a tecla W apertada; 0 = nao ve; -1 = nao deu para ler
    int seesW() {
        BYTE keys[256] = {};
        device->Acquire();
        if (FAILED(device->GetDeviceState(sizeof(keys), keys))) return -1;
        return (keys[DIK_W] & 0x80) != 0 ? 1 : 0;
    }
    ~GameKeyboard() {
        if (device) device->Release();
        if (input) input->Release();
    }
};

// Tecla com o codigo fisico: e o que o DirectInput le (so com o codigo virtual ele nao ve nada).
void sendScan(WORD scan, bool down) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
    SendInput(1, &in, sizeof(in));
}

// O "jogo" lendo o mouse pelo DirectInput e prendendo o cursor no centro, como o ETS2.
struct GameMouse {
    IDirectInput8W *input = nullptr;
    IDirectInputDevice8W *device = nullptr;
    bool create(HWND hwnd) {
        return SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                            reinterpret_cast<void **>(&input), nullptr)) &&
               SUCCEEDED(input->CreateDevice(GUID_SysMouse, &device, nullptr)) &&
               SUCCEEDED(device->SetDataFormat(&c_dfDIMouse2)) &&
               SUCCEEDED(device->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE));
    }
    // false se o painel nao escondeu o mouse do jogo
    bool frame(HWND hwnd) {
        POINT center{800, 450};
        ClientToScreen(hwnd, &center);
        SetCursorPos(center.x, center.y);
        DIMOUSESTATE2 state{};
        device->Acquire();
        if (FAILED(device->GetDeviceState(sizeof(state), &state))) return true;
        return state.lX == 0 && state.lY == 0 && state.rgbButtons[0] == 0;
    }
    ~GameMouse() {
        if (device) device->Release();
        if (input) input->Release();
    }
};

void sendMouse(DWORD flags, LONG dx = 0, LONG dy = 0, DWORD data = 0) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = flags;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.mouseData = data;
    SendInput(1, &in, sizeof(in));
}

// Valor de um ajuste no ultimo status.json (NaN se nao achar).
double statusValue(const char *id) {
    aa::json::Value status;
    if (!readStatus(status)) return std::nan("");
    const aa::json::Value *f = findField(status, id);
    return f ? f->operator[]("value").asNumber(std::nan("")) : std::nan("");
}

bool closeTo(double a, double b) { return std::fabs(a - b) < 0.006; }

void expect(bool ok, const char *what, int &failures) {
    std::printf("[teste] %s %s\n", ok ? "OK:   " : "FALHA:", what);
    failures += ok ? 0 : 1;
}

// Gesto do mouse por mensagem direta, a partir do quadro 'start': aperta em (x0,y0), arrasta ate (x1,y1) e solta.
// Com a janela em foco o ImGui le a posicao do cursor real (GetCursorPos): leva o cursor junto e devolve no fim.
// Os botoes nunca vao para outro programa.
void driveMouse(HWND hwnd, int f, int start, int x0, int y0, int x1, int y1, POINT &saved) {
    if (f < start || f > start + 16) return;
    const bool second = f >= start + 10;
    const int x = second ? x1 : x0, y = second ? y1 : y0;
    if (f == start) GetCursorPos(&saved);
    if (f < start + 15) {
        POINT o{x, y};
        ClientToScreen(hwnd, &o);
        SetCursorPos(o.x, o.y);
    }
    if (f == start + 16) SetCursorPos(saved.x, saved.y);
    if (f == start + 3) PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x0, y0));
    if (f == start + 8) PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x0, y0));
    if (f == start + 11) PostMessageW(hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x1, y1));
    if (f == start + 13) PostMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(x1, y1));
}

int overlayTest(HMODULE dll, const std::wstring &outPath, bool mouse) {
    auto init = reinterpret_cast<InitFn>(GetProcAddress(dll, "scs_telemetry_init"));
    auto shutdown = reinterpret_cast<ShutdownFn>(GetProcAddress(dll, "scs_telemetry_shutdown"));
    if (!init || !shutdown) return 1;
    // O painel abre sozinho assim que o desvio instala: o teste nao depende de a janela ter o foco.
    SetEnvironmentVariableW(aa::ipc::kOverlayTestEnv, L"1");
    SetEnvironmentVariableW(aa::ipc::kHookDelayEnv, L"0");
    const scs_telemetry_init_params_v100_t params = makeParams();
    if (init(SCS_TELEMETRY_VERSION_1_01, &params) != SCS_RESULT_ok) return 1;
    fire(SCS_TELEMETRY_EVENT_started);

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); // como o jogo: coordenadas reais
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = testWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"FakeGameDx11";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);
    RECT r{0, 0, 1600, 900};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Jogo falso DX11", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 40,
                                r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 1600;
    sd.BufferDesc.Height = 900;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain *sc = nullptr;
    ID3D11Device *dev = nullptr;
    ID3D11DeviceContext *ctx = nullptr;
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                             D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx))) {
        std::printf("[teste] nao criou o dispositivo DX11\n");
        return 1;
    }
    ID3D11Texture2D *back = nullptr;
    ID3D11RenderTargetView *rtv = nullptr;
    sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&back));
    dev->CreateRenderTargetView(back, nullptr, &rtv);
    back->Release();

    int failures = 0;
    // Linha do tempo em quadros (~16 ms cada).
    const int kShot = 100, kKeys = 110, kTab = 130, kKeys2 = 140, kCheck = 180, kClick = 190, kCheckClick = 230,
              kDrag = 240, kCheckDrag = 280, kEsc = 290, kClosed = 330, kHotOpen = 340, kHotOpened = 380,
              kHotClose = 390, kEnd = 440;
    const int kRestoreX = 1004, kRestoreY = 323, kSliderY = 371, kSliderFromX = 720, kSliderToX = 900;
    const double volMinBefore = 0.35, airVolBefore = 0.90;
    double volMinAtStart = std::nan("");
    bool realHotkey = false;
    GameKeyboard keyboard;
    const bool hasKeyboard = keyboard.create(hwnd);
    bool keyOpenSent = false, keyClosedSent = false;
    GameMouse gameMouse;
    bool gameMouseUsed = false, gameMouseSaw = false;
    double beforeWheel = 0.0;
    const int kLast = mouse ? kEnd + 160 : kEnd;
    POINT savedCursor{0, 0};
    for (int f = 0; f <= kLast; ++f) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        fire(SCS_TELEMETRY_EVENT_frame_end);

        const float bg[4] = {0.18f, 0.32f, 0.22f, 1.0f}; // "cenario" verde para ver o escurecimento
        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->ClearRenderTargetView(rtv, bg);

        if (f == 5) {
            ShowWindow(hwnd, SW_SHOW);
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); // a "foto" precisa da janela por cima
            SetForegroundWindow(hwnd); // o Windows pode negar (outro programa em uso): o teste segue sem o foco
        }
        if (f == 6) volMinAtStart = statusValue("brake.volume_min");
        if (f == kShot) {
            Sleep(100);
            std::printf("[teste] foto do painel: %s\n", saveScreenBmp(hwnd, outPath) ? "ok" : "FALHOU");
            expect(backdropGreen(hwnd) < 70, "painel abre por cima do quadro e escurece o jogo", failures);
        }
        // Teclado: aba Freio, linha 0 (volume minimo) +3 passos; Tab -> aba Saida de ar, linha 0 (volume) +1 passo.
        if (f == kKeys) {
            postKey(hwnd, VK_RIGHT);
            postKey(hwnd, VK_RIGHT);
            postKey(hwnd, VK_RIGHT);
        }
        if (f == kTab) postKey(hwnd, VK_TAB);
        if (f == kKeys2) postKey(hwnd, VK_RIGHT);
        if (f == kCheck) {
            Sleep(150);
            const double a = statusValue("brake.volume_min"), b = statusValue("air_release.volume");
            std::printf("[teste] volume_min %.3f (inicio %.3f), air_release.volume %.3f\n", a, volMinAtStart, b);
            expect(closeTo(volMinAtStart, volMinBefore) && closeTo(a, volMinBefore + 0.03),
                   "setas ajustam o controle escolhido (volume minimo +3%)", failures);
            expect(closeTo(b, airVolBefore + 0.01), "Tab troca de aba e as setas ajustam la (volume do ar +1%)", failures);
            saveScreenBmp(hwnd, outPath + L".teclado.bmp");
        }
        if (mouse) {
            // Coordenadas para a janela de 1600 x 900 (aba "Saida de ar"): botao "Restaurar padrao" e o controle "Volume".
            driveMouse(hwnd, f, kClick, kRestoreX, kRestoreY, kRestoreX, kRestoreY, savedCursor);
            driveMouse(hwnd, f, kDrag, kSliderFromX, kSliderY, kSliderToX, kSliderY, savedCursor);
        }
        if (mouse && f == kCheckClick) {
            Sleep(150);
            const double a = statusValue("brake.volume_min"), b = statusValue("air_release.volume");
            std::printf("[teste] depois do clique: volume_min %.3f, air_release.volume %.3f\n", a, b);
            expect(closeTo(a, volMinBefore) && closeTo(b, airVolBefore), "clique em \"Restaurar padrao\" volta os valores",
                   failures);
            saveScreenBmp(hwnd, outPath + L".depois.bmp");
        }
        if (mouse && f == kCheckDrag) {
            Sleep(150);
            const double b = statusValue("air_release.volume");
            std::printf("[teste] depois de arrastar o controle: air_release.volume %.3f (esperado ~0.52)\n", b);
            expect(std::fabs(b - 0.52) < 0.05, "arrastar o controle com o mouse muda o valor", failures);
            saveScreenBmp(hwnd, outPath + L".arrasto.bmp");
        }
        // Teclado do DirectInput: com o painel aberto o jogo nao ve a tecla; fechado, ve. A tecla e de verdade,
        // entao so vai com a janela do teste em primeiro plano.
        if (f == 250 && hasKeyboard && GetForegroundWindow() == hwnd) {
            sendScan(DIK_W, true);
            keyOpenSent = true;
        }
        if (f == 265 && keyOpenSent) {
            expect(keyboard.seesW() == 0, "painel aberto: o jogo nao ve o teclado", failures);
            sendScan(DIK_W, false);
        }
        if (f == kEsc) postKey(hwnd, VK_ESCAPE);
        if (f == 332 && keyOpenSent && GetForegroundWindow() == hwnd) {
            sendScan(DIK_W, true);
            keyClosedSent = true;
        }
        if (f == 337 && keyClosedSent) {
            expect(keyboard.seesW() == 1, "painel fechado: o jogo volta a ver o teclado", failures);
            sendScan(DIK_W, false);
        }
        if (f == kEnd && !keyClosedSent) std::printf("[teste] PULADO: teclado do DirectInput (janela sem foco)\n");
        if (f == kClosed) expect(backdropGreen(hwnd) >= 78, "Esc fecha o painel e devolve o jogo", failures);
        // Atalho de verdade: so com a janela em primeiro plano (como no jogo).
        if (f == kHotOpen) realHotkey = sendDefaultCombo(hwnd);
        if (f == kHotOpened && realHotkey) expect(backdropGreen(hwnd) < 70, "Ctrl + Q abre o painel", failures);
        if (f == kHotClose && realHotkey) sendDefaultCombo(hwnd);
        if (f == kEnd) {
            if (realHotkey) expect(backdropGreen(hwnd) >= 78, "Ctrl + Q fecha o painel", failures);
            else std::printf("[teste] PULADO: Ctrl + Q de verdade (a janela do teste nao ficou em primeiro plano)\n");
        }
        // Cursor preso no centro (800,450): o ponteiro do painel tem de andar pelo que o DirectInput leu.
        // Anda ate o controle "Volume" da aba "Saida de ar" (750,371 = 14%) e clica.
        if (mouse && f == kEnd + 10 && GetForegroundWindow() == hwnd) sendDefaultCombo(hwnd);
        if (mouse && f == kEnd + 40 && GetForegroundWindow() == hwnd) {
            GetCursorPos(&savedCursor);
            gameMouseUsed = gameMouse.create(hwnd);
        }
        if (gameMouseUsed && f <= kEnd + 130) {
            if (GetForegroundWindow() == hwnd) {
                if (!gameMouse.frame(hwnd)) gameMouseSaw = true;
                if (f == kEnd + 60) sendMouse(MOUSEEVENTF_MOVE, -50, -79);
                if (f == kEnd + 75) sendMouse(MOUSEEVENTF_LEFTDOWN);
                if (f == kEnd + 82) sendMouse(MOUSEEVENTF_LEFTUP);
                if (f == kEnd + 100) {
                    Sleep(150);
                    beforeWheel = statusValue("air_release.volume");
                    sendMouse(MOUSEEVENTF_WHEEL, 0, 0, WHEEL_DELTA);
                }
            }
            if (f == kEnd + 120) {
                Sleep(150);
                const double v = statusValue("air_release.volume");
                std::printf("[teste] cursor preso no centro: air_release.volume %.3f -> %.3f com a rolagem\n", beforeWheel, v);
                expect(std::fabs(beforeWheel - 0.14) < 0.05, "o ponteiro do painel anda mesmo com o cursor preso", failures);
                expect(v > beforeWheel + 0.005, "a rolagem do mouse continua ajustando o controle", failures);
                expect(!gameMouseSaw, "painel aberto: o jogo nao ve o mouse", failures);
                saveScreenBmp(hwnd, outPath + L".preso.bmp");
                SetCursorPos(savedCursor.x, savedCursor.y);
            }
            if (f == kEnd + 130) postKey(hwnd, VK_ESCAPE);
        }
        sc->Present(1, 0);
    }
    if (rtv) rtv->Release();
    if (ctx) ctx->Release();
    if (sc) sc->Release();
    if (dev) dev->Release();
    shutdown();
    return failures;
}

} // namespace

int main(int argc, char **argv) {
    const std::string mode = argc >= 3 ? argv[2] : "";
    if (mode != "--selftest" && !(mode == "--overlay" && argc >= 4)) {
        std::printf("Uso: fake_game <trailer_sounds.dll> --selftest\n"
                    "     fake_game <trailer_sounds.dll> --overlay <foto.bmp> [--mouse]\n");
        return 2;
    }
    const std::wstring dir = makeTempDir();
    SetEnvironmentVariableW(aa::ipc::kFolderOverrideEnv, dir.c_str()); // nao toca em Documentos

    HMODULE dll = LoadLibraryA(argv[1]);
    if (!dll) {
        std::printf("Nao consegui carregar %s (erro %lu)\n", argv[1], GetLastError());
        return 1;
    }
    if (mode == "--overlay") {
        const std::wstring bmp(argv[3], argv[3] + std::strlen(argv[3]));
        const bool mouse = argc >= 5 && std::string(argv[4]) == "--mouse";
        const int failures = overlayTest(dll, bmp, mouse);
        FreeLibrary(dll);
        std::printf("overlay_test: %s\n", failures == 0 ? "OK" : "FALHOU");
        if (failures) std::printf("--- log do jogo ---\n%s", g_log.c_str());
        return failures == 0 ? 0 : 1;
    }
    GameSwapChain game;
    if (!game.create()) std::printf("PULADO: sem DirectX 11, o desvio do Present nao foi testado\n");
    const bool otherOnTop = selftest(dll, game);
    FreeLibrary(dll);
    // Quem desviou depois do plugin ainda chama o codigo dele: a DLL tem de continuar na memoria.
    if (otherOnTop) {
        const std::string path = argv[1];
        CHECK(GetModuleHandleA(path.substr(path.find_last_of("\\/") + 1).c_str()) != nullptr);
        CHECK(game.present() && g_otherCalls == 4);
    }

    std::printf("%s\n", g_failures == 0 ? "plugin_selftest: OK" : "plugin_selftest: FALHOU");
    if (g_failures) std::printf("--- log do jogo ---\n%s", g_log.c_str());
    return g_failures == 0 ? 0 : 1;
}
