#include "domain/config.h"

#include <algorithm>
#include <locale>
#include <sstream>
#include <utility>

namespace aa {

namespace {

const FloatField kFields[] = {
    {"output", "boost_db", &Config::boostDb, 0.0f, 18.0f},
    {"brake", "loop_start_s", &Config::loopStartS, 0.0f, 600.0f, false},
    {"brake", "loop_start_low_s", &Config::loopStartLowS, 0.0f, 600.0f, false},
    {"brake", "high_from", &Config::brakeHighFrom, 0.05f, 1.0f},
    {"brake", "fade_in_ms", &Config::fadeInMs, 0.0f, 5000.0f},
    {"brake", "fade_out_ms", &Config::fadeOutMs, 0.0f, 5000.0f},
    {"brake", "volume_min", &Config::volMin, 0.0f, 1.0f},
    {"brake", "volume_max", &Config::volMax, 0.0f, 1.0f},
    {"brake", "min_speed_kmh", &Config::minSpeedKmh, 0.0f, 200.0f},
    {"air_release", "volume", &Config::airVolume, 0.0f, 1.0f},
    {"air_release", "full_brake_time_s", &Config::airFullS, 0.5f, 120.0f},
    {"air_release", "short_volume", &Config::airShortVol, 0.0f, 1.0f},
    {"air_release", "short_length_s", &Config::airShortLenS, 0.05f, 10.0f},
    {"air_release", "audible_length_s", &Config::airAudibleS, 0.1f, 10.0f},
    {"air_release", "cut_fade_ms", &Config::airCutFadeMs, 5.0f, 2000.0f},
    {"air_release", "min_brake_time_ms", &Config::airMinHoldMs, 0.0f, 10000.0f},
    {"air_release", "cooldown_ms", &Config::airCooldownMs, 0.0f, 60000.0f},
    {"air_release", "min_high_time_s", &Config::airMinHighS, 0.0f, 60.0f},
    {"blinker", "volume", &Config::blinkerVolume, 0.0f, 1.0f},
    {"trigger", "threshold_on", &Config::thresholdOn, 0.01f, 0.9f},
    {"trigger", "threshold_off", &Config::thresholdOff, 0.0f, 0.9f},
};

} // namespace

const FloatField *floatFields(size_t &count) {
    count = sizeof(kFields) / sizeof(kFields[0]);
    return kFields;
}

const FloatField *findField(const std::string &id) {
    for (const FloatField &f : kFields)
        if (f.id() == id) return &f;
    return nullptr;
}

void sanitize(Config &c) {
    for (const FloatField &f : kFields) {
        float &v = c.*(f.member);
        v = std::min(f.high, std::max(f.low, v));
    }
    if (c.thresholdOff >= c.thresholdOn) c.thresholdOff = c.thresholdOn * 0.5f;
    if (c.volMax < c.volMin) std::swap(c.volMin, c.volMax);
    if (c.airShortLenS > c.airAudibleS) c.airShortLenS = c.airAudibleS;
}

std::string formatNumber(float v) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << v;
    return text.str();
}

bool parseNumber(const std::string &text, float &out) {
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    float v = 0.0f;
    if (!(in >> v)) return false;
    char extra = 0;
    if (in >> extra) return false; // "1.5abc"
    out = v;
    return true;
}

} // namespace aa
