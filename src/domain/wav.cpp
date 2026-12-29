#include "domain/wav.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aa {

namespace {

constexpr uint16_t kTagPcm = 1;
constexpr uint16_t kTagExtensible = 0xFFFE;

uint16_t readU16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

} // namespace

uint32_t readU32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

void WavLayout::readFormat(const uint8_t *fmt) {
    tag = readU16(fmt);
    channels = readU16(fmt + 2);
    rate = readU32(fmt + 4);
    bits = readU16(fmt + 14);
    haveFormat = true;
}

// Valida o formato e deixa o Wav pronto para receber as amostras.
bool prepareWav(const WavLayout &layout, Wav &out, std::string &error) {
    if (!layout.haveFormat || !layout.haveData) {
        error = "WAV sem bloco fmt/data";
        return false;
    }
    if ((layout.tag != kTagPcm && layout.tag != kTagExtensible) || layout.bits != 16) {
        error = "so WAV PCM 16 bits e suportado";
        return false;
    }
    if (layout.channels < 1 || layout.channels > 2 || layout.rate < 8000 || layout.rate > 192000) {
        error = "numero de canais ou taxa de amostragem nao suportados";
        return false;
    }
    out.channels = layout.channels;
    out.sampleRate = layout.rate;
    out.frames = static_cast<uint32_t>(layout.dataLength / (layout.channels * sizeof(int16_t)));
    if (out.frames == 0) {
        error = "WAV vazio";
        return false;
    }
    return true;
}

bool parseWav(const std::vector<uint8_t> &bytes, Wav &wav, std::string &error) {
    if (bytes.size() < 44) {
        error = "arquivo pequeno demais";
        return false;
    }
    if (std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        error = "nao e um arquivo WAV";
        return false;
    }

    WavLayout layout;
    for (size_t offset = 12; offset + 8 <= bytes.size();) {
        size_t chunkSize = readU32(&bytes[offset + 4]);
        const size_t body = offset + 8;
        if (body + chunkSize > bytes.size()) chunkSize = bytes.size() - body; // arquivo truncado
        if (std::memcmp(&bytes[offset], "fmt ", 4) == 0 && chunkSize >= 16) {
            layout.readFormat(&bytes[body]);
        } else if (std::memcmp(&bytes[offset], "data", 4) == 0) {
            layout.haveData = true;
            layout.dataOffset = body;
            layout.dataLength = chunkSize;
        }
        offset = body + chunkSize + (chunkSize & 1);
    }

    Wav out;
    if (!prepareWav(layout, out, error)) return false;
    out.samples.resize(static_cast<size_t>(out.frames) * out.channels);
    std::memcpy(out.samples.data(), bytes.data() + layout.dataOffset, out.samples.size() * sizeof(int16_t));
    wav = std::move(out);
    return true;
}

void applyBoost(std::vector<int16_t> &samples, float gainDb) {
    if (gainDb <= 0.0f) return;
    const float gain = std::pow(10.0f, gainDb / 20.0f);
    constexpr float kKnee = 0.8f;
    for (int16_t &sample : samples) {
        float x = static_cast<float>(sample) / 32768.0f * gain;
        float magnitude = std::fabs(x);
        if (magnitude > kKnee) {
            magnitude = kKnee + (1.0f - kKnee) * std::tanh((magnitude - kKnee) / (1.0f - kKnee));
            x = x < 0.0f ? -magnitude : magnitude;
        }
        sample = static_cast<int16_t>(std::lround(std::max(-1.0f, std::min(1.0f, x)) * 32767.0f));
    }
}

} // namespace aa
