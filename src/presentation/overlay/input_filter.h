#pragma once
// O que o jogo ainda pode receber do mouse/teclado com o painel aberto. Sem Windows: testado em tests.cpp.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace aa::input {

// Formato padrao do DirectInput: cada evento comeca pelo deslocamento e pelo valor (DIDEVICEOBJECTDATA).
constexpr std::uint32_t kFirstMouseButton = 12; // DIMOFS_BUTTON0; antes disso sao os eixos (X, Y, roda)

// Deixa so os "soltou" de botoes e teclas, para nada ficar preso no jogo; movimento e apertos saem.
// Devolve quantos eventos sobraram, juntos no comeco do vetor.
inline std::size_t keepReleases(void *events, std::size_t stride, std::size_t count, bool mouse) {
    auto *bytes = static_cast<unsigned char *>(events);
    std::size_t kept = 0;
    for (std::size_t i = 0; i < count; ++i) {
        std::uint32_t offset = 0, value = 0;
        std::memcpy(&offset, bytes + i * stride, sizeof(offset));
        std::memcpy(&value, bytes + i * stride + sizeof(offset), sizeof(value));
        const bool button = !mouse || offset >= kFirstMouseButton;
        if (!button || (value & 0x80) != 0) continue;
        if (kept != i) std::memmove(bytes + kept * stride, bytes + i * stride, stride);
        ++kept;
    }
    return kept;
}

// O que o mouse fez, para o painel mover o proprio ponteiro (o jogo prende o cursor do Windows no centro).
struct MouseMotion {
    std::int32_t dx = 0, dy = 0, wheel = 0; // wheel: 120 por dente, como no Windows
    std::vector<bool> clicks; // cada vez que o botao principal mudou (true = apertou), na ordem
};

inline void press(MouseMotion &motion, bool &held, bool down) {
    if (down == held) return;
    held = down;
    motion.clicks.push_back(down);
}

// Soma os eventos do formato padrao (mesmos deslocamentos de keepReleases). 'button' = deslocamento do botao
// principal (12, ou 13 com os botoes invertidos no Windows).
inline void track(MouseMotion &motion, bool &held, const void *events, std::size_t stride, std::size_t count,
                  std::uint32_t button) {
    const auto *bytes = static_cast<const unsigned char *>(events);
    for (std::size_t i = 0; i < count; ++i) {
        std::uint32_t offset = 0;
        std::int32_t value = 0;
        std::memcpy(&offset, bytes + i * stride, sizeof(offset));
        std::memcpy(&value, bytes + i * stride + sizeof(offset), sizeof(value));
        if (offset == 0) motion.dx += value;
        else if (offset == 4) motion.dy += value;
        else if (offset == 8) motion.wheel += value;
        else if (offset == button) press(motion, held, (value & 0x80) != 0);
    }
}

} // namespace aa::input
