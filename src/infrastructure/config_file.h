#pragma once
// trailer_sounds.ini (ao lado da DLL). Valor ausente ou invalido -> padrao; tudo limitado a
// faixas seguras.
#include "domain/config.h"

#include <string>

namespace aa {

// Texto do .ini <-> Config (sem arquivo: testavel).
Config configFromIni(const std::string &iniText);
std::string applyConfigToIni(const std::string &iniText, const Config &c); // preserva comentarios

Config loadConfig(const std::wstring &iniPath);
bool saveConfig(const std::wstring &iniPath, const Config &c);

// Diretorio (com barra no fim) onde a DLL esta: bin\win_x64\plugins\.
std::wstring pluginDirectory();

} // namespace aa
