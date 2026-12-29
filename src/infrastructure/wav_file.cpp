#include "infrastructure/wav_file.h"

#include <windows.h>

#include <cstring>
#include <utility>
#include <vector>

namespace aa {

namespace {

constexpr long long kMaxFileBytes = 256LL * 1024 * 1024;

bool readAt(HANDLE file, uint64_t offset, void *destination, DWORD length) {
    LARGE_INTEGER position;
    position.QuadPart = static_cast<LONGLONG>(offset);
    DWORD read = 0;
    return SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
           ReadFile(file, destination, length, &read, nullptr) && read == length;
}

struct HandleCloser {
    HANDLE handle;
    ~HandleCloser() { CloseHandle(handle); }
};

} // namespace

// Le o cabecalho e so depois os dados, direto para o vetor de amostras: sem uma copia do arquivo inteiro
// (os loops do freio passam de 9 MB e isto roda de novo a cada mudanca de ganho).
bool loadWavFile(const std::wstring &path, Wav &wav, std::string &error) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "arquivo nao encontrado";
        return false;
    }
    const HandleCloser closer{file};

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart > kMaxFileBytes) {
        error = "tamanho de arquivo invalido";
        return false;
    }
    const uint64_t fileSize = static_cast<uint64_t>(size.QuadPart);
    if (fileSize < 44) {
        error = "arquivo pequeno demais";
        return false;
    }
    uint8_t header[12];
    if (!readAt(file, 0, header, sizeof(header))) {
        error = "falha ao ler o arquivo";
        return false;
    }
    if (std::memcmp(header, "RIFF", 4) != 0 || std::memcmp(header + 8, "WAVE", 4) != 0) {
        error = "nao e um arquivo WAV";
        return false;
    }

    WavLayout layout;
    for (uint64_t offset = 12; offset + 8 <= fileSize;) {
        uint8_t chunk[8];
        if (!readAt(file, offset, chunk, sizeof(chunk))) {
            error = "falha ao ler o arquivo";
            return false;
        }
        uint64_t chunkSize = readU32(chunk + 4);
        const uint64_t body = offset + 8;
        if (body + chunkSize > fileSize) chunkSize = fileSize - body; // arquivo truncado
        if (std::memcmp(chunk, "fmt ", 4) == 0 && chunkSize >= 16) {
            uint8_t fmt[16];
            if (!readAt(file, body, fmt, sizeof(fmt))) {
                error = "falha ao ler o arquivo";
                return false;
            }
            layout.readFormat(fmt);
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            layout.haveData = true;
            layout.dataOffset = body;
            layout.dataLength = chunkSize;
        }
        offset = body + chunkSize + (chunkSize & 1);
    }

    Wav out;
    if (!prepareWav(layout, out, error)) return false;
    out.samples.resize(static_cast<size_t>(out.frames) * out.channels);
    const DWORD bytes = static_cast<DWORD>(out.samples.size() * sizeof(int16_t));
    if (!readAt(file, layout.dataOffset, out.samples.data(), bytes)) {
        error = "falha ao ler o arquivo";
        return false;
    }
    wav = std::move(out);
    return true;
}

} // namespace aa
