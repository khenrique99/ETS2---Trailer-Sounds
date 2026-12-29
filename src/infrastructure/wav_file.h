#pragma once
// Le um arquivo .wav do disco (a interpretacao dos bytes fica em domain/wav.h).
#include "domain/wav.h"

#include <string>

namespace aa {

// false + motivo em error.
bool loadWavFile(const std::wstring &path, Wav &wav, std::string &error);

} // namespace aa
