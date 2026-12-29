#pragma once
// Comando vindo do app ou do painel dentro do jogo. Sem Windows: a leitura do command.txt fica em
// infrastructure/command_inbox.h.
#include <string>
#include <vector>

namespace aa {

struct Command {
    long long seq = 0;
    std::string action;            // ex.: "definir"
    std::vector<std::string> args; // ex.: {"brake.volume_max", "0.8"}
};

// Interpreta "<seq> <acao> [arg1] [arg2]". Rejeita qualquer coisa fora do formato.
bool parseCommandLine(const std::string &line, Command &out);

} // namespace aa
