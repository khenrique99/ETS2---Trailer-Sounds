cmake_minimum_required(VERSION 3.20)

# Versao unica em src/version.h
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/version.h" AA_VERSION_LINE REGEX "define TRAILER_SOUNDS_VERSION \"")
string(REGEX MATCH "[0-9]+\.[0-9]+\.[0-9]+" AA_VERSION "${AA_VERSION_LINE}")
project(trailer_sounds VERSION ${AA_VERSION} LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Otimizacao entre arquivos (/GL + /LTCG no MSVC) so no Release: codigo menor e um pouco mais rapido
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

# Runtime estatico: o usuario nao precisa instalar o VC++ Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(AA_DEFINES WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
set(AA_MSVC_OPTIONS /W4 /permissive- /utf-8 /WX)

function(aa_target_defaults target)
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/app")
    target_compile_definitions(${target} PRIVATE ${AA_DEFINES})
    if(MSVC)
        target_compile_options(${target} PRIVATE ${AA_MSVC_OPTIONS})
    endif()
endfunction()

# ---------------------------------------------------------------- domain: regras puras, sem Windows
add_library(aa_domain STATIC
    src/domain/config.cpp
    src/domain/wav.cpp
    src/domain/brake_sounds.cpp
    src/domain/blinker_alarm.cpp
)
aa_target_defaults(aa_domain)

# ---------------------------------------------------------------- application: casos de uso
add_library(aa_application STATIC
    src/application/command.cpp
    src/application/settings_commands.cpp
)
aa_target_defaults(aa_application)
target_link_libraries(aa_application PUBLIC aa_domain)

# ---------------------------------------------------------------- infraestrutura testavel (sem o SDK)
add_library(aa_core STATIC
    src/infrastructure/config_file.cpp
    src/infrastructure/wav_file.cpp
    src/infrastructure/legacy_install.cpp
    src/infrastructure/command_inbox.cpp
    src/infrastructure/status_writer.cpp
    src/shared/ini_edit.cpp
    src/shared/hotkey_combo.cpp
)
aa_target_defaults(aa_core)
target_link_libraries(aa_core PUBLIC aa_application)

# ---------------------------------------------------------------- Dear ImGui (painel dentro do jogo)
# Dear ImGui (MIT), baixado no configure; nao e versionado. So o necessario para DX11 + Win32.
# Sem /WX: e codigo de terceiros.
include(FetchContent)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)
add_library(imgui_aa STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp")
target_include_directories(imgui_aa SYSTEM PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
target_compile_definitions(imgui_aa PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
    IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)
target_link_libraries(imgui_aa PUBLIC d3d11 dxgi dwmapi)

# ---------------------------------------------------------------- MinHook (desvio do Present)
# MinHook (BSD 2-Clause), baixado no configure; nao e versionado.
# A CMP0091 faz o projeto antigo dele respeitar o runtime estatico escolhido acima.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG v1.3.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(minhook)

# ---------------------------------------------------------------- plugin (DLL do jogo)
# Usa src/infrastructure/scs_sdk_min.h: nao precisa baixar o SCS SDK.
add_library(trailer_sounds SHARED
    src/plugin.cpp
    src/infrastructure/log.cpp
    src/infrastructure/audio_engine.cpp
    src/infrastructure/app_bridge.cpp
    src/infrastructure/app_launcher.cpp
    src/infrastructure/hotkeys.cpp
    src/presentation/overlay/overlay.cpp
    src/presentation/overlay/overlay_ui.cpp
    src/presentation/overlay/present_hook.cpp
    src/presentation/overlay/input_hook.cpp
    app/prefs.cpp
    app/texts.cpp
    src/exports.def
)
aa_target_defaults(trailer_sounds)
target_link_libraries(trailer_sounds PRIVATE aa_core imgui_aa minhook dinput8 dxguid xaudio2 ole32 shell32 user32)
set_target_properties(trailer_sounds PROPERTIES PREFIX "")

# .ini e sons ao lado da DLL (mesmo layout da pasta plugins do jogo)
add_custom_command(TARGET trailer_sounds POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/config/trailer_sounds.ini" "$<TARGET_FILE_DIR:trailer_sounds>/trailer_sounds.ini"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:trailer_sounds>/trailer_sounds"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/assets/sounds/brake_loop.wav"
        "${CMAKE_SOURCE_DIR}/assets/sounds/brake_loop_low.wav"
        "${CMAKE_SOURCE_DIR}/assets/sounds/air_release.wav"
        "$<TARGET_FILE_DIR:trailer_sounds>/trailer_sounds/")

# ---------------------------------------------------------------- app externo (janela)
add_executable(trailer_sounds_app WIN32
    app/main.cpp
    app/ui.cpp
    app/model.cpp
    app/texts.cpp
    app/settings.cpp
    app/prefs.cpp
    app/json.cpp
    app/app.rc
)
aa_target_defaults(trailer_sounds_app)
target_link_libraries(trailer_sounds_app PRIVATE aa_core user32 gdi32 gdiplus shell32 ole32 comctl32 dwmapi)
set_target_properties(trailer_sounds_app PROPERTIES OUTPUT_NAME "TrailerSounds")
if(MSVC)
    # O manifesto vem do app.rc (DPI por monitor, controles v6, UTF-8)
    target_link_options(trailer_sounds_app PRIVATE /MANIFEST:NO)
endif()

# ---------------------------------------------------------------- testes (sem o jogo)
enable_testing()
add_executable(aa_tests tests/tests.cpp app/json.cpp app/model.cpp app/texts.cpp)
aa_target_defaults(aa_tests)
target_link_libraries(aa_tests PRIVATE aa_core shell32 ole32)
add_test(NAME aa_tests COMMAND aa_tests)

# "Jogo falso": carrega a DLL real pelo SDK, simula o pedal e conversa como o app.
add_executable(fake_game tests/fake_game.cpp app/json.cpp)
aa_target_defaults(fake_game)
target_link_libraries(fake_game PRIVATE minhook dinput8 dxguid shell32 ole32 user32 gdi32 d3d11 dxgi)
add_dependencies(fake_game trailer_sounds)
add_test(NAME plugin_selftest COMMAND fake_game "$<TARGET_FILE:trailer_sounds>" --selftest)
