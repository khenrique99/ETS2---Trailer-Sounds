#pragma once
// WAV PCM 16 bits (mono/estereo) interpretado e o ganho com limitador suave. Sem Windows: a
// leitura do arquivo fica em infrastructure/wav_file.h.
#include <cstdint>
#include <string>
#include <vector>

namespace aa {

struct Wav {
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    std::vector<int16_t> samples; // intercaladas
    uint32_t frames = 0;

    float seconds() const {
        return sampleRate ? static_cast<float>(frames) / static_cast<float>(sampleRate) : 0.0f;
    }
};

// Interpreta os bytes de um arquivo .wav. false + motivo em error.
bool parseWav(const std::vector<uint8_t> &bytes, Wav &wav, std::string &error);

// Ganho em dB com limitador suave: passa direto ate 0.8 e depois curva tanh ate 1.0 (nunca estoura).
void applyBoost(std::vector<int16_t> &samples, float gainDb);

} // namespace aa
