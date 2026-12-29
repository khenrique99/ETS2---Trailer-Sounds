#pragma once
#include "application/command.h"

#include <vector>

namespace aa {

// Le e consome Documentos\ETS2TrailerSounds\command.txt (ver shared/ipc.h). Barato quando nao ha
// arquivo (uma consulta de atributos).
std::vector<Command> takeCommands();

} // namespace aa
