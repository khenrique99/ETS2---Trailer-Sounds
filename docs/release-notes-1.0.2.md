**🇧🇷 Português** · [🇺🇸 English](#-english)

## Trailer Sounds 1.0.2 — ETS2 1.62.x

Corrige o painel dentro do jogo ao lado de outros plugins e overlays.

> O painel e o mouse foram testados dentro do ETS2. O caso com o overlay do Steam ligado ainda não foi. Salve o jogo antes de usar.

### Mudanças
- O painel abre e funciona junto com outros plugins que desenham na tela, sem fechar o jogo.
- Com o painel aberto, o mouse e o teclado não mexem mais no jogo, e o ponteiro anda livre (volante e pedais continuam funcionando).
- O atalho padrão agora é **Ctrl + Q**.

### Compatibilidade

| | |
|---|---|
| Jogo | Euro Truck Simulator 2 **1.62.x** (Steam, 64 bits) |
| Sistema | Windows 10/11 64 bits |
| Multiplayer | single-player e multiplayer; no TruckersMP o painel dentro do jogo fica desligado (só toca áudio local) |

**O jogo fecha ao entrar no perfil com outro plugin instalado?** Tente trocar `mode=game` por `mode=external` no `trailer_sounds.ini`: o painel passa a abrir em janela separada.

**Quer manter o atalho antigo?** Use `hotkey=CTRL+PLUS` no `trailer_sounds.ini`. O ETS2 usa a tecla Q em algumas ações, que podem disparar junto com o novo.

### Instalação

1. Baixe **`TrailerSounds-v1.0.2-ETS2-1.62.x-plugins.zip`** (abaixo, em *Assets*).
2. Extraia **dentro** de `...\steamapps\common\Euro Truck Simulator 2\bin\win_x64\plugins\` (crie a pasta `plugins` se não existir).
3. Abra o jogo e aceite o aviso de **"SDK features"**.
4. Dentro do jogo, **Ctrl + Q** abre o painel (uns 10 segundos depois de o jogo carregar o plugin).

### Arquivos

| Arquivo | Para quê |
|---|---|
| `TrailerSounds-v1.0.2-ETS2-1.62.x-plugins.zip` | **tudo que vai na pasta `plugins`** (DLL, `.ini`, app, sons e licenças) |

Roteiro de teste no jogo: [docs/TESTE-NO-JOGO.md](https://github.com/khenrique99/ETS2---Trailer-Sounds/blob/main/docs/TESTE-NO-JOGO.md) · Problemas: abra uma [issue](https://github.com/khenrique99/ETS2---Trailer-Sounds/issues).

---

## 🇺🇸 English

## Trailer Sounds 1.0.2 — ETS2 1.62.x

Fixes the in-game panel alongside other plugins and overlays.

> The panel and the mouse were tested inside ETS2. The case with the Steam overlay on has not been yet. Save your game before using it.

### Changes
- The panel opens and works alongside other on-screen plugins, without closing the game.
- With the panel open, mouse and keyboard no longer move the game, and the pointer moves freely (wheel and pedals still work).
- The default shortcut is now **Ctrl + Q**.

### Compatibility

| | |
|---|---|
| Game | Euro Truck Simulator 2 **1.62.x** (Steam, 64-bit) |
| System | Windows 10/11 64-bit |
| Multiplayer | single-player and multiplayer; on TruckersMP the in-game panel is off (it only plays local audio) |

**Does the game close when entering the profile with another plugin installed?** Try changing `mode=game` to `mode=external` in `trailer_sounds.ini`: the panel then opens in a separate window.

**Want to keep the old shortcut?** Use `hotkey=CTRL+PLUS` in `trailer_sounds.ini`. ETS2 uses the Q key for some actions, which may fire together with the new one.

### Install

1. Download **`TrailerSounds-v1.0.2-ETS2-1.62.x-plugins.zip`** (below, under *Assets*).
2. Extract it **into** `...\steamapps\common\Euro Truck Simulator 2\bin\win_x64\plugins\` (create the `plugins` folder if needed).
3. Start the game and accept the **"SDK features"** prompt.
4. In game, **Ctrl + Q** opens the panel (about 10 seconds after the game loads the plugin).

### Files

| File | Purpose |
|---|---|
| `TrailerSounds-v1.0.2-ETS2-1.62.x-plugins.zip` | **everything for the `plugins` folder** (DLL, `.ini`, app, sounds and licenses) |

In-game test script: [docs/TESTING-IN-GAME.md](https://github.com/khenrique99/ETS2---Trailer-Sounds/blob/main/docs/TESTING-IN-GAME.md) · Problems: open an [issue](https://github.com/khenrique99/ETS2---Trailer-Sounds/issues).
