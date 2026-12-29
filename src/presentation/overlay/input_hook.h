#pragma once
// Com o painel aberto, o jogo nao pode receber o mouse nem o teclado. O ETS2 le os dois pelo DirectInput, que
// nao passa pelas mensagens da janela: o desvio e em GetDeviceState / GetDeviceData do dinput8.dll (MinHook).
// Volante, pedais e controles passam sem mudanca.

#include "presentation/overlay/input_filter.h"

namespace aa::inputhook {

// Chamar uma vez, depois de presenthook::install (que inicia o MinHook e fixa a DLL na memoria).
// 'blocking' diz, a cada leitura do jogo, se o painel esta aberto.
bool install(bool (*blocking)());

// Movimento e cliques lidos do DirectInput desde a ultima chamada. false = o jogo ainda nao leu o mouse por
// ele com o painel aberto (ai vale o cursor do Windows).
bool takeMouse(input::MouseMotion &out);
// Ao fechar o painel: esquece o que ficou acumulado.
void resetMouse();

} // namespace aa::inputhook
