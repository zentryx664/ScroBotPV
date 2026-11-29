#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// A small MessagePack reader and writer. It only supports what replay files need:
// nil, booleans, numbers, strings, arrays and maps with string keys.
namespace scro::mp {

struct Value {
    enum class Type { Nil, Bool, Int, Float, Str, Array, Map };
    Type type = Type::Nil;
    bool b = false;
    std::int64_t i = 0;
    double f = 0.0;
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> m;

    static Value boolean(bool v) { Value x; x.type = Type::Bool; x.b = v; return x; }
    static Value integer(std::int64_t v) { Value x; x.type = Type::Int; x.i = v; return x; }
    static Value real(double v) { Value x; x.type = Type::Float; x.f = v; return x; }
    static Value str(std::string v) { Value x; x.type = Type::Str; x.s = std::move(v); return x; }
    static Value array() { Value x; x.type = Type::Array; return x; }
    static Value map() { Value x; x.type = Type::Map; return x; }

    void push(Value v) { a.push_back(std::move(v)); }
    void set(std::string key, Value v) { m.emplace_back(std::move(key), std::move(v)); }

    Value const* get(std::string const& key) const {
        for (auto const& kv : m) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    bool isNumber() const { return type == Type::Int || type == Type::Float; }
    double number(double fallback = 0.0) const {
        if (type == Type::Int) return static_cast<double>(i);
        if (type == Type::Float) return f;
        if (type == Type::Bool) return b ? 1.0 : 0.0;
        return fallback;
    }
    std::int64_t integerOr(std::int64_t fallback) const {
        if (type == Type::Int) return i;
        if (type == Type::Float) return static_cast<std::int64_t>(f);
        if (type == Type::Bool) return b ? 1 : 0;
        return fallback;
    }
    bool boolOr(bool fallback) const {
        if (type == Type::Bool) return b;
        if (type == Type::Int) return i != 0;
        return fallback;
    }
};

bool decode(std::vector<std::uint8_t> const& data, Value& out);   // false if the data is damaged
std::vector<std::uint8_t> encode(Value const& value);
}
