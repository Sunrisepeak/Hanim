// hanim.player: documents opened, their clocks, their pictures (see player.cppm).
module hanim.player;

import std;
import openas;
import hanim.document;
import hanim.lottie;
import hanim.machine;
import mlibs.hash;
import mlibs.json;
import mlibs.statechart;
import mrender.vector;
import nlohmann.json;

namespace hanim::player {

namespace {

namespace sc = mlibs::statechart;
using Json = nlohmann::json;
using mlibs::json::Node;

double rounded(double value) { return std::round(value * 1e6) / 1e6; }

// Why a document does not open: every problem at its JSON pointer in the document; `within` a machine's source, in the
// request (/sources/<name>/…).
struct Refused {
    document::Problems problems;
    static Refused of(std::string where, std::string text) { return {{{std::move(where), std::move(text)}}}; }
    Refused within(std::string_view source) && {
        for (auto& problem : problems) problem.where = std::format("/sources/{}{}", source, problem.where);
        return std::move(*this);
    }
};

// A request's document, as an object or as its text.
std::string text_of(const Node& given) { return given.text().value_or(given.dump()); }

// What plays over time: a document of hanim's, or a Lottie animation; its stage and its length.
struct Reel {
    std::variant<document::Player, lottie::Scene> made;
    double width = 0, height = 0;
    Rgba background{0, 0, 0, 0};
    double duration = 0;  // infinite: it has no end

    [[nodiscard]] std::expected<void, std::string> record(double time, mrender::DisplayList& list) {
        if (auto* const player = std::get_if<document::Player>(&made)) return player->record(seconds(time), list);
        list.clear();
        std::get<lottie::Scene>(made).draw(seconds(std::clamp(time, 0.0, duration)), list);
        return {};
    }
    // What a page is told of it beside its size: its markers; what of a Lottie file is not drawn, never in silence.
    void describe(Json& out) const {
        out["markers"] = Json::array(), out["refused"] = Json::array();
        if (const auto* const player = std::get_if<document::Player>(&made))
            for (const ProgramMarker& marker : player->plan().markers()) out["markers"].push_back({{"name", marker.name}, {"time", rounded(marker.time.count())}});
        else
            for (const lottie::Refusal& refusal : std::get<lottie::Scene>(made).refused) out["refused"].push_back({{"where", refusal.at}, {"text", refusal.text()}});
    }
};

// Whether a JSON object is a Lottie file: its layers and its frame rate, which hanim's documents have not.
bool is_lottie(const Node& root) { return root["layers"] && root["fr"]; }

std::expected<Reel, Refused> reel(const std::string& text, bool of_lottie) {
    if (of_lottie) {
        auto animation = mlibs::lottie::read(text, "document");
        if (!animation) {
            Refused refused;
            for (const auto& problem : animation.error()) refused.problems.push_back({problem.at, problem.hint.empty() ? problem.message : std::format("{} ({})", problem.message, problem.hint)});
            return std::unexpected(std::move(refused));
        }
        lottie::Scene scene = lottie::import(*animation);
        const double width = scene.width, height = scene.height, duration = scene.duration().count();
        return Reel{.made = std::move(scene), .width = width, .height = height, .duration = duration};
    }
    auto read = document::read(text, {});
    if (!read) return std::unexpected(Refused{std::move(read.error())});
    auto player = document::Player::open(std::move(*read));
    if (!player) return std::unexpected(Refused{std::move(player.error())});
    const document::Document& document = player->document();
    const double width = document.width, height = document.height, duration = player->duration().count();
    const Rgba background = document.background;
    return Reel{.made = std::move(*player), .width = width, .height = height, .background = background, .duration = duration};
}

// A machine with what its sources play.
struct Chart {
    machine::File file;
    machine::Machine machine;
    std::vector<Reel> sources;  // by Play::source
};

std::string_view word_of(sc::InputKind kind) {
    switch (kind) {
    case sc::InputKind::boolean: return "boolean";
    case sc::InputKind::number: return "number";
    case sc::InputKind::choice: return "choice";
    case sc::InputKind::trigger: break;
    }
    return "trigger";
}
// An input's value as it is written: true or false, a number, a choice's name (null: none of them).
Json value_of(const sc::Chart& chart, sc::InputId input, double value) {
    switch (chart.kind(input)) {
    case sc::InputKind::boolean: return value != 0;
    case sc::InputKind::choice: {
        const auto names = chart.choices(input);
        const auto place = static_cast<std::size_t>(value);
        return place >= 1 && place <= names.size() ? Json(names[place - 1]) : Json(nullptr);
    }
    case sc::InputKind::number: return rounded(value);
    case sc::InputKind::trigger: break;
    }
    return value != 0;
}

std::string names_of(const sc::Chart& chart) {
    std::string names;
    for (std::uint16_t index = 0; index < chart.inputs(); ++index) names += std::format("{}`{}`", names.empty() ? "" : ", ", chart.name(sc::InputId{index}));
    return names.empty() ? "it has none" : "it has " + names;
}

}  // namespace

struct Players::Held {
    std::variant<Reel, Chart> plays;
    double at = 0;     // where it was when the clock was `since`
    double since = 0;
    double speed = 1;
    bool playing = false;
    // What its picture is made of at a moment: each source it plays (an animation: itself), where in it, and its share
    // of its layer. The same pieces at the same scale are the same picture: a machine at rest draws nothing.
    struct Piece {
        std::uint16_t layer = 0;
        std::uint32_t source = 0;
        double time = 0, weight = 1;
        bool operator==(const Piece&) const = default;
    };
    std::vector<Piece> pieces, shown;
    float shown_scale = 0;  // 0: nothing drawn yet
    mrender::DisplayList list, part;
    mrender::CpuRenderer renderer;

    explicit Held(decltype(plays) plays) : plays(std::move(plays)) {}

    [[nodiscard]] Chart* chart() { return std::get_if<Chart>(&plays); }
    // What gives the picture its size and background: what it plays, or a machine's first source.
    [[nodiscard]] const Reel& stage() const {
        const auto* const reel = std::get_if<Reel>(&plays);
        return reel ? *reel : std::get<Chart>(plays).sources.front();
    }
    [[nodiscard]] double duration() const {
        const auto* const reel = std::get_if<Reel>(&plays);
        return reel ? reel->duration : std::numeric_limits<double>::infinity();
    }
    // Its moment at the clock: where it was, and what has played since; held at its end.
    [[nodiscard]] double time(double now) const { return std::min(playing ? at + (now - since) * speed : at, duration()); }
    // Its moment brought to the clock: an animation at its end stays there, held; a machine's dwells and fades taken.
    void come(double now) {
        at = time(now), since = now;
        if (playing && at >= duration()) playing = false;
        if (Chart* const machine = chart(); machine && at > machine->machine.now().count()) machine->machine.advance(seconds(at - machine->machine.now().count()));
    }
    std::expected<void, std::string> go(double to, double now) {
        at = std::clamp(to, 0.0, duration()), since = now;
        Chart* const machine = chart();
        if (!machine) return {};
        if (at > machine->machine.now().count()) machine->machine.advance(seconds(at - machine->machine.now().count()));
        else if (auto sought = machine->machine.seek(seconds(at)); !sought) return std::unexpected(sought.error().text());
        return {};
    }

    void take_pieces() {
        pieces.clear();
        const Chart* const machine = std::get_if<Chart>(&plays);
        if (!machine) return pieces.push_back({.time = at});
        for (const machine::Source& source : machine->machine.sources())
            if (source.weight > 0)
                pieces.push_back({.layer = source.layer, .source = source.source, .time = std::min(source.time.count(), machine->sources[source.source].duration), .weight = source.weight});
    }
    // The pieces' picture, as a display list of the stage's size. A layer crossfades its sources: the oldest drawn
    // whole, each later one over it by its share of what is left to it (weights w_k = s_k · Π_{j>k} (1 − s_j)); the
    // layers one over another.
    std::expected<void, std::string> record() {
        list.clear();
        for (std::size_t index = 0; index < pieces.size(); ++index) {
            const Piece& piece = pieces[index];
            double later = 0;
            for (std::size_t after = index + 1; after < pieces.size() && pieces[after].layer == piece.layer; ++after) later += pieces[after].weight;
            const double share = later < 1 ? std::min(piece.weight / (1 - later), 1.0) : 0;
            if (share <= 0) continue;
            auto* const reel = std::get_if<Reel>(&plays);
            if (auto drawn = (reel ? *reel : std::get<Chart>(plays).sources[piece.source]).record(piece.time, part); !drawn) return drawn;
            if (share < 1) list.push_layer(static_cast<float>(share));
            list.append(part);
            if (share < 1) list.pop_layer();
        }
        return {};
    }

    [[nodiscard]] Json state(std::uint32_t number) {
        Json out{{"player", number}, {"time", rounded(at)}, {"playing", playing}, {"ended", at >= duration()}, {"speed", speed}};
        Chart* const machine = chart();
        if (!machine) return out;
        const sc::Chart& states = machine->file.description->chart;
        Json active = Json::array(), inputs = Json::object(), plays_now = Json::array(), bound = Json::object();
        for (const sc::StateId state : states.order())
            if (state.index != sc::root.index && machine->machine.run().active(state)) active.push_back(std::string(states.name(state)));
        for (std::uint16_t index = 0; index < states.inputs(); ++index)
            if (const sc::InputId input{index}; states.kind(input) != sc::InputKind::trigger)
                inputs[std::string(states.name(input))] = value_of(states, input, machine->machine.run().value(input));
        for (const machine::Source& source : machine->machine.sources())
            if (source.weight > 0)
                plays_now.push_back({{"source", machine->file.sources[source.source]}, {"time", rounded(source.time.count())}, {"weight", rounded(source.weight)}});
        const auto& bindings = machine->file.description->bindings;
        std::vector<double> values(bindings.size());
        machine->machine.bound(values);
        for (std::size_t index = 0; index < bindings.size(); ++index) bound[bindings[index].property] = rounded(values[index]);
        out["active"] = std::move(active), out["inputs"] = std::move(inputs), out["plays"] = std::move(plays_now), out["bound"] = std::move(bound);
        return out;
    }
    // What a page needs of it before it draws: its size, its length, its markers; a machine's inputs and sources.
    [[nodiscard]] Json opened_as(std::uint32_t number) const {
        const Reel& shown = stage();
        const double length = duration();
        Json out{{"player", number}, {"size", {shown.width, shown.height}}, {"duration", std::isfinite(length) ? Json(rounded(length)) : Json(nullptr)}};
        if (const auto* const reel = std::get_if<Reel>(&plays)) {
            out["kind"] = std::holds_alternative<lottie::Scene>(reel->made) ? "lottie" : "animation";
            reel->describe(out);
            return out;
        }
        const Chart& machine = std::get<Chart>(plays);
        const sc::Chart& states = machine.file.description->chart;
        out["kind"] = "machine", out["inputs"] = Json::array(), out["sources"] = Json::array();
        for (std::size_t index = 0; index < machine.sources.size(); ++index) {
            Json one{{"name", machine.file.sources[index]}};
            machine.sources[index].describe(one);
            out["sources"].push_back(std::move(one));
        }
        for (std::uint16_t index = 0; index < states.inputs(); ++index) {
            const sc::InputId input{index};
            Json one{{"name", std::string(states.name(input))}, {"type", word_of(states.kind(input))}};
            if (states.kind(input) == sc::InputKind::choice) one["choices"] = Json(std::vector<std::string>(std::from_range, states.choices(input)));
            out["inputs"].push_back(std::move(one));
        }
        return out;
    }
};

namespace {

std::expected<std::variant<Reel, Chart>, Refused> open_document(const Node& given, const Node& sources) {
    if (!given) return std::unexpected(Refused::of("", "a player opens a `document`: an animation@1, a machine@1 or a Lottie animation, as an object or its text"));
    const std::string text = text_of(given);
    const auto json = mlibs::json::Document::parse(text, "document");
    const auto format = json ? json->root()["$format"].text() : std::nullopt;
    if (!format || !format->starts_with("machine@")) {
        auto made = reel(text, json && is_lottie(json->root()));
        if (!made) return std::unexpected(std::move(made.error()));
        return std::move(*made);
    }
    auto file = machine::read(text, "document");
    if (!file) return std::unexpected(Refused::of("", file.error().text()));
    std::vector<Reel> played;
    Refused refused;
    for (const std::string& name : file->sources) {
        const Node source = sources[name];
        if (!source) {
            refused.problems.push_back({std::format("/sources/{}", name), "the machine plays it: give its document in `sources`"});
            continue;
        }
        const std::string document = text_of(source);
        const auto parsed = mlibs::json::Document::parse(document, name);
        auto made = reel(document, parsed && is_lottie(parsed->root()));
        if (made) played.push_back(std::move(*made));
        else std::ranges::move(std::move(made.error()).within(name).problems, std::back_inserter(refused.problems));
    }
    if (!refused.problems.empty()) return std::unexpected(std::move(refused));
    if (played.empty()) return std::unexpected(Refused::of("/machine/sources", "a machine with no sources plays nothing: name what its states play"));
    auto started = machine::Machine::start(file->description);
    if (!started) return std::unexpected(Refused::of("/machine", started.error().text()));
    return Chart{.file = std::move(*file), .machine = std::move(*started), .sources = std::move(played)};
}

}  // namespace

Players::Players() = default;
Players::~Players() = default;

void Players::tick(double now) {
    if (std::isfinite(now)) now_ = std::max(now_, now);
}

bool Players::playing(std::uint32_t player) const {
    const auto found = players_.find(player);
    return found != players_.end() && found->second->playing && found->second->time(now_) < found->second->duration();
}

std::expected<Drawn, std::string> Players::draw(std::uint32_t player, float scale, mrender::raster::Surface& surface) {
    const auto found = players_.find(player);
    if (found == players_.end()) return Drawn::none;
    if (!(scale > 0) || !std::isfinite(scale)) return std::unexpected(std::string("a picture's scale is more than 0"));
    Held& held = *found->second;
    held.come(now_);
    held.take_pieces();
    if (held.shown_scale == scale && held.shown == held.pieces) return Drawn::same;
    if (auto recorded = held.record(); !recorded) return std::unexpected(recorded.error());
    const Reel& stage = held.stage();
    const int width = std::max(1, static_cast<int>(std::lround(stage.width * scale))), height = std::max(1, static_cast<int>(std::lround(stage.height * scale)));
    if (surface.width() != width || surface.height() != height) surface.resize(width, height);
    const auto& behind = stage.background;
    (void)held.renderer.render(held.list, surface, {}, {.scale = scale, .background = {behind.r, behind.g, behind.b, behind.a}});
    held.shown = held.pieces, held.shown_scale = scale;
    return Drawn::changed;
}

std::uint64_t Players::state_hash() const {
    mlibs::hash::Fnv1a hash;
    for (const auto& [number, held] : players_) {
        hash.u64(number).f64(held->at).f64(held->speed).byte(held->playing);
        if (const auto* machine = std::get_if<Chart>(&held->plays)) hash.u64(machine->machine.digest());
    }
    return hash.value();
}

void Players::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    if (operation == "player.open") {
        auto made = open_document(request["document"], request["sources"]);
        if (!made) {
            Json problems = Json::array();
            for (const auto& [where, text] : made.error().problems) problems.push_back({{"where", where}, {"text", text}});
            answer.data(Json{{"problems", std::move(problems)}}.dump());
            return wrong(document::to_text(made.error().problems));
        }
        const std::uint32_t number = next_++;
        const auto& held = *(players_[number] = std::make_unique<Held>(std::move(*made)));
        answer.undo(std::format(R"({{"op":"player.close","player":{}}})", number));
        answer.changed(std::to_string(number), {}, "insert");
        answer.data(held.opened_as(number).dump());
        return answer.result();
    }
    const double asked = request["player"].number().value_or(0);
    const auto found = players_.find(asked >= 1 && asked <= std::numeric_limits<std::uint32_t>::max() ? static_cast<std::uint32_t>(asked) : 0u);
    if (found == players_.end()) return answer.fail(openas::error_code::not_found, std::format("no player {}: `player.open` answers its number", request["player"].dump()));
    const std::string address = std::to_string(found->first);
    if (operation == "player.close") {
        players_.erase(found);
        answer.changed(address, {}, "remove");
        return answer.result();
    }
    Held& held = *found->second;
    held.come(now_);
    const auto done = [&](std::string undo) {
        if (!undo.empty()) answer.undo(undo);
        answer.data(held.state(found->first).dump());
        answer.result();
    };
    const auto back_to = [&] { return std::format(R"({{"op":"player.seek","player":{},"time":{}}})", address, held.at); };
    if (operation == "player.state") return done({});
    if (operation == "player.play") {
        if (const Node speed = request["speed"]) {
            const double given = speed.number().value_or(0);
            if (!(given > 0) || !std::isfinite(given)) return wrong("`speed` is more than 0: a held player is `player.pause`'s, a moment before is `player.seek`'s");
            held.speed = given;
        }
        if (held.at >= held.duration()) held.at = 0;
        held.playing = true;
        answer.changed(address, "playing", "set", "true");
        return done(std::format(R"({{"op":"player.pause","player":{}}})", address));
    }
    if (operation == "player.pause") {
        held.playing = false;
        answer.changed(address, "playing", "set", "false");
        return done(std::format(R"({{"op":"player.play","player":{}}})", address));
    }
    if (operation == "player.seek") {
        const auto time = request["time"].number();
        if (!time || !std::isfinite(*time)) return wrong("`time` is in seconds from its start");
        const std::string undo = back_to();
        if (auto went = held.go(*time, now_); !went) return wrong(went.error());
        answer.changed(address, "time", "set", std::format("{}", held.at));
        return done(undo);
    }
    // A machine's inputs.
    Chart* const machine = held.chart();
    if (!machine) return answer.fail(openas::error_code::failed, std::format("player {} plays over time and has no inputs: a `machine@1` has them", address));
    const sc::Chart& chart = machine->file.description->chart;
    const std::string name = request["input"].text().value_or("");
    const auto input = chart.input(name);
    if (!input) return wrong(std::format("the machine has no input `{}`: {}", name, names_of(chart)));
    const bool trigger = chart.kind(*input) == sc::InputKind::trigger;
    if (operation == "player.fire") {
        if (!trigger) return wrong(std::format("`{}` is a {}: write it with `player.set`", name, word_of(chart.kind(*input))));
        const std::string undo = back_to();
        if (auto fired = machine->machine.fire(*input); !fired) return wrong(fired.error().text());
        answer.changed(address, name, "set", "true");
        return done(undo);
    }
    if (trigger) return wrong(std::format("`{}` is a trigger: `player.fire` fires it", name));
    const Node given = request["value"];
    double value = 0;
    switch (chart.kind(*input)) {
    case sc::InputKind::boolean:
        if (const auto flag = given.boolean()) value = *flag ? 1 : 0;
        else return wrong(std::format("`{}` is true or false", name));
        break;
    case sc::InputKind::number:
        if (const auto number = given.number(); number && std::isfinite(*number)) value = *number;
        else return wrong(std::format("`{}` is a number", name));
        break;
    default:
        if (const auto choice = given.text(); choice && chart.choice(*input, *choice) > 0) value = chart.choice(*input, *choice);
        else return wrong(std::format("`{}` is one of {}", name, Json(std::vector<std::string>(std::from_range, chart.choices(*input))).dump()));
    }
    const Json before = value_of(chart, *input, machine->machine.run().value(*input));
    if (auto wrote = machine->machine.set(*input, value); !wrote) return wrong(wrote.error().text());
    answer.changed(address, name, "set", given.dump());
    done(before.is_null() ? std::string() : Json{{"op", "player.set"}, {"player", found->first}, {"input", name}, {"value", before}}.dump());
}

}  // namespace hanim::player
