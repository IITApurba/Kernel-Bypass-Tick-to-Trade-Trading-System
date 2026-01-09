#include "t2t/common/config.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace t2t {
namespace {

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

}  // namespace

bool Config::set_from_line(const std::string& raw) {
    const std::string line = trim(raw.substr(0, raw.find('#')));
    if (line.empty()) return true;
    const auto eq = line.find('=');
    if (eq == std::string::npos) return false;
    const std::string key = trim(line.substr(0, eq));
    if (key.empty()) return false;
    values_[key] = trim(line.substr(eq + 1));
    return true;
}

bool Config::load_file(const std::string& path, std::string* error) {
    std::ifstream in(path);
    if (!in) {
        if (error) *error = "cannot open config file: " + path;
        return false;
    }
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
        if (!set_from_line(line)) {
            if (error) *error = path + ":" + std::to_string(number) + ": expected key = value";
            return false;
        }
    }
    return true;
}

bool Config::parse_args(int argc, char** argv, std::string* error) {
    const std::string prefix = "--config=";
    // Files first so that explicit key=value arguments win regardless of order.
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.rfind(prefix, 0) == 0 && !load_file(arg.substr(prefix.size()), error)) return false;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.rfind(prefix, 0) == 0) continue;
        if (!set_from_line(arg)) {
            if (error) *error = "bad argument: " + arg;
            return false;
        }
    }
    return true;
}

std::optional<std::string> Config::find(const std::string& key) const {
    const auto it = values_.find(key);
    if (it == values_.end()) return std::nullopt;
    return it->second;
}

std::string Config::get_string(const std::string& key, const std::string& fallback) const {
    return find(key).value_or(fallback);
}

std::int64_t Config::get_int(const std::string& key, std::int64_t fallback) const {
    const auto v = find(key);
    if (!v || v->empty()) return fallback;
    char* end = nullptr;
    const long long parsed = std::strtoll(v->c_str(), &end, 0);
    return *end == '\0' ? parsed : fallback;
}

double Config::get_double(const std::string& key, double fallback) const {
    const auto v = find(key);
    if (!v || v->empty()) return fallback;
    char* end = nullptr;
    const double parsed = std::strtod(v->c_str(), &end);
    return *end == '\0' ? parsed : fallback;
}

bool Config::get_bool(const std::string& key, bool fallback) const {
    const auto v = find(key);
    if (!v) return fallback;
    if (*v == "1" || *v == "true" || *v == "yes" || *v == "on") return true;
    if (*v == "0" || *v == "false" || *v == "no" || *v == "off") return false;
    return fallback;
}

std::vector<std::string> Config::get_list(const std::string& key) const {
    std::vector<std::string> out;
    std::stringstream ss(get_string(key, ""));
    std::string item;
    while (std::getline(ss, item, ',')) {
        item = trim(item);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

}  // namespace t2t
