#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace drumbuddy {
// Loader/state only. Strict JSON, including duplicate keys and Unicode.
struct Json {
    enum class Type { Null, Boolean, Number, String, Array, Object } type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string, Json> object;
    const Json& at(const std::string& key) const;
    const Json* find(const std::string& key) const;
    std::string text() const;
    double numeric() const;
    int integer(int lo, int hi) const;
    const std::vector<Json>& items(bool nonempty = false) const;
    void requireObject() const;
};
Json parseJson(std::string_view input);
std::string quoteJson(std::string_view text);
std::size_t utf8Length(std::string_view text);
}
