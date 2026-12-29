#pragma once
// WAV PCM 16 bits (mono/estereo) interpretado e o ganho com limitador suave. Sem Windows: a
// leitura do arquivo fica em infrastructure/wav_file.h.
#include <cstddef>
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

// Onde ficam o formato e os dados no arquivo. Os dois leitores (bytes aqui, disco em infrastructure/wav_file)
// so precisam achar isto e terminam no mesmo prepareWav.
struct WavLayout {
    uint16_t tag = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    bool haveFormat = false;
    bool haveData = false;
    uint64_t dataOffset = 0;
    uint64_t dataLength = 0;

    void readFormat(const uint8_t *fmt);
};

uint32_t readU32(const uint8_t *p); // little-endian

// Valida o formato e deixa o Wav pronto para receber as amostras.
bool prepareWav(const WavLayout &layout, Wav &out, std::string &error);

// Interpreta os bytes de um arquivo .wav. false + motivo em error.
bool parseWav(const std::vector<uint8_t> &bytes, Wav &wav, std::string &error);

// Ganho em dB com limitador suave: passa direto ate 0.8 e depois curva tanh ate 1.0 (nunca estoura).
void applyBoost(std::vector<int16_t> &samples, float gainDb);

} // namespace aa
