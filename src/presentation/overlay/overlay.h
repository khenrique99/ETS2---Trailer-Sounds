#pragma once
// Painel do Trailer Sounds desenhado DENTRO do jogo (DirectX 11 + Dear ImGui), como o do Trailer Control.
//
// Como funciona:
//  - Alguns segundos depois de ligar (para os outros plugins terminarem de desviar o DirectX), uma thread
//    desvia o Present / Present1 do dxgi.dll (present_hook.h). Nenhum codigo do exe do
//    jogo e alterado e nada e lido da memoria do jogo.
//  - Com o painel aberto, cada Present desenha o ImGui por cima do quadro e a janela do jogo e
//    "subclassada" para o mouse/teclado irem so para o painel (o caminhao nao recebe nada).
//  - O estado vem de PanelHost::snapshot() a cada quadro e os comandos vao por PanelHost::submit().
//
// Threads: os hooks e o ImGui rodam na thread de render; toggle()/close() em qualquer uma (o atalho
// chega pela thread do teclado). Tudo que e compartilhado fica atras de mutex ou atomic.

#include "application/panel_host.h"

#include <atomic>
#include <thread>

namespace aa {

class Overlay {
public:
    // Vive ate o fim do processo (nunca destruido): uma thread std::thread juntada no descarregamento
    // da DLL pode travar sob o loader lock.
    static Overlay &instance();

    // Thread do jogo. enabled = [ui] mode = game. Instala os hooks na primeira vez.
    void configure(bool enabled, PanelHost *host);
    // Desliga o painel (os hooks passam a so repassar) e desfaz a subclasse; antes de o host sair da memoria.
    void shutdown();

    // Hooks instalados, painel habilitado e quadros do jogo chegando (senao o atalho abre o app externo).
    bool active() const;
    bool isOpen() const { return open_.load(); }
    void toggle();
    void close();

    PanelHost *host() const { return host_.load(); }

private:
    Overlay() = default;
    static bool blockedByMultiplayer();

    std::atomic<bool> enabled_{false};
    std::atomic<bool> hooked_{false};
    std::atomic<bool> open_{false};
    std::atomic<bool> started_{false};
    std::atomic<PanelHost *> host_{nullptr};
    std::thread installThread_;
};

} // namespace aa
