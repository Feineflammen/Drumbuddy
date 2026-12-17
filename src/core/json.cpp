#include "core/json.h"
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace drumbuddy {
namespace {
[[noreturn]] void bad(const char* message) { throw std::runtime_error(message); }
void utf8(std::string& s, unsigned c) {
    if (c < 0x80) s += static_cast<char>(c);
    else if (c < 0x800) { s += static_cast<char>(0xc0 | (c >> 6)); s += static_cast<char>(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += static_cast<char>(0xe0 | (c >> 12)); s += static_cast<char>(0x80 | ((c >> 6) & 63)); s += static_cast<char>(0x80 | (c & 63)); }
    else { s += static_cast<char>(0xf0 | (c >> 18)); s += static_cast<char>(0x80 | ((c >> 12) & 63)); s += static_cast<char>(0x80 | ((c >> 6) & 63)); s += static_cast<char>(0x80 | (c & 63)); }
}
class Parser {
    std::string_view s;
    std::size_t p = 0, nodes = 0;
    char peek() const { return p < s.size() ? s[p] : '\0'; }
    void ws() { while (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t') ++p; }
    void expect(char c) { if (peek() != c || p == s.size()) bad("JSON: unexpected character"); ++p; }
    unsigned hex4() {
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = peek(); if (p == s.size()) bad("JSON: truncated Unicode escape"); ++p;
            int n = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (n < 0) bad("JSON: invalid Unicode escape"); v = v * 16 + static_cast<unsigned>(n);
        }
        return v;
    }
    std::string str() {
        expect('"'); std::string out;
        while (peek() != '"') {
            if (p == s.size() || static_cast<unsigned char>(peek()) < 32) bad("JSON: invalid string");
            char c = s[p++];
            if (c != '\\') { out += c; continue; }
            if (p == s.size()) bad("JSON: truncated escape");
            c = s[p++];
            switch (c) {
            case '"': case '\\': case '/': out += c; break;
            case 'b': out += '\b'; break; case 'f': out += '\f'; break;
            case 'n': out += '\n'; break; case 'r': out += '\r'; break; case 't': out += '\t'; break;
            case 'u': {
                unsigned v = hex4();
                if (v >= 0xd800 && v <= 0xdbff) {
                    expect('\\'); expect('u'); unsigned low = hex4();
                    if (low < 0xdc00 || low > 0xdfff) bad("JSON: invalid surrogate pair");
                    v = 0x10000 + ((v - 0xd800) << 10) + low - 0xdc00;
                } else if (v >= 0xdc00 && v <= 0xdfff) bad("JSON: unpaired surrogate");
                utf8(out, v); break;
            }
            default: bad("JSON: unknown escape");
            }
        }
        ++p; utf8Length(out); return out;
    }
    Json value(unsigned depth) {
        if (depth > 64 || ++nodes > 1000000) bad("JSON: complexity limit exceeded");
        ws(); Json v;
        if (peek() == '{') {
            ++p; v.type = Json::Type::Object; ws();
            if (peek() != '}') for (;;) {
                ws(); auto k = str(); ws(); expect(':'); auto item = value(depth + 1);
                if (!v.object.emplace(k, std::move(item)).second) bad("JSON: duplicate object key");
                ws(); if (peek() != ',') break; ++p;
            }
            expect('}');
        } else if (peek() == '[') {
            ++p; v.type = Json::Type::Array; ws();
            if (peek() != ']') for (;;) { v.array.push_back(value(depth + 1)); ws(); if (peek() != ',') break; ++p; }
            expect(']');
        } else if (peek() == '"') { v.type = Json::Type::String; v.string = str(); }
        else if (s.substr(p, 4) == "null") p += 4;
        else if (s.substr(p, 4) == "true") { p += 4; v.type = Json::Type::Boolean; v.boolean = true; }
        else if (s.substr(p, 5) == "false") { p += 5; v.type = Json::Type::Boolean; }
        else {
            const auto start = p;
            if (peek() == '-') ++p;
            if (peek() == '0') ++p;
            else { if (peek() < '1' || peek() > '9') bad("JSON: expected value"); while (peek() >= '0' && peek() <= '9') ++p; }
            if (peek() == '.') { ++p; if (peek() < '0' || peek() > '9') bad("JSON: fraction missing"); while (peek() >= '0' && peek() <= '9') ++p; }
            if (peek() == 'e' || peek() == 'E') { ++p; if (peek() == '+' || peek() == '-') ++p; if (peek() < '0' || peek() > '9') bad("JSON: exponent missing"); while (peek() >= '0' && peek() <= '9') ++p; }
            v.type = Json::Type::Number;
            const auto r = std::from_chars(s.data() + start, s.data() + p, v.number);
            if (r.ec != std::errc{} || r.ptr != s.data() + p || !std::isfinite(v.number)) bad("JSON: number out of range");
        }
        return v;
    }
public:
    explicit Parser(std::string_view input) : s(input) {}
    Json run() { if (s.size() > 16 * 1024 * 1024) bad("JSON: file exceeds 16 MiB"); auto v = value(0); ws(); if (p != s.size()) bad("JSON: trailing data"); return v; }
};
}
std::size_t utf8Length(std::string_view s) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < s.size(); ++count) {
        unsigned c = static_cast<unsigned char>(s[i++]), n = 0, min = 0;
        if (c < 0x80) continue;
        if (c >= 0xc2 && c <= 0xdf) { n = 1; c &= 31; min = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { n = 2; c &= 15; min = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { n = 3; c &= 7; min = 0x10000; }
        else bad("Invalid UTF-8");
        for (unsigned j = 0; j < n; ++j) { if (i == s.size()) bad("Truncated UTF-8"); unsigned b = static_cast<unsigned char>(s[i++]); if ((b & 0xc0) != 0x80) bad("Invalid UTF-8 continuation"); c = (c << 6) | (b & 63); }
        if (c < min || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) bad("Invalid UTF-8 code point");
    }
    return count;
}
Json parseJson(std::string_view s) { return Parser(s).run(); }
void Json::requireObject() const { if (type != Type::Object) bad("JSON: expected object"); }
const Json* Json::find(const std::string& key) const { requireObject(); auto i = object.find(key); return i == object.end() ? nullptr : &i->second; }
const Json& Json::at(const std::string& key) const { auto p = find(key); if (!p) throw std::runtime_error("Missing field: " + key); return *p; }
std::string Json::text() const { if (type != Type::String) bad("JSON: expected text"); return string; }
double Json::numeric() const { if (type != Type::Number) bad("JSON: expected number"); return number; }
int Json::integer(int lo, int hi) const { auto v = numeric(); if (v < lo || v > hi || std::floor(v) != v) bad("JSON: integer out of range"); return static_cast<int>(v); }
const std::vector<Json>& Json::items(bool nonempty) const { if (type != Type::Array || (nonempty && array.empty())) bad("JSON: expected nonempty array"); return array; }
std::string quoteJson(std::string_view s) {
    utf8Length(s); std::string out = "\""; const char* hex = "0123456789abcdef";
    for (unsigned char c : s) { if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); } else if (c < 32) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; } else out += static_cast<char>(c); }
    return out + '"';
}
}
