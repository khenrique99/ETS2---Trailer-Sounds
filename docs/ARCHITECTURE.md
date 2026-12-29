# Arquitetura (DDD em camadas)

**Situação:** as camadas existem e o código foi movido para elas. Faltam a compilação dessa mudança e a divisão dos arquivos grandes.

## Camadas

| Camada | Pasta | Conteúdo | Pode incluir |
|---|---|---|---|
| `domain` | `src/domain/` | regras puras e interfaces (portas) | só `domain` e a biblioteca padrão |
| `application` | `src/application/` | casos de uso | `domain` |
| `infrastructure` | `src/infrastructure/` | Windows, SDK da SCS, arquivos, áudio, memória | `domain`, `application` |
| `presentation` | `src/presentation/`, `app/` | painel e janela | `application`, `domain` |
| composição | `src/plugin.cpp` | cria e liga as peças | todas |

`domain` e `application` não incluem `windows.h`, SDK nem cabeçalho de `infrastructure`. Quando precisam de algo de fora, declaram uma
interface em `domain` e a `infrastructure` implementa.

`src/shared/` é infraestrutura comum ao plugin e ao app.

## O que ainda falta

- `app_bridge` mistura a orquestração dos comandos com a thread e os arquivos.
- `app/model` e `app/settings` misturam regra da tela com arquivo.
- Arquivos grandes: `app/main.cpp`, `presentation/overlay/overlay_ui.cpp`, `presentation/overlay/overlay.cpp`.

Cada mudança só termina com `scripts/build.ps1` passando (zero warnings e testes). O que só dá para conferir dentro do jogo fica
registrado como **não verificado**.
