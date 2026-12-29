#include "application/command.h"

#include <sstream>
#include <utility>

namespace aa {

namespace {

constexpr size_t kMaxWord = 32;
constexpr size_t kMaxArgs = 2;

bool isActionChar(char c) { return (c >= 'a' && c <= 'z') || c == '_'; }

bool isArgChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
           c == '+' || c == '-';
}

template <typename Pred> bool allOf(const std::string &s, Pred pred) {
    if (s.empty() || s.size() > kMaxWord) return false;
    for (char c : s)
        if (!pred(c)) return false;
    return true;
}

} // namespace

bool parseCommandLine(const std::string &line, Command &out) {
    std::istringstream ss(line);
    Command c;
    if (!(ss >> c.seq >> c.action) || c.seq <= 0) return false;
    if (!allOf(c.action, isActionChar)) return false;
    std::string arg;
    while (ss >> arg) {
        if (c.args.size() == kMaxArgs || !allOf(arg, isArgChar)) return false;
        c.args.push_back(arg);
    }
    out = std::move(c);
    return true;
}

} // namespace aa
