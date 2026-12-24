// Kerosene - a small, strict JSON reader and writer (0.13.5, the Workshop's catalog and installed.json).
//
// RFC 8259: objects, arrays, strings (with \u escapes, surrogate pairs joined into UTF-8), numbers, true, false, null.
// Strict on purpose: the catalog is checked byte for byte by its signature, so anything that isn't plain JSON is a
// broken file, not something to guess at. At most 64 levels deep; no trailing commas, comments or NaN.
#include "workshop.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace json {
namespace {
const std::vector<Value> kNoList;

struct Reader {
    const std::string& s;
    size_t i = 0;
    std::string err;
    explicit Reader(const std::string& text) : s(text) {}

    bool fail(const char* why) {
        if (err.empty()) err = util::fmt("%s at byte %zu", why, i);
        return false;
    }
    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    }
    bool lit(const char* w) {
        const size_t n = strlen(w);
        if (s.compare(i, n, w) != 0) return fail("unexpected text");
        i += n;
        return true;
    }
    static void utf8(std::string& out, uint32_t c) {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 0x3F)); out += char(0x80 | (c & 0x3F)); }
        else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 0x3F)); out += char(0x80 | (c >> 6 & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    }
    bool hex4(uint32_t* out) {
        if (i + 4 > s.size()) return fail("short \\u escape");
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else return fail("bad \\u escape");
        }
        *out = v;
        return true;
    }
    bool string(std::string* out) {
        if (i >= s.size() || s[i] != '"') return fail("expected a string");
        ++i;
        for (;;) {
            if (i >= s.size()) return fail("unterminated string");
            const unsigned char c = static_cast<unsigned char>(s[i++]);
            if (c == '"') return true;
            if (c < 0x20) return fail("control character in a string");
            if (c != '\\') {
                *out += char(c);
                continue;
            }
            if (i >= s.size()) return fail("unterminated escape");
            switch (s[i++]) {
            case '"': *out += '"'; break;
            case '\\': *out += '\\'; break;
            case '/': *out += '/'; break;
            case 'b': *out += '\b'; break;
            case 'f': *out += '\f'; break;
            case 'n': *out += '\n'; break;
            case 'r': *out += '\r'; break;
            case 't': *out += '\t'; break;
            case 'u': {
                uint32_t c1 = 0;
                if (!hex4(&c1)) return false;
                if (c1 >= 0xD800 && c1 < 0xDC00) {  // a surrogate pair: the low half must follow
                    uint32_t c2 = 0;
                    if (i + 2 > s.size() || s[i] != '\\' || s[i + 1] != 'u') return fail("lone surrogate");
                    i += 2;
                    if (!hex4(&c2) || c2 < 0xDC00 || c2 > 0xDFFF) return fail("bad surrogate pair");
                    c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                } else if (c1 >= 0xDC00 && c1 <= 0xDFFF) {
                    return fail("lone surrogate");
                }
                utf8(*out, c1);
                break;
            }
            default: return fail("bad escape");
            }
        }
    }
    bool number(double* out) {
        const size_t start = i;
        if (i < s.size() && s[i] == '-') ++i;
        if (i >= s.size()) return fail("bad number");
        if (s[i] == '0') ++i;
        else if (s[i] >= '1' && s[i] <= '9') while (i < s.size() && isdigit(static_cast<unsigned char>(s[i]))) ++i;
        else return fail("bad number");
        if (i < s.size() && s[i] == '.') {
            ++i;
            if (i >= s.size() || !isdigit(static_cast<unsigned char>(s[i]))) return fail("bad number");
            while (i < s.size() && isdigit(static_cast<unsigned char>(s[i]))) ++i;
        }
        if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            ++i;
            if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
            if (i >= s.size() || !isdigit(static_cast<unsigned char>(s[i]))) return fail("bad number");
            while (i < s.size() && isdigit(static_cast<unsigned char>(s[i]))) ++i;
        }
        *out = strtod(s.substr(start, i - start).c_str(), nullptr);
        if (!std::isfinite(*out)) return fail("number out of range");
        return true;
    }
    bool value(Value* v, int depth) {
        if (depth > 64) return fail("nested too deeply");
        ws();
        if (i >= s.size()) return fail("unexpected end");
        const char c = s[i];
        if (c == '{') {
            v->type = Value::Object;
            ++i;
            ws();
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            for (;;) {
                ws();
                std::string key;
                if (!string(&key)) return false;
                ws();
                if (i >= s.size() || s[i] != ':') return fail("expected ':'");
                ++i;
                Value child;
                if (!value(&child, depth + 1)) return false;
                v->obj.emplace_back(std::move(key), std::move(child));
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; return true; }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            v->type = Value::Array;
            ++i;
            ws();
            if (i < s.size() && s[i] == ']') { ++i; return true; }
            for (;;) {
                Value child;
                if (!value(&child, depth + 1)) return false;
                v->arr.push_back(std::move(child));
                ws();
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; return true; }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') { v->type = Value::String; return string(&v->str); }
        if (c == 't') { v->type = Value::Bool; v->b = true; return lit("true"); }
        if (c == 'f') { v->type = Value::Bool; v->b = false; return lit("false"); }
        if (c == 'n') { v->type = Value::Null; return lit("null"); }
        v->type = Value::Number;
        return number(&v->num);
    }
};

void quoteTo(std::string& out, const std::string& s) {
    out += '"';
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) out += util::fmt("\\u%04x", c);
            else out += ch;
        }
    }
    out += '"';
}

void writeTo(std::string& out, const Value& v, bool pretty, int depth) {
    const std::string pad = pretty ? std::string(size_t(depth + 1) * 2, ' ') : std::string();
    const std::string end = pretty ? std::string(size_t(depth) * 2, ' ') : std::string();
    switch (v.type) {
    case Value::Null: out += "null"; break;
    case Value::Bool: out += v.b ? "true" : "false"; break;
    case Value::Number:
        if (std::floor(v.num) == v.num && std::fabs(v.num) < 9e15) out += util::fmt("%lld", static_cast<long long>(v.num));
        else out += util::fmt("%.17g", v.num);
        break;
    case Value::String: quoteTo(out, v.str); break;
    case Value::Array:
        if (v.arr.empty()) { out += "[]"; break; }
        out += pretty ? "[\n" : "[";
        for (size_t k = 0; k < v.arr.size(); ++k) {
            out += pad;
            writeTo(out, v.arr[k], pretty, depth + 1);
            out += k + 1 < v.arr.size() ? (pretty ? ",\n" : ",") : (pretty ? "\n" : "");
        }
        out += end + "]";
        break;
    case Value::Object:
        if (v.obj.empty()) { out += "{}"; break; }
        out += pretty ? "{\n" : "{";
        for (size_t k = 0; k < v.obj.size(); ++k) {
            out += pad;
            quoteTo(out, v.obj[k].first);
            out += pretty ? ": " : ":";
            writeTo(out, v.obj[k].second, pretty, depth + 1);
            out += k + 1 < v.obj.size() ? (pretty ? ",\n" : ",") : (pretty ? "\n" : "");
        }
        out += end + "}";
        break;
    }
}
}  // namespace

const Value* Value::get(const char* key) const {
    if (type != Object) return nullptr;
    for (const auto& kv : obj)
        if (kv.first == key) return &kv.second;
    return nullptr;
}
std::string Value::s(const char* key, const std::string& def) const {
    const Value* v = get(key);
    return v && v->type == String ? v->str : def;
}
double Value::n(const char* key, double def) const {
    const Value* v = get(key);
    return v && v->type == Number ? v->num : def;
}
bool Value::flag(const char* key, bool def) const {
    const Value* v = get(key);
    return v && v->type == Bool ? v->b : def;
}
const std::vector<Value>& Value::list(const char* key) const {
    const Value* v = get(key);
    return v && v->type == Array ? v->arr : kNoList;
}
Value& Value::set(const std::string& key, Value v) {
    type = Object;
    for (auto& kv : obj)
        if (kv.first == key) return kv.second = std::move(v);
    obj.emplace_back(key, std::move(v));
    return obj.back().second;
}
Value Value::string(std::string s) {
    Value v;
    v.type = String;
    v.str = std::move(s);
    return v;
}
Value Value::number(double d) {
    Value v;
    v.type = Number;
    v.num = d;
    return v;
}
Value Value::boolean(bool b) {
    Value v;
    v.type = Bool;
    v.b = b;
    return v;
}
Value Value::object() {
    Value v;
    v.type = Object;
    return v;
}
Value Value::array() {
    Value v;
    v.type = Array;
    return v;
}

bool parse(const std::string& text, Value* out, std::string* err) {
    Reader r(text);
    size_t start = 0;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        start = 3;  // a UTF-8 byte order mark (an editor's), not part of the JSON
    r.i = start;
    Value v;
    bool ok = r.value(&v, 0);
    if (ok) {
        r.ws();
        if (r.i != text.size()) ok = r.fail("text after the end");
    }
    if (!ok) {
        if (err) *err = r.err;
        return false;
    }
    *out = std::move(v);
    return true;
}

std::string write(const Value& v, bool pretty) {
    std::string out;
    writeTo(out, v, pretty, 0);
    if (pretty) out += '\n';
    return out;
}
}  // namespace json
