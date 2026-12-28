// Um texto JSON em memória, para ler ficheiros que vêm de fora (os cenários 3D). Nunca confia neles: o que não existe ou é de outra espécie lê-se
// como vazio, e um ficheiro estragado dá erro em vez de meio documento.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace studio::json {

class Value {
public:
    enum Kind : uint8_t { Null, Bool, Number, Text, List, Object };
    Kind kind = Null;
    double number = 0;
    std::string text;
    std::vector<Value> items;               // da lista, ou os valores do objeto
    std::vector<std::string> names;         // do objeto, a par de [items]

    static const Value& none() { static const Value v; return v; }
    const Value& operator[](const char* name) const {
        if (kind == Object) for (size_t i = 0; i < items.size(); ++i) if (names[i] == name) return items[i];
        return none();
    }
    const Value& at(size_t i) const { return kind == List && i < items.size() ? items[i] : none(); }
    size_t size() const { return kind == List ? items.size() : 0; }
    explicit operator bool() const { return kind != Null; }
    double num(double other = 0) const { return kind == Number ? number : other; }
    float real(float other = 0) const { return kind == Number ? static_cast<float>(number) : other; }
    /** Um número inteiro que cabe em [0, 2^53); senão -1. É para índices e tamanhos. */
    int64_t index() const { return kind == Number && number >= 0 && number < 9007199254740992.0 && number == std::floor(number) ? static_cast<int64_t>(number) : -1; }
    bool yes() const { return kind == Bool && number != 0; }
    const std::string& str() const { return text; }
};

class Parser {
public:
    Parser(const char* p, size_t n) : p_(p), end_(p + n) {}
    bool parse(Value* out) {
        if (end_ - p_ >= 3 && !std::memcmp(p_, "\xEF\xBB\xBF", 3)) p_ += 3;
        if (!value(out, 0)) return false;
        blank();
        while (p_ < end_ && *p_ == 0) ++p_;  // há quem encha o fim com zeros
        return p_ == end_;
    }

private:
    static constexpr int kDeep = 64;
    void blank() { while (p_ < end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_; }
    bool word(const char* w) { const size_t n = std::strlen(w); if (static_cast<size_t>(end_ - p_) < n || std::memcmp(p_, w, n)) return false; p_ += n; return true; }
    bool value(Value* v, int deep) {
        blank();
        if (p_ >= end_ || deep > kDeep) return false;
        switch (*p_) {
            case '{':
            case '[': {
                const bool object = *p_ == '{';
                const char last = object ? '}' : ']';
                v->kind = object ? Value::Object : Value::List;
                ++p_;
                blank();
                if (p_ < end_ && *p_ == last) { ++p_; return true; }
                for (;;) {
                    if (object) {
                        blank();
                        v->names.emplace_back();
                        if (!string(&v->names.back())) return false;
                        blank();
                        if (p_ >= end_ || *p_++ != ':') return false;
                    }
                    v->items.emplace_back();
                    if (!value(&v->items.back(), deep + 1)) return false;
                    blank();
                    if (p_ >= end_) return false;
                    const char c = *p_++;
                    if (c == last) return true;
                    if (c != ',') return false;
                }
            }
            case '"': v->kind = Value::Text; return string(&v->text);
            case 't': v->kind = Value::Bool; v->number = 1; return word("true");
            case 'f': v->kind = Value::Bool; return word("false");
            case 'n': return word("null");
            default: return number(v);
        }
    }
    bool number(Value* v) {
        char some[64];
        size_t n = 0;
        while (p_ < end_ && n + 1 < sizeof some && (std::strchr("+-.eE", *p_) ? *p_ != 0 : *p_ >= '0' && *p_ <= '9')) some[n++] = *p_++;
        some[n] = 0;
        char* stop = nullptr;
        v->number = std::strtod(some, &stop);
        v->kind = Value::Number;
        return n > 0 && stop == some + n && std::isfinite(v->number);
    }
    static void utf8(std::string* s, uint32_t c) {
        if (c < 0x80) { s->push_back(static_cast<char>(c)); return; }
        const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
        s->push_back(static_cast<char>((more == 1 ? 0xC0 : more == 2 ? 0xE0 : 0xF0) | (c >> (6 * more))));
        for (int i = more - 1; i >= 0; --i) s->push_back(static_cast<char>(0x80 | ((c >> (6 * i)) & 0x3F)));
    }
    bool four(uint32_t* c) {
        if (end_ - p_ < 4) return false;
        *c = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = *p_++;
            const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (d < 0) return false;
            *c = *c * 16 + static_cast<uint32_t>(d);
        }
        return true;
    }
    bool string(std::string* s) {
        if (p_ >= end_ || *p_ != '"') return false;
        for (++p_; p_ < end_;) {
            const char c = *p_++;
            if (c == '"') return true;
            if (c != '\\') { s->push_back(c); continue; }
            if (p_ >= end_) return false;
            switch (const char e = *p_++) {
                case 'n': s->push_back('\n'); break;
                case 't': s->push_back('\t'); break;
                case 'r': s->push_back('\r'); break;
                case 'b': s->push_back('\b'); break;
                case 'f': s->push_back('\f'); break;
                case 'u': {
                    uint32_t u, low;
                    if (!four(&u)) return false;
                    if (u >= 0xD800 && u < 0xDC00) {
                        if (!word("\\u") || !four(&low) || low < 0xDC00 || low > 0xDFFF) return false;
                        u = 0x10000 + ((u - 0xD800) << 10) + (low - 0xDC00);
                    }
                    utf8(s, u);
                    break;
                }
                default: if (!std::strchr("\"\\/", e)) return false; s->push_back(e);
            }
        }
        return false;
    }
    const char* p_;
    const char* end_;
};

inline bool parse(const char* text, size_t n, Value* out) { *out = {}; return Parser(text, n).parse(out); }

}  // namespace studio::json
