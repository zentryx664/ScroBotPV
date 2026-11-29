#include "Macro/Gdr.hpp"
#include "Macro/MsgPack.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace scro::gdr {
namespace {
constexpr std::uintmax_t kMaxFile = 48ull * 1024 * 1024;
constexpr std::size_t kMaxInputs = 1'000'000;
constexpr std::int64_t kMaxFrame = 400'000'000;

mp::Value const* pick(mp::Value const& map, char const* a, char const* b = nullptr) {
    if (auto v = map.get(a)) return v;
    return b ? map.get(b) : nullptr;
}
}

bool write(std::filesystem::path const& path, std::vector<Action> const& actions, Info const& info) {
    if (actions.empty() || actions.size() > kMaxInputs) return false;

    mp::Value root = mp::Value::map();
    root.set("author", mp::Value::str("ScroBot"));
    root.set("description", mp::Value::str(""));
    root.set("duration", mp::Value::real(static_cast<double>(actions.back().frame) / 240.0));
    root.set("framerate", mp::Value::real(240.0));
    root.set("gameVersion", mp::Value::real(2.2091));
    root.set("version", mp::Value::integer(1));
    mp::Value bot = mp::Value::map();
    bot.set("name", mp::Value::str("ScroBot"));
    bot.set("version", mp::Value::integer(1));
    root.set("botInfo", std::move(bot));
    mp::Value level = mp::Value::map();
    level.set("id", mp::Value::integer(info.levelId));
    level.set("name", mp::Value::str(info.levelName));
    root.set("levelInfo", std::move(level));
    root.set("seed", mp::Value::integer(0));
    root.set("coins", mp::Value::integer(0));
    root.set("ldm", mp::Value::boolean(false));

    mp::Value inputs = mp::Value::array();
    inputs.a.reserve(actions.size());
    for (auto const& a : actions) {
        mp::Value in = mp::Value::map();
        in.set("frame", mp::Value::integer(a.frame));
        in.set("btn", mp::Value::integer(a.button));
        in.set("2p", mp::Value::boolean(!a.p1));
        in.set("down", mp::Value::boolean(a.down != 0));
        inputs.push(std::move(in));
    }
    root.set("inputs", std::move(inputs));

    auto bytes = mp::encode(root);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return f.good();
}

bool read(std::filesystem::path const& path, std::vector<Action>& actions, Info& info) {
    std::error_code ec;
    auto size = std::filesystem::file_size(path, ec);
    if (ec || size < 8 || size > kMaxFile) return false;
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    f.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!f) return false;

    mp::Value root;
    if (!mp::decode(bytes, root) || root.type != mp::Value::Type::Map) return false;
    auto list = root.get("inputs");
    if (!list || list->type != mp::Value::Type::Array || list->a.size() > kMaxInputs) return false;

    Info parsed;
    if (auto fr = root.get("framerate"); fr && fr->isNumber() && fr->number() > 0.0) parsed.framerate = fr->number();
    if (auto lv = root.get("levelInfo"); lv && lv->type == mp::Value::Type::Map) {
        if (auto id = lv->get("id")) parsed.levelId = static_cast<int>(id->integerOr(0));
        if (auto nm = lv->get("name"); nm && nm->type == mp::Value::Type::Str) parsed.levelName = nm->s;
    }
    double const scale = std::fabs(parsed.framerate - 240.0) < 0.01 ? 1.0 : 240.0 / parsed.framerate;

    std::vector<Action> out;
    out.reserve(list->a.size());
    for (auto const& item : list->a) {
        if (item.type != mp::Value::Type::Map) return false;
        auto frame = item.get("frame");
        auto btn = pick(item, "btn", "button");
        auto down = item.get("down");
        auto p2 = pick(item, "2p", "player2");
        if (!frame || !down) return false;
        std::int64_t fr = frame->integerOr(-1);
        if (fr < 0 || fr > kMaxFrame) return false;
        int button = btn ? static_cast<int>(btn->integerOr(1)) : 1;
        if (button < 1 || button > 3) continue;            // buttons this mod does not use
        Action a{};
        a.frame = static_cast<int32_t>(std::llround(static_cast<double>(fr) * scale));
        a.button = button;
        a.down = down->boolOr(true) ? 1 : 0;
        a.p1 = (p2 && p2->boolOr(false)) ? 0 : 1;
        out.push_back(a);
    }
    std::stable_sort(out.begin(), out.end(), [](Action const& x, Action const& y) { return x.frame < y.frame; });
    actions = std::move(out);
    info = std::move(parsed);
    return true;
}
}
