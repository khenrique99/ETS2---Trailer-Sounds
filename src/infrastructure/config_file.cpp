#include "infrastructure/config_file.h"

#include "shared/hotkey_combo.h"
#include "shared/ini_edit.h"
#include "shared/ipc.h"

#include <windows.h>

#include <cctype>
#include <vector>

namespace aa {

namespace {

std::string lower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isOff(const std::string &v) {
    const std::string l = lower(v);
    return l == "off" || l == "0" || l == "false" || l == "no";
}

} // namespace

Config configFromIni(const std::string &iniText) {
    Config c;
    size_t count = 0;
    const FloatField *fields = floatFields(count);
    for (size_t i = 0; i < count; ++i)
        parseNumber(ini::get(iniText, fields[i].section, fields[i].key), c.*(fields[i].member));

    const std::string brake = ini::get(iniText, "brake", "file");
    if (!brake.empty()) c.brakeFile = ipc::widen(brake);
    const std::string brakeLow = ini::get(iniText, "brake", "file_low");
    if (!brakeLow.empty()) c.brakeLowFile = ipc::widen(brakeLow);
    const std::string air = ini::get(iniText, "air_release", "file");
    if (!air.empty()) c.airFile = ipc::widen(air);

    const std::string blinker = ini::get(iniText, "blinker", "file");
    if (!blinker.empty()) c.blinkerFile = ipc::widen(blinker);

    std::string app = ini::get(iniText, "ui", "app");
    if (app.empty()) app = ini::get(iniText, "ui", "web_ui"); // nome da 1.x
    c.appEnabled = app.empty() || !isOff(app);

    // Aceita tambem os nomes em portugues do Trailer Control (jogo / externo).
    const std::string mode = lower(ini::get(iniText, "ui", "mode"));
    c.inGamePanel = !(mode == "external" || mode == "externo");

    hotkey::Combo combo;
    const std::string key = ini::get(iniText, "ui", "hotkey");
    if (hotkey::parse(key, combo)) c.hotkey = key;

    sanitize(c);
    return c;
}

std::string applyConfigToIni(const std::string &iniText, const Config &c) {
    std::vector<ini::Value> values;
    size_t count = 0;
    const FloatField *fields = floatFields(count);
    for (size_t i = 0; i < count; ++i)
        values.push_back({fields[i].section, fields[i].key, formatNumber(c.*(fields[i].member))});
    return ini::apply(iniText, values);
}

Config loadConfig(const std::wstring &iniPath) {
    std::string text;
    ipc::readAll(iniPath, text);
    return configFromIni(text);
}

bool saveConfig(const std::wstring &iniPath, const Config &c) {
    std::string text;
    ipc::readAll(iniPath, text);
    return ipc::writeAtomic(iniPath, applyConfigToIni(text, c));
}

std::wstring pluginDirectory() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&pluginDirectory), &module);
    wchar_t path[MAX_PATH * 2] = {};
    GetModuleFileNameW(module, path, static_cast<DWORD>(sizeof(path) / sizeof(path[0]) - 1));
    const std::wstring full = path;
    const size_t slash = full.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : full.substr(0, slash + 1);
}

} // namespace aa
