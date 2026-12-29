#include "infrastructure/command_inbox.h"

#include "shared/ipc.h"

#include <sstream>

namespace aa {

namespace {
constexpr size_t kMaxCommandsPerRead = 32;
} // namespace

std::vector<Command> takeCommands() {
    std::vector<Command> out;
    static const std::wstring path = ipc::commandPath();
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return out;

    // "Pega" o arquivo atomicamente; se o app estiver trocando agora, tenta no proximo ciclo.
    const std::wstring taken = path + L".taken";
    if (!MoveFileExW(path.c_str(), taken.c_str(), MOVEFILE_REPLACE_EXISTING)) return out;

    std::string text;
    ipc::readAll(taken, text);
    DeleteFileW(taken.c_str());

    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line) && out.size() < kMaxCommandsPerRead) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        Command c;
        if (parseCommandLine(line, c)) out.push_back(std::move(c));
    }
    return out;
}

} // namespace aa
