// hanim.machine.tool: the subject `machine` — what the `hanim` command runs beside `document` and `timeline`.
module hanim.machine.tool;

import std;
import openas;
import hanim;
import hanim.machine;
import meng.agent.documents;
import mlibs.json;
import mcpplibs.os;
import nlohmann.json;

namespace hanim::machine::tool {

namespace {

namespace os = mcpplibs::os;
namespace agent = meng::agent;
namespace documents = meng::agent::documents;
using Json = nlohmann::json;
using agent::Answer;
using agent::DesignNode;
using agent::DesignProperty;
using agent::Request;
using agent::ValueType;
using mlibs::json::Node;

constexpr std::string_view suffix = ".machine.xdef.json";

void wrong(Answer& answer, std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); }

std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.filename().u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}
std::string fixed(double value) {
    std::string out = std::format("{:.3f}", value);
    while (out.ends_with('0')) out.pop_back();
    if (out.ends_with('.')) out.pop_back();
    return out;
}

struct Opened {
    std::string text;
    File file;
};
std::expected<Opened, std::string> open(const std::filesystem::path& path) {
    auto text = os::fs::read(path);
    if (!text) return std::unexpected(std::format("cannot read {}: {}", utf8(path), text.error().message()));
    auto read_file = read(*text, utf8(path));
    if (!read_file) return std::unexpected(read_file.error().text());
    return Opened{std::string(std::move(*text)), std::move(*read_file)};
}

std::string condition_label(const Node& when) {
    if (when.boolean()) return *when.boolean() ? "always" : "never";
    if (const auto text = when.text()) return std::string(*text);  // a condition written as text (D-398)
    if (when["all"]) return "all of …";
    if (when["any"]) return "any of …";
    if (const Node inner = when["not"]) return "not " + condition_label(inner);
    const std::string input = when["input"].text().value_or("?");
    if (when["fired"]) return input + " fired";
    if (const auto is = when["is"].boolean()) return *is ? input : "not " + input;
    for (const std::string_view op : {"==", "!=", "<", "<=", ">", ">="})
        if (const auto value = when[op].number()) return std::format("{} {} {}", input, op, fixed(*value));
    return "?";
}
// What takes a transition: its event, its condition, its wait ("on press when hovered after 0.4 s"; "always").
std::string taken_label(const Node& transition) {
    std::string out;
    if (const auto on = transition["on"].text()) out += "on " + *on;
    if (const Node when = transition["when"]) out += std::string(out.empty() ? "" : " ") + "when " + condition_label(when);
    if (const auto after = transition["after"].number()) out += std::format("{}after {} s", out.empty() ? "" : " ", fixed(*after));
    return out.empty() ? std::string("always") : out;
}
std::string transition_label(const Node& transition) {
    const std::string taken = taken_label(transition);
    return std::format("{} → {}{}", transition["from"].text().value_or("?"), transition["to"].text().value_or("?"), taken == "always" ? std::string() : " " + taken);
}
std::string write_label(const Node& write) {
    const std::string at = fixed(write["at"].number().value_or(0));
    if (const auto set = write["set"].text()) return std::format("{} s: {} = {}", at, *set, write["value"].dump());
    if (const auto fire = write["fire"].text()) return std::format("{} s: fire {}", at, *fire);
    return std::format("{} s: send {}", at, write["send"].text().value_or("?"));
}
// ── what the operations answer ──

Json states_of(const Node& list) {
    Json out = Json::array();
    for (const Node& state : list.items()) {
        Json one{{"name", state["name"].text().value_or("")}};
        if (state["parallel"].boolean().value_or(false)) one["parallel"] = true;
        if (const auto initial = state["initial"].text()) one["initial"] = *initial;
        if (const auto place = state["at"].items(); place.size() == 2) one["at"] = Json::array({place[0].number().value_or(0), place[1].number().value_or(0)});
        if (const auto source = state["play"]["source"].text()) one["plays"] = *source;
        if (const auto length = state["play"]["length"].number()) one["length"] = *length;
        if (state["states"].is_array()) one["states"] = states_of(state["states"]);
        out.push_back(std::move(one));
    }
    return out;
}

void check(Answer& answer, const std::filesystem::path& path) {
    auto opened = open(path);
    if (!opened) return wrong(answer, opened.error());
    auto document = mlibs::json::Document::parse(opened->text, utf8(path));
    const Node machine = document->root()["machine"];
    const sc::Chart& chart = opened->file.description->chart;
    Json inputs = Json::array();
    for (std::uint16_t index = 0; index < chart.inputs(); ++index) {
        const sc::InputId input{index};
        const auto kind = chart.kind(input);
        inputs.push_back({{"name", std::string(chart.name(input))},
                          {"type", kind == sc::InputKind::boolean ? "boolean" : kind == sc::InputKind::number ? "number" : kind == sc::InputKind::choice ? "choice" : "trigger"}});
    }
    Json transitions = Json::array();
    const auto written = machine["transitions"].items();
    for (std::size_t index = 0; index < chart.transitions().size(); ++index) {
        const sc::Transition& transition = chart.transitions()[index];
        Json one{{"from", transition.from.index == sc::root.index ? std::string("*") : std::string(chart.name(transition.from))},
                 {"to", std::string(chart.name(transition.to))},
                 {"label", index < written.size() ? transition_label(written[index]) : std::string()},
                 {"taken", index < written.size() ? taken_label(written[index]) : std::string()},
                 {"fade", opened->file.description->blends[index].fade.count()}};
        transitions.push_back(std::move(one));
    }
    Json layers = Json::array();
    for (const sc::StateId layer : opened->file.description->layers) layers.push_back(std::string(chart.name(layer)));
    answer.data(Json{{"ok", true},
                     {"initial", machine["initial"].text().value_or(chart.children(sc::root).empty() ? std::string() : std::string(chart.name(chart.initial(sc::root))))},
                     {"states", states_of(machine["states"])},
                     {"inputs", std::move(inputs)},
                     {"transitions", std::move(transitions)},
                     {"sources", opened->file.sources},
                     {"layers", std::move(layers)},
                     {"bindings", opened->file.description->bindings.size()},
                     {"trial", opened->file.trial.size()},
                     {"length", opened->file.length.count()}}
                    .dump());
    answer.result();
}

void at(Answer& answer, const std::filesystem::path& path, const Request& request) {
    auto opened = open(path);
    if (!opened) return wrong(answer, opened.error());
    const auto time = request["time"].number();
    if (!time || !std::isfinite(*time) || *time < 0) return wrong(answer, "`time` is seconds into the trial, zero or more");
    auto machine = tried(opened->file, seconds{*time});
    if (!machine) return wrong(answer, machine.error().text());
    const sc::Chart& chart = opened->file.description->chart;
    Json active = Json::array();
    for (std::uint16_t index = 1; index < chart.states(); ++index)
        if (machine->run().active(sc::StateId{index})) active.push_back(std::string(chart.name(sc::StateId{index})));
    Json sources = Json::array();
    for (const Source& source : machine->sources())
        sources.push_back({{"layer", source.layer},
                           {"state", std::string(chart.name(source.state))},
                           {"source", source.source < opened->file.sources.size() ? opened->file.sources[source.source] : std::to_string(source.source)},
                           {"time", source.time.count()},
                           {"weight", source.weight}});
    Json inputs = Json::object();
    for (std::uint16_t index = 0; index < chart.inputs(); ++index) inputs[std::string(chart.name(sc::InputId{index}))] = machine->run().value(sc::InputId{index});
    std::vector<double> values(opened->file.description->bindings.size());
    machine->bound(values);
    Json bound = Json::object();
    for (std::size_t index = 0; index < values.size(); ++index) bound[opened->file.description->bindings[index].property] = values[index];
    answer.data(Json{{"time", *time}, {"active", std::move(active)}, {"sources", std::move(sources)}, {"inputs", std::move(inputs)}, {"bound", std::move(bound)}}.dump());
    answer.result();
}

// ── the design's addresses ──

constexpr std::array<std::string_view, 5> sections{"inputs", "states", "transitions", "bindings", "trial"};
// A section's items' kind of node.
std::string_view item_kind(std::string_view section) {
    if (section == "inputs") return "input";
    if (section == "states") return "state";
    if (section == "transitions") return "transition";
    if (section == "bindings") return "binding";
    return "write";
}

struct Located {
    std::string pointer;  // "/machine", "/machine/states/1/states/0"
    std::string kind;     // machine, a section's name, or its item's kind
};
std::expected<Located, std::string> locate(const Node& root, const documents::Address& address) {
    if (address.inside.empty()) return Located{"/machine", "machine"};
    const std::string& section = address.inside.front();
    if (!std::ranges::contains(sections, section)) return std::unexpected(std::format("`{}` is no part of a machine (inputs, states, transitions, bindings, trial)", section));
    std::string pointer = "/machine/" + section;
    if (address.inside.size() == 1) return Located{pointer, section};
    const Node list = root.at(pointer);
    if (section == "inputs") {
        if (address.inside.size() > 2) return std::unexpected(std::string("an input has no nodes inside it"));
        const auto items = list.items();
        for (std::size_t index = 0; index < items.size(); ++index)
            if (items[index]["name"].text() == address.inside[1]) return Located{std::format("{}/{}", pointer, index), "input"};
        return std::unexpected(std::format("`{}` has no input `{}`", address.stem, address.inside[1]));
    }
    if (section == "states") {
        Node here = list;
        for (std::size_t at = 1; at < address.inside.size(); ++at) {
            const auto items = here.items();
            const auto found = std::ranges::find_if(items, [&](const Node& item) { return item["name"].text() == address.inside[at]; });
            if (found == items.end()) return std::unexpected(std::format("`{}` has no state `{}` there", address.stem, address.inside[at]));
            pointer += std::format("/{}", found - items.begin());
            if (at + 1 < address.inside.size()) {
                pointer += "/states";
                here = (*found)["states"];
            }
        }
        return Located{pointer, "state"};
    }
    const auto index = documents::index_of(address.inside[1]);
    if (address.inside.size() > 2 || !index || *index >= list.size())
        return std::unexpected(std::format("`{}` has no {} `{}` (by its index)", address.stem, item_kind(section), address.inside[1]));
    return Located{std::format("{}/{}", pointer, *index), std::string(item_kind(section))};
}

constexpr auto in_machine = [](const Node& root, const documents::Address& at) { return locate(root, at); };

std::size_t inside_count(const Node& node) { return node.is_array() ? node.size() : 0; }

// Each state's address by its name (names are the chart's own, each once).
void state_addresses(const Node& list, const std::string& base, std::map<std::string, std::string, std::less<>>& out) {
    for (const Node& state : list.items()) {
        const std::string name = state["name"].text().value_or("");
        const std::string address = base + "/" + name;
        out.emplace(name, address);
        if (state["states"].is_array()) state_addresses(state["states"], address, out);
    }
}

}  // namespace

// ── the subject ──

Machines::Machines(std::filesystem::path directory)
    : Designed({.name = "machine", .interface_name = "hanim.machine@1", .capabilities = {.observation = true, .control = true}, .operations = catalog,
                .listing = tool::listing, .guide = tool::guide},
               {.name = "machine",
             .suffix = suffix,
             .directory = std::move(directory),
             .locate = [](const Node& root, const std::string& stem, std::span<const std::string> inside) -> std::expected<documents::Located, std::string> {
                 const auto located = locate(root, {.stem = stem, .inside = {inside.begin(), inside.end()}});
                 if (!located) return std::unexpected(located.error());
                 // Into a node: the array its items are in.
                 std::optional<std::string> into;
                 if (located->kind == "state") into = located->pointer + "/states";
                 else if (std::ranges::contains(sections, located->kind)) into = located->pointer;
                 return documents::Located{.pointer = located->pointer, .inside = std::move(into)};
             },
             .refused = [](std::string_view text, std::string_view file) -> std::optional<std::string> {
                 if (auto checked = read(text, file); !checked) return checked.error().text();
                 return std::nullopt;
             }}) {}

void Machines::operate(std::string_view operation, const Request& request, Answer& answer) {
    if (std::ranges::contains(std::array<std::string_view, 5>{"machine.set", "machine.insert", "machine.remove", "machine.move", "machine.edit"}, operation)) return change(operation, request, answer);
    const auto file = request["file"].text();
    if (!file) return wrong(answer, std::format("`{}` names its `file`: a <name>{}", operation, suffix));
    if (operation == "machine.check") return check(answer, files_.path(*file));
    if (operation == "machine.at") return tool::at(answer, files_.path(*file), request);
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the machine's operations", operation));
}

std::expected<std::vector<DesignNode>, std::string> Machines::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const auto& [name, text] : texts()) {
            const auto document = files_.read(text, name);
            const std::string stem = name.substr(0, name.size() - suffix.size());
            std::string label = stem;
            if (!document) label += " (does not read)";
            else if (const auto states = document->root()["machine"]["states"]; states.is_array()) label += std::format(" ({} states)", states.size());
            out.push_back({.address = stem, .kind = "machine", .label = std::move(label), .children = document ? sections.size() : 0});
        }
        return out;
    }
    const auto opened = files_.node(address, in_machine);
    if (!opened) return std::unexpected(opened.error());
    const auto& [place, document, located] = *opened;
    const Node root = document.root();
    const std::string base(address);
    const Node node = root.at(located.pointer);
    if (located.kind == "machine") {
        for (const std::string_view section : sections)
            out.push_back({.address = std::format("{}/{}", base, section), .kind = std::string(section), .label = std::string(section), .children = inside_count(node[section])});
        return out;
    }
    if (located.kind == "state" || located.kind == "states") {
        const Node list = located.kind == "state" ? node["states"] : node;
        for (const Node& state : list.items()) {
            std::string label = state["name"].text().value_or("?");
            if (state["parallel"].boolean().value_or(false)) label += " (parallel)";
            if (const auto source = state["play"]["source"].text()) label += " ▸ " + *source;
            out.push_back({.address = std::format("{}/{}", base, state["name"].text().value_or("?")), .kind = "state", .label = std::move(label), .children = inside_count(state["states"])});
        }
        return out;
    }
    if (located.kind == "inputs") {
        for (const Node& input : node.items())
            out.push_back({.address = std::format("{}/{}", base, input["name"].text().value_or("?")), .kind = "input",
                           .label = std::format("{} ({})", input["name"].text().value_or("?"), input["type"].text().value_or("?")), .children = 0});
        return out;
    }
    if (std::ranges::contains(sections, located.kind)) {
        const auto items = node.items();
        for (std::size_t index = 0; index < items.size(); ++index) {
            std::string label = located.kind == "transitions" ? transition_label(items[index])
                                : located.kind == "bindings"  ? std::format("{} ← {}", items[index]["property"].text().value_or("?"), items[index]["input"].text().value_or("?"))
                                                               : write_label(items[index]);
            out.push_back({.address = std::format("{}/{}", base, index), .kind = std::string(item_kind(located.kind)), .label = std::move(label), .children = 0});
        }
    }
    return out;  // an input, a transition, a binding, a write: nothing inside
}

std::vector<agent::NodeKind> Machines::kinds() const {
    const auto insert = [](std::string_view value) {
        return std::format(R"({{"op":"machine.insert","node":{{"$parent":{{}}}},"index":{{"$index":{{}}}},"value":{}}})", value);
    };
    constexpr std::string_view remove = R"({"op":"machine.remove","node":{"$address":{}}})";
    constexpr std::string_view move = R"({"op":"machine.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})";
    constexpr std::string_view copy = R"({"op":"machine.insert","node":{"$parent":{}},"index":{"$index":{}},"from":{"$address":{}}})";
    return {
        {.kind = "machine", .summary = "an animation state machine: its inputs, states, transitions, bindings and a trial to try it by"},
        {.kind = "inputs", .summary = "a machine's inputs: booleans, numbers and triggers its host writes", .insert = insert(R"({"name":"input","type":"boolean"})")},
        {.kind = "input", .summary = "an input: its name, its type, its initial value", .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy)},
        {.kind = "states", .summary = "a machine's top states", .insert = insert(R"({"name":"state"})")},
        {.kind = "state", .summary = "a state: what it plays (a source by name, its speed and length, looped or held), its child states and the one entered first",
         .insert = insert(R"({"name":"state"})"), .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy)},
        {.kind = "transitions", .summary = "a machine's transitions, earlier ones first from the same state", .insert = insert(R"({"from":"*","to":"state"})")},
        {.kind = "transition", .summary = "a transition: from, to, on an event, when a condition holds or after a dwell; its crossfade's fade and ease",
         .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy)},
        {.kind = "bindings", .summary = "a machine's bindings: properties that take an input's mapped value", .insert = insert(R"({"property":"property","input":"input"})")},
        {.kind = "binding", .summary = "a binding: the property, the input, its map, both ways or not", .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy)},
        {.kind = "trial", .summary = "a trial: writes at instants to try the machine by, what its time plays", .insert = insert(R"({"at":0,"set":"input","value":true})")},
        {.kind = "write", .summary = "a write of the trial: at its second, an input set or fired, an event sent", .remove = std::string(remove), .move = std::string(move), .duplicate = std::string(copy)},
    };
}

std::expected<std::vector<DesignProperty>, std::string> Machines::properties(std::string_view address) {
    const auto opened = files_.node(address, in_machine);
    if (!opened) return std::unexpected(opened.error());
    const auto& [place, document, located] = *opened;
    const Node root = document.root();
    const Node node = root.at(located.pointer);
    const Node machine = root["machine"];
    // The names a choice or a reference takes.
    const auto names = [](const Node& list, std::string_view key = "name") {
        std::string out;
        for (const Node& item : list.items()) {
            const auto name = key.empty() ? item.text() : item[key].text();
            if (name) out += (out.empty() ? "" : " ") + *name;
        }
        return out;
    };
    std::vector<DesignProperty> out;
    if (located.kind == "machine") {
        out.push_back(files_.property(address, "doc", ValueType::text, node["doc"], true));
        out.push_back(files_.property(address, "sources", ValueType::list, node["sources"], true, "text"));
        out.push_back(files_.property(address, "events", ValueType::list, node["events"], true, "text"));
        out.push_back(files_.property(address, "initial", ValueType::reference, node["initial"], true, "state"));
        out.push_back(files_.property(address, "layers", ValueType::list, node["layers"], true, "reference"));
        out.push_back(files_.property(address, "blend", ValueType::json, node["blend"], true));
        out.push_back(files_.property(address, "length", ValueType::duration, node["length"], true));
        return out;
    }
    if (located.kind == "input") {
        out.push_back(files_.property(address, "name", ValueType::text, node["name"]));
        out.push_back(files_.property(address, "type", ValueType::choice, node["type"], false, "boolean number trigger"));
        const bool boolean = node["type"].text() == "boolean";
        out.push_back(files_.property(address, "initial", boolean ? ValueType::boolean : ValueType::number, node["initial"], true));
        out.push_back(files_.property(address, "doc", ValueType::text, node["doc"], true));
        return out;
    }
    if (located.kind == "state") {
        out.push_back(files_.property(address, "name", ValueType::text, node["name"]));
        out.push_back(files_.property(address, "parallel", ValueType::boolean, node["parallel"], true));
        out.push_back(files_.property(address, "initial", ValueType::choice, node["initial"], true, names(node["states"])));
        out.push_back(files_.property(address, "play", ValueType::json, node["play"], true));
        out.push_back(files_.property(address, "at", ValueType::vector, node["at"], true));
        if (const Node play = node["play"]; play.is_object()) {
            // What it plays, field by field.
            std::string sources = names(machine["sources"], "");
            if (sources.empty()) sources = std::string(play["source"].text().value_or(""));
            out.push_back(files_.property(address, "play/source", ValueType::choice, play["source"], false, sources));
            out.push_back(files_.property(address, "play/speed", ValueType::number, play["speed"], true));
            out.push_back(files_.property(address, "play/length", ValueType::duration, play["length"], true));
            out.push_back(files_.property(address, "play/loop", ValueType::boolean, play["loop"], true));
        }
        out.push_back(files_.property(address, "doc", ValueType::text, node["doc"], true));
        return out;
    }
    if (located.kind == "transition") {
        out.push_back(files_.property(address, "from", ValueType::reference, node["from"], false, "state"));
        out.push_back(files_.property(address, "to", ValueType::reference, node["to"], false, "state"));
        out.push_back(files_.property(address, "on", ValueType::choice, node["on"], true, names(machine["events"], "")));
        out.push_back(files_.property(address, "when", ValueType::json, node["when"], true));
        out.push_back(files_.property(address, "after", ValueType::duration, node["after"], true));
        out.push_back(files_.property(address, "fade", ValueType::duration, node["fade"], true));
        out.push_back(files_.property(address, "ease", ValueType::ease, node["ease"], true));
        out.push_back(files_.property(address, "doc", ValueType::text, node["doc"], true));
        return out;
    }
    if (located.kind == "binding") {
        out.push_back(files_.property(address, "property", ValueType::text, node["property"]));
        out.push_back(files_.property(address, "input", ValueType::reference, node["input"], false, "input"));
        out.push_back(files_.property(address, "map", ValueType::json, node["map"], true));
        out.push_back(files_.property(address, "both_ways", ValueType::boolean, node["both_ways"], true));
        return out;
    }
    if (located.kind == "write") {
        out.push_back(files_.property(address, "at", ValueType::duration, node["at"]));
        for (const std::string_view key : {"set", "fire", "send"})
            if (node[key]) out.push_back(files_.property(address, key, ValueType::text, node[key]));
        if (node["set"]) out.push_back(files_.property(address, "value", ValueType::json, node["value"]));
        return out;
    }
    return out;  // a section: its items are its nodes
}

std::expected<agent::DesignTime, std::string> Machines::time(std::string_view at) {
    if (at.empty()) return std::unexpected(std::string("a directory's machines each have their trial's time: `at` names one (ask `tree`)"));
    const std::string stem = documents::split(at).stem;
    auto opened = open(files_.path(stem + std::string(suffix)));
    if (!opened) return std::unexpected(opened.error());
    auto document = mlibs::json::Document::parse(opened->text, stem);
    std::map<std::string, std::string, std::less<>> addresses;
    state_addresses(document->root()["machine"]["states"], stem + "/states", addresses);
    const sc::Chart& chart = opened->file.description->chart;
    agent::DesignTime out{.duration = opened->file.length.count(), .rate = 60, .markers = {}, .spans = {}};
    const auto trial = document->root()["machine"]["trial"].items();
    for (const Node& write : trial) out.markers.push_back({.name = write_label(write), .time = write["at"].number().value_or(0)});
    auto spans = machine::spans(opened->file);
    if (!spans) return std::unexpected(spans.error().text());
    for (const Span& span : *spans) {
        const std::string name(chart.name(span.state));
        out.spans.push_back({.address = addresses.contains(name) ? addresses.find(name)->second : name, .label = name, .start = span.from.count(), .end = span.to.count(), .write = {}});
    }
    return out;
}

}  // namespace hanim::machine::tool
