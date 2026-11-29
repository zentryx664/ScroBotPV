#include "Macro/MsgPack.hpp"
#include <cstring>
#include <limits>

namespace scro::mp {
namespace {
constexpr int kMaxDepth = 24;
constexpr std::uint64_t kMaxItems = 4'000'000;

struct Reader {
    std::uint8_t const* p;
    std::uint8_t const* end;

    bool have(std::size_t n) const { return static_cast<std::size_t>(end - p) >= n; }
    bool uint(int bytes, std::uint64_t& out) {
        if (!have(static_cast<std::size_t>(bytes))) return false;
        out = 0;
        for (int k = 0; k < bytes; ++k) out = (out << 8) | *p++;
        return true;
    }
};

bool readValue(Reader& r, Value& out, int depth);

bool readString(Reader& r, std::uint64_t length, Value& out) {
    if (!r.have(static_cast<std::size_t>(length))) return false;
    out = Value::str(std::string(reinterpret_cast<char const*>(r.p), static_cast<std::size_t>(length)));
    r.p += length;
    return true;
}

bool readArray(Reader& r, std::uint64_t count, Value& out, int depth) {
    if (count > kMaxItems || count > static_cast<std::uint64_t>(r.end - r.p)) return false;   // every item needs a byte
    out = Value::array();
    out.a.reserve(static_cast<std::size_t>(count));
    for (std::uint64_t k = 0; k < count; ++k) {
        Value item;
        if (!readValue(r, item, depth + 1)) return false;
        out.a.push_back(std::move(item));
    }
    return true;
}

bool readMap(Reader& r, std::uint64_t count, Value& out, int depth) {
    if (count > kMaxItems || count * 2 > static_cast<std::uint64_t>(r.end - r.p)) return false;
    out = Value::map();
    for (std::uint64_t k = 0; k < count; ++k) {
        Value key, val;
        if (!readValue(r, key, depth + 1)) return false;
        if (!readValue(r, val, depth + 1)) return false;
        std::string name;
        if (key.type == Value::Type::Str) name = key.s;
        else if (key.type == Value::Type::Int) name = std::to_string(key.i);
        else return false;
        out.m.emplace_back(std::move(name), std::move(val));
    }
    return true;
}

bool readValue(Reader& r, Value& out, int depth) {
    if (depth > kMaxDepth || !r.have(1)) return false;
    std::uint8_t const tag = *r.p++;
    std::uint64_t n = 0;

    if (tag <= 0x7f) { out = Value::integer(tag); return true; }
    if (tag >= 0xe0) { out = Value::integer(static_cast<std::int8_t>(tag)); return true; }
    if (tag >= 0xa0 && tag <= 0xbf) return readString(r, tag & 0x1f, out);
    if (tag >= 0x90 && tag <= 0x9f) return readArray(r, tag & 0x0f, out, depth);
    if (tag >= 0x80 && tag <= 0x8f) return readMap(r, tag & 0x0f, out, depth);

    switch (tag) {
        case 0xc0: out = Value(); return true;
        case 0xc2: out = Value::boolean(false); return true;
        case 0xc3: out = Value::boolean(true); return true;
        case 0xc4: case 0xd9: return r.uint(1, n) && readString(r, n, out);
        case 0xc5: case 0xda: return r.uint(2, n) && readString(r, n, out);
        case 0xc6: case 0xdb: return r.uint(4, n) && readString(r, n, out);
        case 0xca: {
            if (!r.uint(4, n)) return false;
            auto bits = static_cast<std::uint32_t>(n);
            float v;
            std::memcpy(&v, &bits, 4);
            out = Value::real(v);
            return true;
        }
        case 0xcb: {
            if (!r.uint(8, n)) return false;
            double v;
            std::memcpy(&v, &n, 8);
            out = Value::real(v);
            return true;
        }
        case 0xcc: if (!r.uint(1, n)) return false; out = Value::integer(static_cast<std::int64_t>(n)); return true;
        case 0xcd: if (!r.uint(2, n)) return false; out = Value::integer(static_cast<std::int64_t>(n)); return true;
        case 0xce: if (!r.uint(4, n)) return false; out = Value::integer(static_cast<std::int64_t>(n)); return true;
        case 0xcf:
            if (!r.uint(8, n)) return false;
            out = Value::integer(n > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
                ? std::numeric_limits<std::int64_t>::max() : static_cast<std::int64_t>(n));
            return true;
        case 0xd0: if (!r.uint(1, n)) return false; out = Value::integer(static_cast<std::int8_t>(n)); return true;
        case 0xd1: if (!r.uint(2, n)) return false; out = Value::integer(static_cast<std::int16_t>(n)); return true;
        case 0xd2: if (!r.uint(4, n)) return false; out = Value::integer(static_cast<std::int32_t>(n)); return true;
        case 0xd3: if (!r.uint(8, n)) return false; out = Value::integer(static_cast<std::int64_t>(n)); return true;
        case 0xdc: return r.uint(2, n) && readArray(r, n, out, depth);
        case 0xdd: return r.uint(4, n) && readArray(r, n, out, depth);
        case 0xde: return r.uint(2, n) && readMap(r, n, out, depth);
        case 0xdf: return r.uint(4, n) && readMap(r, n, out, depth);
        default: return false;       // extension types are not used by replay files
    }
}

void put(std::vector<std::uint8_t>& out, std::uint64_t v, int bytes) {
    for (int k = bytes - 1; k >= 0; --k) out.push_back(static_cast<std::uint8_t>((v >> (8 * k)) & 0xff));
}

void writeValue(std::vector<std::uint8_t>& out, Value const& v) {
    switch (v.type) {
        case Value::Type::Nil: out.push_back(0xc0); break;
        case Value::Type::Bool: out.push_back(v.b ? 0xc3 : 0xc2); break;
        case Value::Type::Int: {
            std::int64_t i = v.i;
            if (i >= 0) {
                auto u = static_cast<std::uint64_t>(i);
                if (u <= 0x7f) out.push_back(static_cast<std::uint8_t>(u));
                else if (u <= 0xff) { out.push_back(0xcc); put(out, u, 1); }
                else if (u <= 0xffff) { out.push_back(0xcd); put(out, u, 2); }
                else if (u <= 0xffffffffULL) { out.push_back(0xce); put(out, u, 4); }
                else { out.push_back(0xcf); put(out, u, 8); }
            } else if (i >= -32) {
                out.push_back(static_cast<std::uint8_t>(i));
            } else if (i >= -128) { out.push_back(0xd0); put(out, static_cast<std::uint64_t>(i), 1); }
            else if (i >= -32768) { out.push_back(0xd1); put(out, static_cast<std::uint64_t>(i), 2); }
            else if (i >= -2147483648LL) { out.push_back(0xd2); put(out, static_cast<std::uint64_t>(i), 4); }
            else { out.push_back(0xd3); put(out, static_cast<std::uint64_t>(i), 8); }
            break;
        }
        case Value::Type::Float: {
            out.push_back(0xcb);
            std::uint64_t bits;
            std::memcpy(&bits, &v.f, 8);
            put(out, bits, 8);
            break;
        }
        case Value::Type::Str: {
            auto n = v.s.size();
            if (n <= 31) out.push_back(static_cast<std::uint8_t>(0xa0 | n));
            else if (n <= 0xff) { out.push_back(0xd9); put(out, n, 1); }
            else if (n <= 0xffff) { out.push_back(0xda); put(out, n, 2); }
            else { out.push_back(0xdb); put(out, n, 4); }
            out.insert(out.end(), v.s.begin(), v.s.end());
            break;
        }
        case Value::Type::Array: {
            auto n = v.a.size();
            if (n <= 15) out.push_back(static_cast<std::uint8_t>(0x90 | n));
            else if (n <= 0xffff) { out.push_back(0xdc); put(out, n, 2); }
            else { out.push_back(0xdd); put(out, n, 4); }
            for (auto const& item : v.a) writeValue(out, item);
            break;
        }
        case Value::Type::Map: {
            auto n = v.m.size();
            if (n <= 15) out.push_back(static_cast<std::uint8_t>(0x80 | n));
            else if (n <= 0xffff) { out.push_back(0xde); put(out, n, 2); }
            else { out.push_back(0xdf); put(out, n, 4); }
            for (auto const& kv : v.m) {
                writeValue(out, Value::str(kv.first));
                writeValue(out, kv.second);
            }
            break;
        }
    }
}
}

bool decode(std::vector<std::uint8_t> const& data, Value& out) {
    if (data.empty()) return false;
    Reader r{data.data(), data.data() + data.size()};
    return readValue(r, out, 0);
}

std::vector<std::uint8_t> encode(Value const& value) {
    std::vector<std::uint8_t> out;
    writeValue(out, value);
    return out;
}
}
