#include "infrastructure/wav_file.h"

#include <windows.h>

#include <vector>

namespace aa {

namespace {
constexpr long long kMaxFileBytes = 256LL * 1024 * 1024;
} // namespace

bool loadWavFile(const std::wstring &path, Wav &wav, std::string &error) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "arquivo nao encontrado";
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart > kMaxFileBytes) {
        CloseHandle(file);
        error = "tamanho de arquivo invalido";
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL ok = bytes.empty() || ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != bytes.size()) {
        error = "falha ao ler o arquivo";
        return false;
    }
    return parseWav(bytes, wav, error);
}

} // namespace aa
