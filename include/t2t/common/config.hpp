#pragma once
// Minimal "key = value" configuration with '#' comments. Command-line arguments
// of the form key=value override values read from the file.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace t2t {

class Config {
public:
    /// Returns false if the file cannot be opened or a line is malformed.
    bool load_file(const std::string& path, std::string* error = nullptr);

    /// Applies argv entries: "--config=path" loads a file, "k=v" sets a key.
    bool parse_args(int argc, char** argv, std::string* error = nullptr);

    void set(const std::string& key, const std::string& value) { values_[key] = value; }
    bool has(const std::string& key) const { return values_.count(key) != 0; }

    std::string get_string(const std::string& key, const std::string& fallback) const;
    std::int64_t get_int(const std::string& key, std::int64_t fallback) const;
    double get_double(const std::string& key, double fallback) const;
    bool get_bool(const std::string& key, bool fallback) const;
    std::vector<std::string> get_list(const std::string& key) const;

private:
    std::optional<std::string> find(const std::string& key) const;
    bool set_from_line(const std::string& line);

    std::map<std::string, std::string> values_;
};

}  // namespace t2t
