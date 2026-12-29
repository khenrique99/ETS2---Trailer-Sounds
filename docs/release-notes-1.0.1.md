**🇧🇷 Português** · [🇺🇸 English](#-english)

## Trailer Sounds 1.0.1 — ETS2 1.62.x

Download menor e plugin mais leve.

> Esta versão passou nos testes automáticos, mas ainda não foi testada dentro do ETS2. Salve o jogo antes de usar.

### Mudanças
- O download fica bem menor: o som do freio de temperatura alta passa a ter 7 segundos (antes, 37).
- O recálculo do **Ganho** passa a rodar em segundo plano, para não engasgar o jogo, e o plugin usa menos memória.
- Os sons carregam em segundo plano e o plugin deixa de gravar em `Documentos` o tempo todo.

### Compatibilidade

| | |
|---|---|
| Jogo | Euro Truck Simulator 2 **1.62.x** (Steam, 64 bits) |
| Sistema | Windows 10/11 64 bits |
| Multiplayer | single-player e multiplayer; no TruckersMP o painel dentro do jogo fica desligado (só toca áudio local) |

**O jogo fecha ao entrar no perfil com outro plugin instalado?** Tente trocar `mode=game` por `mode=external` no `trailer_sounds.ini`: o painel passa a abrir em janela separada.

**Mudou `loop_start_s` para mais de 7 no `.ini`?** Volte para `2.0`.

### Instalação

1. Baixe **`TrailerSounds-v1.0.1-ETS2-1.62.x-plugins.zip`** (abaixo, em *Assets*).
2. Extraia **dentro** de `...\steamapps\common\Euro Truck Simulator 2\bin\win_x64\plugins\` (crie a pasta `plugins` se não existir).
3. Abra o jogo e aceite o aviso de **"SDK features"**.
4. Dentro do jogo, **Ctrl + =** abre o painel.

### Arquivos

| Arquivo | Para quê |
|---|---|
| `TrailerSounds-v1.0.1-ETS2-1.62.x-plugins.zip` | **tudo que vai na pasta `plugins`** (DLL, `.ini`, app, sons e licenças) |

Roteiro de teste no jogo: [docs/TESTE-NO-JOGO.md](https://github.com/khenrique99/ETS2---Trailer-Sounds/blob/main/docs/TESTE-NO-JOGO.md) · Problemas: abra uma [issue](https://github.com/khenrique99/ETS2---Trailer-Sounds/issues).

---

## 🇺🇸 English

## Trailer Sounds 1.0.1 — ETS2 1.62.x

Smaller download and a lighter plugin.

> This version passed the automated tests but has not been tested inside ETS2 yet. Save your game before using it.

### Changes
- Much smaller download: the high temperature brake sound is now 7 seconds long (was 37).
- The **Gain** recalculation now runs in the background, to avoid stuttering the game, and the plugin uses less memory.
- Sounds load in the background and the plugin stops writing to `Documents` all the time.

### Compatibility

| | |
|---|---|
| Game | Euro Truck Simulator 2 **1.62.x** (Steam, 64-bit) |
| System | Windows 10/11 64-bit |
| Multiplayer | single-player and multiplayer; on TruckersMP the in-game panel is off (it only plays local audio) |

**Does the game close when entering the profile with another plugin installed?** Try changing `mode=game` to `mode=external` in `trailer_sounds.ini`: the panel then opens in a separate window.

**Did you set `loop_start_s` above 7 in the `.ini`?** Set it back to `2.0`.

### Install

1. Download **`TrailerSounds-v1.0.1-ETS2-1.62.x-plugins.zip`** (below, under *Assets*).
2. Extract it **into** `...\steamapps\common\Euro Truck Simulator 2\bin\win_x64\plugins\` (create the `plugins` folder if needed).
3. Start the game and accept the **"SDK features"** prompt.
4. In game, **Ctrl + =** opens the panel.

### Files

| File | Purpose |
|---|---|
| `TrailerSounds-v1.0.1-ETS2-1.62.x-plugins.zip` | **everything for the `plugins` folder** (DLL, `.ini`, app, sounds and licenses) |

In-game test script: [docs/TESTING-IN-GAME.md](https://github.com/khenrique99/ETS2---Trailer-Sounds/blob/main/docs/TESTING-IN-GAME.md) · Problems: open an [issue](https://github.com/khenrique99/ETS2---Trailer-Sounds/issues).
