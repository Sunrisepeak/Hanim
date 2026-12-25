// hanim.machine's documents (kind `machine@1`): the chart read by mlibs.statechart's reader, hanim's keys beside it
// (what states play, how transitions fade, the layers, the bindings, a trial); a trial played, and the spans it gives.
module hanim.machine;

import std;
import mlibs.json.reader;
import mlibs.xdef;
import mlibs.statechart.json;

namespace hanim::machine {

namespace {

using mlibs::json::Node;

constexpr std::array<std::string_view, 6> chart_keys{"sources", "layers", "blend", "bindings", "trial", "length"};
constexpr std::array<std::string_view, 2> state_keys{"play", "at"};  // `at`: where a designer draws it
constexpr std::array<std::string_view, 2> transition_keys{"fade", "ease"};
constexpr std::string_view shape = R"({ "$format": "machine@1", "machine": { "states": [ … ], "transitions": [ … ], … } })";
constexpr std::string_view ease_forms = "a name (smoothstep, out_cubic), cubic-bezier(0.2, 0, 0, 1) or steps(4, jump-end)";

// The shared reader's checks (mlibs.json.reader) and hanim's own rules; the first problem is the answer.
struct Reading : mlibs::json::FirstProblem<Error> {
    explicit Reading(const mlibs::json::Document& document) : mlibs::json::FirstProblem<Error>(document), document(document) {}

    const mlibs::json::Document& document;
    const sc::Chart*             chart = nullptr;
    File                         out;
    std::map<std::string, std::uint32_t, std::less<>> source_index;
    bool                         sources_given = false;

    [[nodiscard]] std::expected<double, Error> seconds_of(const Node& node, std::string_view what, bool positive = false) {
        const auto value = node.number();
        if (!value || !std::isfinite(*value) || *value < 0 || (positive && *value == 0))
            return std::unexpected(problem(node, std::format("{} is seconds, {}", what, positive ? "more than zero" : "zero or more")));
        return *value;
    }
    [[nodiscard]] std::expected<Ease, Error> ease_of(const Node& node) {
        const auto text = node.text();
        const auto parsed = text ? parse_ease(*text) : std::nullopt;
        if (!parsed || !parsed->valid()) return std::unexpected(problem(node, "not an ease", std::string(ease_forms)));
        return *parsed;
    }
    [[nodiscard]] std::expected<Blend, Error> blend_of(const Node& node, Blend out_blend) {
        if (const Node fade = node["fade"]) {
            const auto value = seconds_of(fade, "a fade");
            if (!value) return std::unexpected(value.error());
            out_blend.fade = seconds{*value};
        }
        if (const Node ease = node["ease"]) {
            const auto value = ease_of(ease);
            if (!value) return std::unexpected(value.error());
            out_blend.ease = *value;
        }
        return out_blend;
    }
    [[nodiscard]] std::expected<sc::StateId, Error> state_named(const Node& node, std::string_view what) {
        const auto name = node.text();
        const auto state = name ? chart->state(*name) : std::nullopt;
        if (!state) return std::unexpected(problem(node, std::format("{} is not a state of the chart", what), "name one of `states`"));
        return *state;
    }
    [[nodiscard]] std::expected<sc::InputId, Error> input_named(const Node& node, std::string_view what) {
        const auto name = node.text();
        const auto input = name ? chart->input(*name) : std::nullopt;
        if (!input) return std::unexpected(problem(node, std::format("{} is not an input of the chart", what), "name one of `inputs`"));
        return *input;
    }

    // What states play, through the tree of states (by name: the chart names each once).
    std::optional<Error> read_plays(const Node& list, Description& description) {
        for (const Node& item : list.items()) {
            if (const Node play = item["play"]) {
                if (auto wrong = only(play, {"source", "speed", "length", "loop"}, "a play")) return wrong;
                const auto source = play["source"].text();
                if (!source || source->empty()) return problem(play["source"] ? play["source"] : play, "a play names its source", "`\"source\": \"idle\"`");
                auto found = source_index.find(*source);
                if (found == source_index.end()) {
                    if (sources_given) return problem(play["source"], std::format("`{}` is not one of `sources`", *source), "name one of `sources`, or add it there");
                    found = source_index.emplace(*source, static_cast<std::uint32_t>(out.sources.size())).first;
                    out.sources.push_back(*source);
                }
                Play made{.source = found->second};
                if (const Node speed = play["speed"]) {
                    if (!speed.number() || !std::isfinite(*speed.number())) return problem(speed, "a play's speed is a number");
                    made.speed = *speed.number();
                }
                if (const Node length = play["length"]) {
                    const auto value = seconds_of(length, "a play's length", true);
                    if (!value) return value.error();
                    made.length = seconds{*value};
                }
                if (const Node loop = play["loop"]) {
                    if (!loop.boolean()) return problem(loop, "`loop` is true or false");
                    made.loop = *loop.boolean();
                }
                const auto state = chart->state(*item["name"].text());
                description.plays[state->index] = made;
            }
            if (const Node at = item["at"]) {
                const auto place = at.items();
                if (!at.is_array() || place.size() != 2 || !place[0].number() || !place[1].number())
                    return problem(at, "a state's `at` is where a designer draws it: [x, y]");
            }
            if (const Node children = item["states"])
                if (auto wrong = read_plays(children, description)) return wrong;
        }
        return std::nullopt;
    }

    std::expected<Map, Error> map_of(const Node& node) {
        if (auto wrong = only(node, {"from", "to", "ease", "clamp"}, "a map")) return std::unexpected(std::move(*wrong));
        Map map{.kind = Map::Kind::range};
        for (const auto& [key, ends] : {std::pair{"from", std::pair{&map.from0, &map.from1}}, std::pair{"to", std::pair{&map.to0, &map.to1}}}) {
            const Node pair = node[key];
            if (!pair) continue;
            const auto items = pair.items();
            if (!pair.is_array() || items.size() != 2 || !items[0].number() || !items[1].number())
                return std::unexpected(problem(pair, std::format("`{}` is a stretch, two numbers", key), "[0, 1]"));
            *ends.first = *items[0].number();
            *ends.second = *items[1].number();
        }
        if (const Node ease = node["ease"]) {
            const auto value = ease_of(ease);
            if (!value) return std::unexpected(value.error());
            map.kind = Map::Kind::curve;
            map.ease = *value;
        }
        if (const Node clamp = node["clamp"]) {
            if (!clamp.boolean()) return std::unexpected(problem(clamp, "`clamp` is true or false"));
            map.clamp = *clamp.boolean();
        }
        return map;
    }

    std::expected<File, Error> read(const Node& section) {
        if (const Node given = section["sources"]) {
            sources_given = true;
            const auto items = list(given, "`sources`");
            if (!problems.empty()) return std::unexpected(first());
            for (const Node& item : items) {
                const auto name = item.text();
                if (!name || name->empty()) return std::unexpected(problem(item, "a source is its name, a text"));
                if (!source_index.emplace(*name, static_cast<std::uint32_t>(out.sources.size())).second)
                    return std::unexpected(problem(item, std::format("the source `{}` is named twice", *name)));
                out.sources.push_back(*name);
            }
        }
        auto description = std::make_shared<Description>();
        const sc::Also also{.chart = chart_keys, .state = state_keys, .transition = transition_keys};
        auto read_chart = sc::read(document, section, also);
        if (!read_chart) return std::unexpected(Error{Errc::format, read_chart.error().message, read_chart.error().where});
        description->chart = std::move(*read_chart);
        chart = &description->chart;
        description->plays.resize(chart->states());
        if (auto wrong = read_plays(section["states"], *description)) return std::unexpected(std::move(*wrong));
        if (const Node blend = section["blend"]) {
            if (auto wrong = only(blend, {"fade", "ease"}, "a blend")) return std::unexpected(std::move(*wrong));
            auto value = blend_of(blend, description->blend);
            if (!value) return std::unexpected(value.error());
            description->blend = *value;
        }
        const auto transitions = section["transitions"].items();
        description->blends.assign(transitions.size(), description->blend);
        for (std::size_t index = 0; index < transitions.size(); ++index) {
            auto value = blend_of(transitions[index], description->blend);
            if (!value) return std::unexpected(value.error());
            description->blends[index] = *value;
        }
        if (const Node layers = section["layers"]) {
            const auto items = list(layers, "`layers`", "[\"legs\", \"arms\"]");
            if (!problems.empty()) return std::unexpected(first());
            for (const Node& item : items) {
                auto state = state_named(item, "a layer");
                if (!state) return std::unexpected(state.error());
                if (chart->kind(*state) != sc::StateKind::compound)
                    return std::unexpected(problem(item, "a layer is a compound state", "name a state with children (not parallel)"));
                description->layers.push_back(*state);
            }
        }
        if (const Node bindings = section["bindings"]) {
            const auto items = list(bindings, "`bindings`");
            if (!problems.empty()) return std::unexpected(first());
            for (const Node& item : items) {
                if (auto wrong = only(item, {"property", "input", "map", "both_ways"}, "a binding")) return std::unexpected(std::move(*wrong));
                Binding binding;
                const auto property = item["property"].text();
                if (!property || property->empty()) return std::unexpected(problem(item["property"] ? item["property"] : item, "a binding names its property"));
                binding.property = *property;
                auto input = input_named(item["input"] ? item["input"] : item, "a binding's input");
                if (!input) return std::unexpected(input.error());
                binding.input = *input;
                if (const Node map = item["map"]) {
                    auto value = map_of(map);
                    if (!value) return std::unexpected(value.error());
                    binding.map = *value;
                }
                if (const Node both = item["both_ways"]) {
                    if (!both.boolean()) return std::unexpected(problem(both, "`both_ways` is true or false"));
                    binding.both_ways = *both.boolean();
                }
                description->bindings.push_back(std::move(binding));
            }
        }
        if (const Node trial = section["trial"]) {
            const auto items = list(trial, "`trial`", R"([{ "at": 0.5, "set": "hovered", "value": true }])");
            if (!problems.empty()) return std::unexpected(first());
            for (const Node& item : items) {
                if (auto wrong = only(item, {"at", "set", "value", "fire", "send"}, "a write")) return std::unexpected(std::move(*wrong));
                const auto at = seconds_of(item["at"] ? item["at"] : item, "a write's `at`");
                if (!at) return std::unexpected(at.error());
                Write write{.at = seconds{*at}};
                if (const Node set = item["set"]) {
                    auto input = input_named(set, "`set`");
                    if (!input) return std::unexpected(input.error());
                    if (chart->kind(*input) == sc::InputKind::trigger) return std::unexpected(problem(set, "a trigger is fired, not set", "`\"fire\": \"…\"`"));
                    const Node value = item["value"];
                    if (value.boolean()) write.value = *value.boolean() ? 1 : 0;
                    else if (value.number() && std::isfinite(*value.number())) write.value = *value.number();
                    else return std::unexpected(problem(value ? value : item, "a set's `value` is a number or true or false"));
                    write.index = input->index;
                } else if (const Node fire = item["fire"]) {
                    auto input = input_named(fire, "`fire`");
                    if (!input) return std::unexpected(input.error());
                    if (chart->kind(*input) != sc::InputKind::trigger) return std::unexpected(problem(fire, "only a trigger is fired", "`\"set\": …` with a `value`"));
                    write.kind = Write::Kind::fire;
                    write.index = input->index;
                } else if (const Node send = item["send"]) {
                    const auto name = send.text();
                    const auto event = name ? chart->event(*name) : std::nullopt;
                    if (!event) return std::unexpected(problem(send, "`send` is not an event of the chart", "name one of `events`"));
                    write.kind = Write::Kind::send;
                    write.index = event->index;
                } else {
                    return std::unexpected(problem(item, "a write sets, fires or sends", R"(`"set": "hovered", "value": true`, `"fire": "press"`, `"send": "reset"`)"));
                }
                out.trial.push_back(write);
            }
            std::ranges::stable_sort(out.trial, {}, &Write::at);
        }
        out.length = seconds{out.trial.empty() ? 1.0 : out.trial.back().at.count() + 1};
        if (const Node length = section["length"]) {
            const auto value = seconds_of(length, "`length`");
            if (!value) return std::unexpected(value.error());
            out.length = seconds{*value};
        }
        if (auto checked = check(*description); !checked) return std::unexpected(std::move(checked.error()));
        out.description = std::move(description);
        return std::move(out);
    }
};

std::expected<void, Error> apply(Machine& machine, const Write& write) {
    std::expected<void, sc::Error> wrote;
    switch (write.kind) {
        case Write::Kind::set: wrote = machine.set(sc::InputId{write.index}, write.value); break;
        case Write::Kind::fire: wrote = machine.fire(sc::InputId{write.index}); break;
        case Write::Kind::send: wrote = machine.send(sc::EventId{write.index}); break;
    }
    if (!wrote) return std::unexpected(Error{Errc::format, wrote.error().text()});
    return {};
}

void advance_to(Machine& machine, seconds to) {
    if (to > machine.now()) machine.advance(to - machine.now());
}

}  // namespace

std::expected<File, Error> read(std::string_view text, std::string_view file) {
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document) return std::unexpected(Error{Errc::format, document.error().text(), document.error().at});
    Reading reader(*document);
    const Node root = document->root();
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "machine", 1))
        return std::unexpected(reader.problem(root["$format"] ? root["$format"] : root, *wrong, std::string(shape)));
    for (const auto& [key, value] : root.members())
        if (key != "$format" && key != "machine") return std::unexpected(reader.problem(value, std::format("a machine document has no key `{}`", key), std::string(shape)));
    const Node section = root["machine"];
    if (!section.is_object()) return std::unexpected(reader.problem(section ? section : root, "a machine document holds its `machine`", std::string(shape)));
    return reader.read(section);
}

std::expected<Machine, Error> tried(const File& file, seconds to) {
    auto machine = Machine::start(file.description);
    if (!machine) return machine;
    for (const Write& write : file.trial) {
        if (write.at > to) break;
        advance_to(*machine, write.at);
        if (auto wrote = apply(*machine, write); !wrote) return std::unexpected(std::move(wrote.error()));
    }
    advance_to(*machine, to);
    return machine;
}

std::expected<std::vector<Span>, Error> spans(const File& file) {
    // The instants the configuration changes at: each write's, and each transition's taken while time goes on.
    auto first = Machine::start(file.description);
    if (!first) return std::unexpected(std::move(first.error()));
    std::vector<seconds> instants{seconds{0}};
    const auto note = [&](const Machine& machine) {
        for (const sc::Taken& taken : machine.run().taken()) instants.push_back(seconds{mlibs::time::to_seconds(taken.at)});
    };
    for (const Write& write : file.trial) {
        if (write.at > file.length) break;
        advance_to(*first, write.at);
        note(*first);
        if (auto wrote = apply(*first, write); !wrote) return std::unexpected(std::move(wrote.error()));
        note(*first);
        instants.push_back(write.at);
    }
    advance_to(*first, file.length);
    note(*first);
    std::ranges::sort(instants);
    instants.erase(std::ranges::unique(instants).begin(), instants.end());
    // Played again, stopping at each: what is active there, after all that happens at it.
    auto machine = Machine::start(file.description);
    const sc::Chart& chart = file.description->chart;
    std::vector<std::optional<seconds>> open(chart.states());
    std::vector<Span> out;
    std::size_t next = 0;
    for (const seconds instant : instants) {
        if (instant > file.length) break;
        advance_to(*machine, instant);
        for (; next < file.trial.size() && file.trial[next].at <= instant; ++next)
            if (auto wrote = apply(*machine, file.trial[next]); !wrote) return std::unexpected(std::move(wrote.error()));
        for (std::uint16_t index = 1; index < chart.states(); ++index) {
            const bool active = machine->run().active(sc::StateId{index});
            if (active && !open[index]) open[index] = instant;
            if (!active && open[index]) {
                if (instant > *open[index]) out.push_back({.state = sc::StateId{index}, .from = *open[index], .to = instant});
                open[index].reset();
            }
        }
    }
    for (std::uint16_t index = 1; index < chart.states(); ++index)
        if (open[index] && file.length > *open[index]) out.push_back({.state = sc::StateId{index}, .from = *open[index], .to = file.length});
    std::ranges::stable_sort(out, {}, [](const Span& span) { return span.from.count(); });
    return out;
}

}  // namespace hanim::machine
