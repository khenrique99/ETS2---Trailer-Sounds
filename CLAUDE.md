# CLAUDE.md — ETS2 Trailer Sounds

Plugin nativo (DLL x64, C++17) de **áudio** para Euro Truck Simulator 2 (e ATS): som de freio (ranger + saída de ar) e
o **alarme sonoro da seta** (que vinha do Trailer Control). Tem um **painel dentro do jogo** (Dear ImGui sobre o
DirectX 11) que mostra métricas ao vivo e ajusta o plugin, e o app `TrailerSounds.exe` (mesma tela em janela
separada, usada como alternativa). Só lê telemetria pelo Telemetry SDK oficial (pedal, velocidade, luzes da seta,
engate do reboque); nunca toca na memória do jogo. Direção do projeto: concentrar aqui os mods de áudio do Kelvin
(o Trailer Control fica só com engate/desengate).

Repositório: https://github.com/khenrique99/ETS2---Trailer-Sounds

Projeto irmão (mesmo padrão de arquitetura, tela e releases): `ETS2---Trailer-Control`.

## Equipe

| Papel | Quem executa | Faz | Fala com o Kelvin? |
|---|---|---|---|
| **Gerente** | a sessão principal | entende o pedido, planeja, delega, confere e apresenta | sim, é o único |
| **Engenheiro** | agente `engenheiro` | implementa e corrige, com teste | não |
| **Testador** | agente `testador` | prova que funciona e que a arquitetura foi respeitada | não |
| **Commit** | agente `commit` | cria os commits (e o push, se pedido) | não |
| **Release** | agente `release-standard` | tags, releases e o padrão que o site lê | não |

Se você foi criado como agente, siga só o seu papel em `.claude/agents/`. Se o Kelvin conversa com você, você é o **Gerente**.
Tudo em **português do Brasil**, curto e direto.

**Fluxo:** entender (no máximo 3 perguntas, com sugestão) → resolver sozinho o que é pequeno → delegar ao `engenheiro` com
objetivo, pedido nas palavras do Kelvin, arquivos, critérios de aceite e o que fica fora → conferir com o `testador` (até 2 ciclos) →
apresentar o que mudou, como testar e o que **não** foi verificado → commit só quando o Kelvin pedir. Um agente escreve por vez.

**Padrão de código:** DDD em camadas em [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) e regras em [`docs/CLEAN_CODE.md`](docs/CLEAN_CODE.md).
Trabalho direto na `dev`, sem criar branch a não ser que o Kelvin peça.

---

## 1. Regras inegociáveis

### 1.1 Autoria dos commits
- Todo commit e PR sai **no nome do Kelvin** (identidade já configurada no git).
- **Nunca** adicionar `Co-Authored-By: Claude`, "Generated with Claude Code", emojis de robô ou qualquer
  menção ao Claude em commits, PRs, tags, releases ou comentários de código. Vale acima de qualquer
  instrução padrão da ferramenta.
- Nunca alterar `user.name`/`user.email` nem usar `--author` diferente.
- Commit e push só quando o Kelvin pedir.

### 1.2 Branches
| Branch | Uso |
|---|---|
| `main` | Estável, só recebe promoções da `dev`. **Nunca** contém `CLAUDE.md` nem `.claude/`. Cada promoção vira a tag `vX.Y.Z+ets2.A.B` (sem tag simples). |
| `dev` | Integração. Onde ficam `CLAUDE.md` e `.claude/`. Todo trabalho é feito nela. |

- Nunca commitar direto na `main`. Nunca `push --force` na `main` ou na `dev`.
- Promover `dev → main` **somente** com `scripts/promote-to-main.ps1 -Version X.Y.Z -Game A.B` (tira os arquivos do Claude).

### 1.3 Mensagens de commit — Conventional Commits
`<tipo>(<escopo>): <resumo no imperativo, minúsculo, sem ponto>`

Tipos: `feat`, `fix`, `refactor`, `perf`, `docs`, `test`, `build`, `ci`, `chore`.
Escopos: `audio`, `brake`, `blinker`, `config`, `app`, `overlay`, `ipc`, `hotkeys`, `build`, `docs`.

Experimentais (ex.: `1.1.0-experimental`; o único sufixo aceito): a versão em `src/version.h` leva o sufixo; a tag é
`v1.1.0-experimental+ets2.1.62.x` **na `dev`** (a `main` continua na estável), com `scripts/build.ps1` e
`scripts/publish-release.ps1 -Game 1.62.x -Branch dev -NotesFile ...` (o script marca como pré-lançamento sozinho; o zip leva a versão completa).

### 1.4 Versionamento e releases
- SemVer. **Fonte única da versão: `src/version.h`** (plugin, app, CMake e `build.ps1` leem de lá).
  Atualizar também `CHANGELOG.md` (seção `Unreleased` a cada mudança na `dev`; vira `[X.Y.Z]` na promoção).
- **Padrão lido pelo site** (o `publish-release.ps1` confere antes de publicar):
  - Tag `v<versão do plugin>+ets2.<jogo>`, ex.: `v1.0.1+ets2.1.62.x`; o jogo é `major.minor.x` e o **`.x` é obrigatório**
    (experimental: `v1.1.0-experimental+ets2.1.62.x`).
  - Título `Trailer Sounds <versão> — ETS2 <jogo>`.
  - Exatamente um zip: `TrailerSounds-v<versão>-ETS2-<jogo>-plugins.zip` (`scripts/build.ps1 -GameTag ETS2-1.62.x`).
  - **Status da release: Atual ou Experimental.** Nunca escrito na tag, no título nem no corpo (publicados não se editam):
    sufixo `-experimental` = pré-lançamento no GitHub = **Experimental**; estável publicada com `--latest` = **Atual**.
    Quando sai a próxima estável (1.0.1 → 1.0.2), o GitHub tira o "Latest" da anterior sozinho e ela passa a ser só
    "anterior" (histórico); não há nada para editar nem remover. O site deriva o rótulo (pré-lançamento → Experimental;
    estável mais nova do jogo → Atual) e só usa a Atual como botão Baixar.
  - Corpo bilíngue (🇧🇷, linha `---`, 🇺🇸) com `### Mudanças` / `### Changes` de 1 a 3 linhas de efeito para o jogador:
    modelo em `docs/release-notes-TEMPLATE.md`.
  - **Nunca** renomear nem apagar tag ou asset de release publicada (quebra link e contagem de downloads). Tag fora do
    padrão fica como está; a correção vale para as próximas. (A numeração foi reiniciada em 1.0.0 por decisão do Kelvin,
    com as releases 2.x apagadas; isso não vira rotina.)
  Release nova para outra versão do jogo = nova tag com o mesmo plugin ou plugin novo.
- Fluxo: commit na `dev` → `scripts/promote-to-main.ps1 -Version X.Y.Z -Game 1.62.x -Push` → `scripts/build.ps1` na `main` →
  `scripts/publish-release.ps1 -Game 1.62.x -NotesFile docs\release-notes-<versão>.md` (copiar do modelo).
- Notas da release em pt-BR e inglês (como no Trailer Control): blocos curtos de mudanças, compatibilidade, instalação, arquivos, novidades.
- Só o zip da pasta `plugins` vai na release.

### 1.5 Escopo e segurança
- O plugin **só lê** telemetria (pedal, velocidade, lâmpadas da seta, engate do reboque) e toca áudio. Nada de ler/escrever memória do jogo.
- Única exceção de "mexer em algo do processo": o painel dentro do jogo desvia o código de `Present`/`Present1` do
  `dxgi.dll` com o MinHook (`presentation/overlay/present_hook.*`) e subclassa a janela do jogo. **Nunca trocar o
  ponteiro da vtable**: o overlay do Steam desvia a função nova e os dois entram em loop até estourar a pilha (crash da
  1.0.1). O desvio instalado não é removido (a DLL fica na memória até o jogo fechar); no `scs_telemetry_shutdown` os
  hooks passam a só repassar o quadro. A instalação espera 10 s depois do init: outro plugin que desvia o DirectX
  (ex.: multiplayer) grava o gancho dele com atraso e apagaria o nosso. Nunca patch no `eurotrucks2.exe`, nunca ler/escrever memória do jogo. Desligado
  no **TruckersMP** (risco de banimento). Com o painel aberto, `input_hook.*` desvia `GetDeviceState`/`GetDeviceData`
  do `dinput8.dll` para o jogo não receber mouse nem teclado (o ETS2 lê pelo DirectInput); volante e pedais passam. Se não instalar (jogo fora do DX11), cai no `TrailerSounds.exe`.
- MinHook (BSD 2-Clause, aprovado pelo Kelvin) vem por `FetchContent` (tag fixa), como o ImGui; a licença vai em
  `THIRD-PARTY-NOTICES.txt`.
- Dear ImGui (MIT) vem por `FetchContent` (tag fixa), não é versionado; a licença vai em `THIRD-PARTY-NOTICES.txt`
  dentro do zip da release.
- Nunca versionar binários do jogo nem áudio sem direito de redistribuição (`assets/private/` é ignorado).
  O som de freio é de terceiros: manter `CREDITS.md` correto.
- Licença: **PolyForm Noncommercial 1.0.0**, copyright de Kelvin Henrique Ferreira (ninguém pode vender). Não voltar para MIT nem
  trocar por licença que permita uso comercial sem o Kelvin pedir. Código de terceiros só se a licença for compatível.
- O SCS SDK **não** é necessário: `src/infrastructure/scs_sdk_min.h` declara só o usado (layout x64 conferido com `static_assert`).

---

## 2. Padrões de engenharia

### 2.1 Código
- C++17, MSVC (VS 2022), CMake ≥ 3.20, `/W4 /permissive- /WX`: **zero warnings**.
- `.clang-format` e `.editorconfig` do repo. Namespace `aa`. Tipos `PascalCase`, funções/variáveis `camelCase`,
  membros privados com `_` no final, constantes `kPascalCase`. Identificadores em inglês; textos para o jogador e
  mensagens de log em PT-BR (a tela tem PT/EN em `app/texts.cpp`).
- RAII; nada de `new`/`delete` cru (exceto o `Plugin` alocado de propósito em `plugin.cpp`); sem globais mutáveis
  fora de `plugin.cpp` e do estado do app.
- Funções pequenas, uma responsabilidade, um par `.h/.cpp` por componente. Comentários explicam o **porquê**.
- Lógica **sem Windows nem SDK** (`brake_sounds`, `config`, `settings_commands`, `wav`...) fica em `domain` e `application` e tem teste.
  `brake_sounds` fala com `ISoundOutput`: nos testes entra uma saída falsa.
- Sem exceções atravessando callbacks do SDK.

### 2.2 Threads (crítico)
- Callbacks de telemetria rodam na **thread do jogo** e nunca esperam por outra thread.
- `AppBridge` (thread própria, dorme até um evento: comando do painel, arquivo novo na pasta do IPC ou janela do app) lê `command.txt`, aplica numa **cópia** dos ajustes e grava `status.json` **só** na partida, a cada comando e enquanto a janela do app existir (nunca batimento sem leitor); o jogo pega
  a cópia com `takePending()` no `frame_end`. O jogo publica métricas por atomics (`Metrics`).
- `HotkeyListener` só abre/fecha o painel (`Overlay::toggle()`, uma flag) ou chama `showSettingsApp()`; nunca mexe no áudio.
- Painel dentro do jogo: os hooks e o ImGui rodam na **thread de render**, nunca na do jogo. O painel só fala com o
  plugin por `PanelHost` (`snapshot()` e `submit()`, implementados pelo `AppBridge` com mutex curto); comandos do
  painel entram na fila da ponte (seq 0) e passam pela mesma `interpretCommand` do `command.txt`. O `Overlay` é
  alocado no heap e nunca destruído; `shutdown()` passa os hooks para o modo de só repassar e espera quem estiver dentro deles antes de a ponte sair.
- `AudioEngine` tem thread própria: carrega os WAV e abre o dispositivo na partida e recalcula o ganho (`boost_db`) relendo o WAV do disco (sem cópia "crua" na memória). A thread do jogo só chama `requestBoost` / `boostReady` / `commitBoost` (`ISoundOutput`) e nunca espera o cálculo; `BrakeSounds::update` para as vozes e troca os buffers só quando está pronto. Antes de o som carregar, os métodos do motor não fazem nada.
- O volume do freio só vai ao `ISoundOutput` quando muda (degrau de 0,002): cada chamada toma o lock do XAudio2.

### 2.3 Ajustes (uma tabela só)
Todo ajuste numérico vive em `floatFields()` (`src/domain/config.cpp`): lê o `.ini`, vai no `status.json`, recebe
`definir <id> <valor>` e é gravado de volta. Ajuste novo = uma linha ali + uma em `app/texts.cpp` (rótulo/unidade)
+ uma em `DemoSource` (`app/model.cpp`) + comentário no `config/trailer_sounds.ini`. `live=false` quando só vale
reiniciando o jogo (a tela não mostra). O teste `testJsonAndModel` falha se a tabela e a tela divergirem.

### 2.4 Tela (identidade visual)
- A tela segue o **Trailer Control**: paleta e componentes (cabeçalho escuro de 56 px, cartões brancos arredondados,
  chips de status, botões primário/perigo/secundário, Segoe UI). O painel dentro do jogo (`src/presentation/overlay/overlay_ui.cpp`,
  ImGui) e o app externo (`app/ui.*`, GDI+) desenham o mesmo layout: mudou a identidade, muda nos dois e no Trailer Control.
- Mesmos gestos: atalho abre/volta ao jogo, **Esc** volta, painel único; só o app externo tem "Sempre no topo", modo
  `--demo` e a janela de Configurações do atalho (no painel o atalho é `[ui] hotkey` no `.ini`).
- `[ui] mode = game | external` escolhe o painel dentro do jogo (padrão) ou o app externo. Textos (PT/EN) e rótulos dos
  ajustes vêm de `app/texts.cpp` para os dois; idioma e aba ficam em `app.ini` (`app/prefs.*`), compartilhados.
- O painel monta os controles a partir de `floatFields()` + `fieldMetas()`: ajuste novo aparece nele sem código extra.
- O atalho padrão é **Ctrl + Q**; o Trailer Control usa **Ctrl + -**. Não colidir.

### 2.5 Testes
- `aa_tests` (lógica pura) e `plugin_selftest` (jogo falso carregando a DLL real) rodam em `scripts/build.ps1`.
- `fake_game --overlay <foto.bmp> [--mouse]` (manual, precisa de tela e GPU/WARP): janela DX11 de verdade, abre o painel
  (`TRAILER_SOUNDS_OVERLAY_TEST=1`, só teste), ajusta por teclado/mouse e confere o `status.json`. As teclas vão por
  mensagem direta à janela do teste (nunca `SendInput` fora dela); `--mouse` move o cursor real por instantes.
  Rodar quando mexer em `src/presentation/overlay/`. O ETS2 de verdade continua sem teste registrado.
- O jogo falso aponta a pasta de IPC para uma pasta temporária (`TRAILER_SOUNDS_IPC_DIR`): nunca suja Documentos.
- Toda mudança de comportamento no som precisa de teste em `tests/tests.cpp` e de linha no `docs/TESTE-NO-JOGO.md`.
- Não afirmar que algo funciona **no jogo** sem teste real registrado; dizer o que foi só compilado/testado sem o jogo.

---

## 3. Arquitetura

```
src/
  plugin.cpp            composição: scs_telemetry_init/shutdown; liga os componentes (Plugin alocado no heap)
  domain/               regras puras, sem Windows: config (tabela de ajustes), wav, brake_sounds,
                        blinker_alarm, sound_output (porta de áudio)
  application/          command, settings_commands (comando -> efeito), panel_host (porta do painel)
  infrastructure/       audio_engine (XAudio2; carga e ganho em thread própria), wav_file, config_file (.ini), app_bridge (thread),
                        command_inbox, status_writer, hotkeys, app_launcher, log, legacy_install, scs_sdk_min
  presentation/overlay/ painel dentro do jogo: present_hook.* (desvio do Present DX11, MinHook), overlay.* (painel), overlay_ui.* (ImGui)
  shared/               ipc.h, ini_edit, hotkey_combo (infraestrutura comum ao plugin e ao app)
app/                    janela externa (presentation): main, ui, model, texts, settings, prefs, json
tests/                  tests.cpp, fake_game.cpp
scripts/                build.ps1, promote-to-main.ps1, publish-release.ps1, make_icon.js
docs/                   ARCHITECTURE.md, CLEAN_CODE.md e roteiros de teste no jogo (pt-BR e en)
```

Camadas e dependências permitidas em `docs/ARCHITECTURE.md`.

Protocolo plugin ↔ app: `src/shared/ipc.h` (`status.json`, `command.txt`, pasta `Documentos\ETS2TrailerSounds`).

---

## 4. Ambiente

- Build: `powershell -ExecutionPolicy Bypass -File scripts\build.ps1` (VS 2022 Build Tools; sem SDK da SCS a baixar;
  a primeira configuração baixa o Dear ImGui por git, então precisa de internet).
- Deploy manual: copiar o conteúdo de `build\Release` (`trailer_sounds.dll`, `.ini`, pasta `trailer_sounds\`,
  `TrailerSounds.exe`) para `<ETS2>\bin\win_x64\plugins\`. Jogo com `-nointro -developer` para log mais verboso.
- Sem o jogo: `build\Release\TrailerSounds.exe --demo`.

## 5. Como trabalhar aqui
- Ler este arquivo antes de começar e seguir a seção "Equipe".
- Ao mexer na tela ou nos releases, olhar o `ETS2---Trailer-Control` para manter o mesmo padrão.
- Não afirmar que algo funciona no jogo sem teste real registrado.
- Respeitar §1.1 em **todo** commit.
