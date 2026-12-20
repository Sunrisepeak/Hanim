// hanim.studio's subject `document` as a designed subject (meng.agent.design@1; the plan's H1, H2): a directory's
// animation documents as a tree of nodes, each node's properties typed and written by `document.set`, its
// structure by `document.insert`, `remove` and `move`; each document's time; its picture at a moment and the object
// that drew a pixel. The edits themselves (`change`) splice the text at a JSON pointer (:edit) and read the whole
// document before writing it, for the command line as for an editor.
module hanim.studio;

import std;
import mlibs.rhi;
import openas;
import meng.agent;
import mlibs.json;
import mlibs.hash;
import mlibs.trace;
import mcpplibs.os;
import mlibs.text.math;

namespace hanim::studio {

namespace {

namespace agent = meng::agent;
using agent::DesignNode;
using agent::DesignProperty;
using agent::ValueType;

constexpr std::string_view suffix = ".animation.xdef.json";

struct Opened {
    std::uint64_t text = 0;  // the hash of the text it was opened from
    std::optional<Studio> studio;
};

std::string stem_of(std::string_view file) { return std::string(file.substr(0, file.size() - suffix.size())); }

// A node's address, read: its document and what is inside it.
struct Address {
    std::string document;             // the stem
    std::vector<std::string> inside;  // "objects", "<id>"; or "program", "2", "0"
};
Address split(std::string_view address) {
    Address out;
    for (const auto part : std::views::split(address, '/')) {
        const std::string_view word(part.begin(), part.end());
        if (out.document.empty() && out.inside.empty()) out.document = word;
        else out.inside.emplace_back(word);
    }
    return out;
}

std::optional<std::size_t> number_of(std::string_view word) {
    std::size_t value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (error != std::errc{} || end != word.data() + word.size() || word.empty()) return std::nullopt;
    return value;
}

// What a node is in its document: its JSON pointer, and what kind of node.
struct Located {
    std::string pointer;  // "" the document; "/objects" the objects; "/objects/1"; "/program/items/2"
    std::string kind;     // document, objects, object, step; a formula's term, a graph's axes or function
    std::string term;     // a term's address in its formula's tree ("0.sup")
};

// A formula object's tree, read from its LaTeX (no font needed).
std::expected<mlibs::text::math::Formula, std::string> formula_tree(mlibs::json::Node object) {
    const auto latex = object["shape"]["formula"]["latex"].text();
    if (!latex) return std::unexpected(std::string("the formula has no `latex`"));
    auto tree = mlibs::text::math::parse(*latex);
    if (!tree) return std::unexpected(std::format("its LaTeX stops at byte {}: {}", tree.error().at, tree.error().what));
    return std::move(*tree);
}
std::string term_label(const mlibs::text::math::Node& node) {
    constexpr std::array<std::string_view, 10> kinds{"row", "atom", "fraction", "scripts", "radical", "fenced", "operator", "accent", "matrix", "space"};
    std::string out(kinds[static_cast<std::size_t>(node.kind)]);
    if (!node.text.empty() && node.kind != mlibs::text::math::Kind::fenced) {
        out += " ";
        for (const char32_t code : node.text) {
            // UTF-8 of each character.
            if (code < 0x80) out += static_cast<char>(code);
            else if (code < 0x800) out += static_cast<char>(0xC0 | (code >> 6)), out += static_cast<char>(0x80 | (code & 0x3F));
            else if (code < 0x10000)
                out += static_cast<char>(0xE0 | (code >> 12)), out += static_cast<char>(0x80 | ((code >> 6) & 0x3F)), out += static_cast<char>(0x80 | (code & 0x3F));
            else
                out += static_cast<char>(0xF0 | (code >> 18)), out += static_cast<char>(0x80 | ((code >> 12) & 0x3F)), out += static_cast<char>(0x80 | ((code >> 6) & 0x3F)),
                    out += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
    return out;
}
std::expected<Located, std::string> locate(mlibs::json::Node root, const Address& address) {
    const auto& inside = address.inside;
    if (inside.empty()) return Located{"", "document"};
    if (inside.front() == "objects") {
        if (inside.size() == 1) return Located{"/objects", "objects"};
        const auto objects = root["objects"].items();
        for (std::size_t index = 0; index < objects.size(); ++index) {
            if (objects[index]["id"].text() != inside[1]) continue;
            const std::string pointer = std::format("/objects/{}", index);
            if (inside.size() == 2) return Located{pointer, "object"};
            // Inside a formula: a term by its address; inside a graph: its axes, a function.
            if (inside.size() > 3) return std::unexpected(std::format("`{}`: a term or a graph's part is named in one word (`0.sup`, `axes`, `function.1`)", inside[1]));
            if (objects[index]["shape"]["formula"].is_object()) {
                auto tree = formula_tree(objects[index]);
                if (!tree) return std::unexpected(tree.error());
                if (!tree->find(inside[2]) || inside[2].empty()) return std::unexpected(std::format("the formula `{}` has no term `{}` (ask `tree`)", inside[1], inside[2]));
                return Located{pointer, "term", inside[2]};
            }
            if (objects[index]["shape"]["graph"].is_object()) {
                const auto graph = objects[index]["shape"]["graph"];
                if (inside[2] == "axes") return Located{pointer + "/shape/graph", "axes"};
                if (inside[2].starts_with("function.")) {
                    const auto number = number_of(std::string_view(inside[2]).substr(9));
                    if (number && *number < graph["functions"].size()) return Located{std::format("{}/shape/graph/functions/{}", pointer, *number), "function"};
                }
                return std::unexpected(std::format("the graph `{}` has no part `{}` (axes, function.<k>)", inside[1], inside[2]));
            }
            return std::unexpected(std::string("a shape has no nodes inside it"));
        }
        return std::unexpected(std::format("`{}` has no object `{}`", address.document, inside[1]));
    }
    if (inside.front() == "world") {
        if (!root["world"].is_object()) return std::unexpected(std::format("`{}` has no world", address.document));
        if (inside.size() == 1) return Located{"/world", "world"};
        if (inside.size() > 2) return std::unexpected(std::string("a world's node has no nodes inside it"));
        const auto nodes = root["world"]["nodes"].items();
        for (std::size_t index = 0; index < nodes.size(); ++index)
            if (nodes[index]["id"].text() == inside[1]) return Located{std::format("/world/nodes/{}", index), "node"};
        return std::unexpected(std::format("`{}`'s world has no node `{}`", address.document, inside[1]));
    }
    if (inside.front() != "program") return std::unexpected(std::format("`{}` is no part of a document (objects, world, program)", inside.front()));
    std::string pointer = "/program";
    mlibs::json::Node step = root["program"];
    for (std::size_t at = 1; at < inside.size(); ++at) {
        const auto index = number_of(inside[at]);
        if (!index) return std::unexpected(std::format("`{}` is no step's place", inside[at]));
        if (step["items"].is_array() && *index < step["items"].size()) {
            pointer += std::format("/items/{}", *index);
            step = step["items"][*index];
        } else if (step["item"].is_object() && *index == 0) {
            pointer += "/item";
            step = step["item"];
        } else {
            return std::unexpected(std::format("the step at `{}` has no step {}", pointer, *index));
        }
    }
    return Located{pointer, "step"};
}

// A step's pointer as an address inside its document: /program/items/2/items/0 is program/2/0, a loop's item 0.
std::string address_of(std::string_view stem, std::string_view pointer) {
    std::string out = std::format("{}/program", stem);
    std::vector<std::string> words;
    for (const auto part : std::views::split(pointer, '/'))
        if (!std::string_view(part.begin(), part.end()).empty()) words.emplace_back(part.begin(), part.end());
    for (std::size_t at = 1; at < words.size(); ++at) {
        if (words[at] == "items" && at + 1 < words.size()) out += "/" + words[++at];
        else if (words[at] == "item") out += "/0";
    }
    return out;
}

std::string fixed(double value) {
    std::string out = std::format("{:.3f}", value);
    while (out.ends_with('0')) out.pop_back();
    if (out.ends_with('.')) out.pop_back();
    return out;
}

std::string step_label(mlibs::json::Node step) {
    std::string out = step["do"].text().value_or("step");
    if (const auto object = step["object"].text()) out += " " + *object;
    if (const auto name = step["name"].text()) out += " " + *name;
    if (const auto duration = step["duration"].number()) out += std::format(" · {} s", fixed(*duration));
    return out;
}

std::size_t steps_in(mlibs::json::Node step) {
    if (step["items"].is_array()) return step["items"].size();
    return step["item"].is_object() ? 1 : 0;
}

// What a member's value is, from its key and the JSON it has.
ValueType type_of(std::string_view key, mlibs::json::Node value, std::string& values, std::string& unit) {
    if (key == "node") {
        values = "node";
        return ValueType::reference;
    }
    if (key == "object" || key == "into" || key == "with") {
        values = "object";
        return ValueType::reference;
    }
    if (key == "objects") {
        values = "reference";
        return ValueType::list;
    }
    if (key == "duration" || key == "period" || key == "step") {
        unit = "s";
        return ValueType::duration;
    }
    if (key == "ease") return ValueType::ease;
    if (key == "color" || key == "fill" || key == "background") return ValueType::color;
    if (key == "degrees" || key == "rotation") unit = "deg";
    if (key == "at" || key == "to" || key == "by" || key == "size") unit = value.is_array() || key != "to" ? "px" : "";
    if (value.is_boolean()) return ValueType::boolean;
    if (value.is_integer() && (key == "bounces" || key == "count" || key == "points" || key == "version")) return ValueType::integer;
    if (value.is_number()) return ValueType::number;
    if (value.is_string()) return ValueType::text;
    if (value.is_array()) {
        const auto items = value.items();
        if (!items.empty() && items.size() <= 4 && std::ranges::all_of(items, [](const mlibs::json::Node& item) { return item.is_number(); })) return ValueType::vector;
        return ValueType::list;
    }
    return ValueType::json;
}

std::string set_request(std::string_view node, std::string_view property) {
    return std::format(R"({{"op":"document.set","node":{},"property":{},"value":{{"$value":{{}}}}}})", agent::json_text(node), agent::json_text(property));
}

DesignProperty member_property(std::string_view node, std::string_view key, std::string_view property, mlibs::json::Node value, bool writable = true) {
    DesignProperty out{.name = std::string(property), .value = value ? value.dump() : std::string("null")};
    out.type = type_of(key, value, out.values, out.unit);
    if (key == "opacity") out.minimum = 0.0, out.maximum = 1.0;
    if (out.type == ValueType::duration) out.minimum = 0.0;
    out.animatable = out.type == ValueType::number || out.type == ValueType::vector || out.type == ValueType::color;
    if (writable) out.write = set_request(node, property);
    return out;
}

constexpr std::string_view step_names =
    "sequence parallel stagger wait loop marker move_to move_by rotate_to rotate_by scale_to scale_by fill_to fade_to morph drop pulse shake wobble "
    "fade_in rise_in sink_in slide_in settle_in pop_in zoom_in spin_in unfold_in write_in drop_in fade_out rise_out sink_out slide_out settle_out "
    "pop_out zoom_out spin_out fold_out unwrite bounce flash heartbeat rubber_band swing tada nudge bob breathe spin sway orbit blink arc_to swap reorder "
    "place_to turn_to turn_through scale3_to color3_to camera_orbit camera_dolly camera_look";

bool container(std::string_view kind) { return kind == "sequence" || kind == "parallel" || kind == "stagger" || kind == "loop"; }

}  // namespace

struct Documents::Held {
    std::filesystem::path directory;  // empty: not designed
    std::unique_ptr<DocumentWrites> writes;  // where its edits are written off the caller's thread (before `sources`: it outlives them)
    std::optional<DocumentSources> sources;
    std::map<std::string, Opened> opened;  // by file name
    // A document's JSON, parsed once while its text is the same (a tree of every document reads each a few times).
    struct Parsed {
        std::uint64_t text = 0;
        std::optional<mlibs::json::Document> document;
    };
    std::map<std::string, Parsed> parsed;  // by file name
    [[nodiscard]] std::expected<const mlibs::json::Document*, std::string> parsed_of(const std::string& file, const std::string& text) {
        Parsed& kept = parsed[file];
        const std::uint64_t hash = mlibs::hash::fnv1a(text);
        if (!kept.document || kept.text != hash) {
            auto document = mlibs::json::Document::parse(text, file);
            if (!document) {
                parsed.erase(file);
                return std::unexpected(std::format("{} does not read: {}", file, document.error().text()));
            }
            kept = {.text = hash, .document = std::move(*document)};
        }
        return &*kept.document;
    }

    [[nodiscard]] std::map<std::string, std::string> texts() { return sources ? sources->texts() : std::map<std::string, std::string>{}; }
    // A document's text by its stem: its file alone read (a tree of every document asks once a node).
    [[nodiscard]] std::expected<std::pair<std::string, std::string>, std::string> text_of(std::string_view stem) {
        const std::string file = std::format("{}{}", stem, suffix);
        auto text = sources ? sources->text(file) : std::nullopt;
        if (!text) return std::unexpected(std::format("no document `{}` here (ask `tree`)", stem));
        return std::pair{file, std::move(*text)};
    }
    // The document of a stem, opened (kept while its text is the same).
    [[nodiscard]] std::expected<Studio*, std::string> studio_of(std::string_view stem) {
        auto text = text_of(stem);
        if (!text) return std::unexpected(text.error());
        Opened& opened_one = opened[text->first];
        const std::uint64_t hash = mlibs::hash::fnv1a(text->second);
        if (!opened_one.studio || opened_one.text != hash) {
            auto document = read(text->second);
            if (!document) return std::unexpected(std::format("{}: {}", text->first, to_text(document.error())));
            document->directory = directory;  // the files it names (a glTF) beside it
            auto studio = Studio::open(*document);
            if (!studio) return std::unexpected(std::format("{}: {}", text->first, to_text(studio.error())));
            opened_one = {.text = hash, .studio = std::move(*studio)};
        }
        return &*opened_one.studio;
    }
};

Documents::Documents() : held_(std::make_unique<Held>()) {}
Documents::Documents(std::filesystem::path directory) : held_(std::make_unique<Held>()) {
    held_->directory = directory.empty() ? std::filesystem::path() : directory_of(std::move(directory));
    held_->sources.emplace(held_->directory);
}
Documents::~Documents() = default;

void Documents::write_behind(bool on) {
    if (held_->directory.empty() || on == static_cast<bool>(held_->writes)) return;
    if (held_->writes) held_->writes->flush();
    held_->sources.reset();
    held_->writes = on ? std::make_unique<DocumentWrites>() : nullptr;
    held_->sources.emplace(held_->directory, held_->writes.get());
}

void Documents::flush() {
    if (held_->writes) held_->writes->flush();
}

std::expected<std::string, std::string> Documents::read_file(const std::filesystem::path& file) const {
    if (held_->writes) {
        auto text = held_->writes->read(file);
        if (!text) return std::unexpected(std::string("it is not there"));
        return std::move(*text);
    }
    auto text = mcpplibs::os::fs::read(file);
    if (!text) return std::unexpected(text.error().message());
    return std::string(std::move(*text));
}

std::uint64_t Documents::state_hash() const {
    if (held_->directory.empty()) return 0;  // it keeps nothing between requests
    mlibs::hash::Fnv1a hash;
    for (const auto& [file, text] : held_->texts()) hash.str(file).str(text);
    return hash.value();
}

agent::Design* Documents::design() noexcept { return held_->directory.empty() ? nullptr : this; }
agent::Facets Documents::facets() const noexcept {
    if (held_->directory.empty()) return {};
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .time = true};
}
agent::Sources* Documents::sources() noexcept { return held_->sources ? &*held_->sources : nullptr; }

std::expected<std::filesystem::path, std::string> Documents::file_of(std::string_view file) const {
    if (file.empty()) return std::unexpected(std::string("no `file` given"));
    if (held_->directory.empty()) return mcpplibs::os::fs::from_utf8(file);
    if (!file.ends_with(suffix) || file.contains('/') || file.contains('\\') || file.starts_with('.'))
        return std::unexpected(std::format("`{}` is no document of this directory: a <name>{} there", file, suffix));
    return held_->directory / mcpplibs::os::fs::from_utf8(file);
}

std::expected<std::vector<DesignNode>, std::string> Documents::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        for (const auto& [file, text] : held_->texts()) {
            const auto parsed = held_->parsed_of(file, text);
            std::string label = stem_of(file);
            if (parsed) {
                const auto size = (*parsed)->root()["size"].items();
                if (size.size() == 2) label += std::format(" ({}×{})", fixed(size[0].number().value_or(0)), fixed(size[1].number().value_or(0)));
            } else {
                label += " (does not read)";
            }
            const std::size_t inner = parsed ? ((*parsed)->root()["world"].is_object() ? 3u : 2u) : 0u;
            out.push_back({.address = stem_of(file), .kind = "document", .label = std::move(label), .children = inner});
        }
        return out;
    }
    const Address split_address = split(address);
    auto text = held_->text_of(split_address.document);
    if (!text) return std::unexpected(text.error());
    const auto parsed = held_->parsed_of(text->first, text->second);
    if (!parsed) return std::unexpected(parsed.error());
    const auto root = (*parsed)->root();
    const auto located = locate(root, split_address);
    if (!located) return std::unexpected(located.error());
    const std::string base(address);
    if (located->kind == "document") {
        out.push_back({.address = base + "/objects", .kind = "objects", .label = "objects", .children = root["objects"].size()});
        if (root["world"].is_object()) out.push_back({.address = base + "/world", .kind = "world", .label = "world", .children = root["world"]["nodes"].size()});
        out.push_back({.address = base + "/program", .kind = "step", .label = step_label(root["program"]), .children = steps_in(root["program"])});
    } else if (located->kind == "objects") {
        for (const auto& object : root["objects"].items()) {
            const std::string id = object["id"].text().value_or("?");
            const auto shape = object["shape"].members();
            std::size_t inner = 0;
            if (object["shape"]["formula"].is_object())
                if (auto tree = formula_tree(object)) inner = tree->nodes.front().children.size();
            if (object["shape"]["graph"].is_object()) inner = 1 + object["shape"]["graph"]["functions"].size();
            out.push_back({.address = std::format("{}/{}", base, id), .kind = "object",
                           .label = std::format("{} ({})", id, shape.empty() ? std::string("?") : shape.front().first), .children = inner});
        }
    } else if (located->kind == "world") {
        for (const auto& node : root["world"]["nodes"].items()) {
            const auto mesh = node["mesh"].members();
            out.push_back({.address = std::format("{}/{}", base, node["id"].text().value_or("?")), .kind = "node",
                           .label = std::format("{} ({})", node["id"].text().value_or("?"), mesh.empty() ? std::string("?") : mesh.front().first), .children = 0});
        }
    } else if (located->kind == "object" || located->kind == "term") {
        const auto object = root.at(located->pointer);
        const std::string object_address = located->kind == "term" ? base.substr(0, base.rfind('/')) : base;
        if (object["shape"]["formula"].is_object()) {
            auto tree = formula_tree(object);
            if (!tree) return std::unexpected(tree.error());
            const auto* node = located->kind == "term" ? tree->find(located->term) : &tree->nodes.front();
            for (const auto child : node->children) {
                if (child == mlibs::text::math::no_node) continue;
                const auto& term = tree->nodes[child];
                std::size_t grand = 0;
                for (const auto inner : term.children) grand += inner != mlibs::text::math::no_node;
                out.push_back({.address = std::format("{}/{}", object_address, term.address), .kind = "term", .label = term_label(term), .children = grand});
            }
        } else if (object["shape"]["graph"].is_object()) {
            const auto graph = object["shape"]["graph"];
            out.push_back({.address = base + "/axes", .kind = "axes", .label = graph["grid"].boolean().value_or(false) ? "number plane" : "axes", .children = 0});
            const auto functions = graph["functions"].items();
            for (std::size_t index = 0; index < functions.size(); ++index)
                out.push_back({.address = std::format("{}/function.{}", base, index), .kind = "function",
                               .label = std::format("y = {}", functions[index]["y"].text().value_or("?")), .children = 0});
        }
    } else if (located->kind == "step") {
        const auto step = root.at(located->pointer);
        const auto inner = step["items"].is_array() ? step["items"].items() : step["item"].is_object() ? std::vector{step["item"]} : std::vector<mlibs::json::Node>{};
        for (std::size_t index = 0; index < inner.size(); ++index)
            out.push_back({.address = std::format("{}/{}", base, index), .kind = "step", .label = step_label(inner[index]), .children = steps_in(inner[index])});
    }
    return out;
}

std::vector<agent::NodeKind> Documents::kinds() const {
    return {
        {.kind = "document", .summary = "an animation document: its stage, its objects, its program"},
        {.kind = "objects", .summary = "a document's objects, drawn in their order",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"id":"shape","shape":{"circle":24},"fill":"#8899aa","at":[120,120]}})"},
        {.kind = "object", .summary = "a shape with a fill or a stroke, where it stands",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})"},
        {.kind = "world", .summary = "a document's 3D stage behind its plane: the camera, the sun and the nodes"},
        {.kind = "node", .summary = "a node of the world: a mesh (made by code, or a glTF file's), its colour and its place, rotation (a quaternion) and scale"},
        {.kind = "term", .summary = "a term of a formula, by its address in the formula's tree (`0.sup`): its LaTeX written in place"},
        {.kind = "axes", .summary = "a graph's axes (or number plane): its ranges, its size, its grid"},
        {.kind = "function", .summary = "a function a graph draws: y of x, its colour"},
        {.kind = "step", .summary = "a step of the program: a recipe or a move, or steps composed in a sequence, a parallel, a stagger or a loop",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"do":"wait","duration":0.5}})",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})"},
    };
}

std::expected<std::vector<DesignProperty>, std::string> Documents::properties(std::string_view address) {
    const Address split_address = split(address);
    auto text = held_->text_of(split_address.document);
    if (!text) return std::unexpected(text.error());
    const auto parsed = held_->parsed_of(text->first, text->second);
    if (!parsed) return std::unexpected(parsed.error());
    const auto root = (*parsed)->root();
    const auto located = locate(root, split_address);
    if (!located) return std::unexpected(located.error());
    std::vector<DesignProperty> out;
    if (located->kind == "document") {
        out.push_back(member_property(address, "version", "version", root["version"], false));
        out.push_back(member_property(address, "size", "size", root["size"]));
        out.push_back(member_property(address, "background", "background", root["background"]));
        out.back().optional = true;
        return out;
    }
    if (located->kind == "objects") return out;
    const auto node = root.at(located->pointer);
    if (located->kind == "term") {
        auto tree = formula_tree(node);
        if (!tree) return std::unexpected(tree.error());
        const auto* term = tree->find(located->term);
        const std::string source = tree->source.substr(term->source_begin, term->source_end - term->source_begin);
        out.push_back({.name = "latex", .type = ValueType::text, .value = agent::json_text(source), .write = set_request(address, "latex")});
        out.push_back({.name = "kind", .type = ValueType::text, .value = agent::json_text(term_label(*term))});
        return out;
    }
    if (located->kind == "world") {
        for (const auto& [key, property] : std::array<std::pair<std::string_view, std::string_view>, 4>{
                 {{"at", "camera/at"}, {"look", "camera/look"}, {"fov", "camera/fov"}, {"light", "light"}}}) {
            const auto value = key == "light" ? node["light"] : node["camera"][std::string(key)];
            DesignProperty one = member_property(address, key, property, value);
            one.unit = key == "fov" ? "deg" : "";
            if (!value) one.optional = true, one.type = key == "fov" ? ValueType::number : ValueType::vector;
            out.push_back(std::move(one));
        }
        return out;
    }
    if (located->kind == "node") {
        out.push_back(member_property(address, "id", "id", node["id"], false));
        out.push_back({.name = "mesh", .type = ValueType::json, .value = node["mesh"].dump(), .write = set_request(address, "mesh")});
        for (const std::string_view key : {"color", "roughness", "metallic", "at", "scale"}) {
            DesignProperty one = member_property(address, key, key, node[key]);
            if (key == "at" || key == "scale") one.unit = "";
            if (key == "roughness" || key == "metallic") one.minimum = 0.0, one.maximum = 1.0;
            if (!node[key]) {
                one.optional = true;
                one.type = key == "color" ? ValueType::color : key == "at" ? ValueType::vector : ValueType::number;
            }
            out.push_back(std::move(one));
        }
        // Its rotation as a quaternion [x, y, z, w] (an editor shows angles); written as one.
        std::string quaternion = "[0,0,0,1]";
        if (const auto value = node["rotation"]; value.is_array()) {
            quaternion = value.dump();
        } else if (value.is_object()) {
            const auto axis = value["axis"].items();
            if (axis.size() == 3) {
                const auto turn = mlibs::math::Quat::about({static_cast<float>(axis[0].number().value_or(0)), static_cast<float>(axis[1].number().value_or(0)),
                                                             static_cast<float>(axis[2].number().value_or(0))},
                                                            static_cast<float>(value["degrees"].number().value_or(0) * std::numbers::pi / 180));
                quaternion = std::format("[{},{},{},{}]", turn.x, turn.y, turn.z, turn.w);
            }
        }
        out.push_back({.name = "rotation", .type = ValueType::rotation, .value = quaternion, .optional = !node["rotation"], .write = set_request(address, "rotation")});
        return out;
    }
    if (located->kind == "axes") {
        for (const std::string_view key : {"x", "y", "size", "grid"}) {
            DesignProperty property = member_property(address, key, key, node[key]);
            if (!node[key]) property.optional = true, property.type = key == "grid" ? ValueType::boolean : ValueType::vector;
            out.push_back(std::move(property));
        }
        return out;
    }
    if (located->kind == "function") {
        out.push_back(member_property(address, "y", "y", node["y"]));
        DesignProperty color = member_property(address, "color", "color", node["color"]);
        color.optional = !node["color"];
        color.type = ValueType::color;
        out.push_back(std::move(color));
        return out;
    }
    if (located->kind == "object") {
        out.push_back(member_property(address, "id", "id", node["id"], false));
        // The shape: its kind, then each of its numbers (`shape/rect/size`, or `shape/circle` itself).
        const auto shape = node["shape"].members();
        if (!shape.empty()) {
            const auto& [kind, value] = shape.front();
            out.push_back({.name = "shape", .type = ValueType::json, .value = node["shape"].dump(), .write = set_request(address, "shape")});
            if (value.is_object()) {
                for (const auto& [key, member] : value.members()) out.push_back(member_property(address, key, std::format("shape/{}/{}", kind, key), member));
            } else {
                out.push_back(member_property(address, kind == "circle" ? "radius" : kind, std::format("shape/{}", kind), value));
            }
        }
        for (const std::string_view key : {"fill", "stroke", "at", "rotation", "scale", "hidden"}) {
            DesignProperty property = member_property(address, key, key, node[key]);
            if (!node[key]) {
                property.optional = true;
                if (key == "stroke") property.type = ValueType::json;
                if (key == "hidden") property.type = ValueType::boolean;
                if (key == "rotation" || key == "scale") property.type = ValueType::number;
            }
            if (key == "at") property.optional = !node[key];
            out.push_back(std::move(property));
        }
        return out;
    }
    // A step: what it does, then each of its own members (its steps are nodes, not properties); a timed one's
    // duration and ease even when it leaves them to its recipe.
    const std::string kind = node["do"].text().value_or("");
    DesignProperty does{.name = "do", .type = ValueType::choice, .value = node["do"].dump(), .values = std::string(step_names), .write = set_request(address, "do")};
    out.push_back(std::move(does));
    for (const auto& [key, value] : node.members()) {
        if (key == "do" || key == "items" || key == "item") continue;
        out.push_back(member_property(address, key, key, value));
    }
    if (!container(kind) && kind != "marker")
        for (const std::string_view key : {"duration", "ease"})
            if (!node[key]) {
                DesignProperty property = member_property(address, key, key, node[key]);
                property.type = key == "duration" ? ValueType::duration : ValueType::ease;
                property.optional = true;
                out.push_back(std::move(property));
            }
    return out;
}

std::expected<agent::DesignTime, std::string> Documents::time(std::string_view at) {
    if (at.empty()) return std::unexpected(std::string("a directory has a time a document: `at` names one (ask `tree`)"));
    const Address split_address = split(at);
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    agent::DesignTime out{.duration = (*studio)->duration().count(), .rate = 60, .markers = {}, .spans = {}};
    for (const ProgramMarker& marker : (*studio)->markers()) out.markers.push_back({.name = std::string(marker.name), .time = marker.time.count()});
    for (const ProgramNodeInfo& node : (*studio)->plan().nodes()) {
        if (node.label.empty() || !node.label.starts_with("/program")) continue;
        const std::string address = address_of(split_address.document, node.label);
        const double start = node.start.count(), end = start + node.duration.count();
        out.spans.push_back({.address = address,
                             .label = address.substr(address.rfind('/') + 1),
                             .start = start,
                             .end = std::isfinite(end) ? end : start,
                             .write = set_request(address, "duration")});
    }
    return out;
}

std::vector<std::string> Documents::formats() const { return {std::string(agent::rgba8)}; }

std::optional<agent::Design::Place> Documents::place_of(const agent::Request& request) const {
    const auto node = request["node"].text();
    if (!node || request.op == "document.insert") return std::nullopt;
    return Place{.address = *node, .property = request["property"].text().value_or("")};
}

std::expected<agent::Picture, std::string> Documents::preview(const agent::PreviewAsk& ask) {
    if (ask.at.empty()) return std::unexpected(std::string("a directory draws a document at a time: `at` names one (ask `tree`)"));
    const Address split_address = split(ask.at);
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    const Document& document = (*studio)->document();
    const auto scale = static_cast<float>(ask.scale);
    const int width = std::max(1, static_cast<int>(std::ceil(document.width * scale))), height = std::max(1, static_cast<int>(std::ceil(document.height * scale)));
    mrender::raster::Surface surface(width, height);
    if (auto drawn = (*studio)->render(seconds(ask.time), surface, {.scale = scale, .objects = false}); !drawn) return std::unexpected(to_text(drawn.error()));
    agent::Picture picture{.format = std::string(agent::rgba8), .width = static_cast<std::uint32_t>(width), .height = static_cast<std::uint32_t>(height), .bytes = {}};
    const auto bytes = surface.bytes();  // over the document's opaque background: the same as straight alpha
    picture.bytes.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return picture;
}

std::expected<Documents::Drawn, std::string> Documents::drawn(std::string_view of, double time) {
    if (of.empty()) return std::unexpected(std::string("a directory draws a document at a time: `of` names one (ask `tree`)"));
    auto studio = held_->studio_of(split(of).document);
    if (!studio) return std::unexpected(studio.error());
    auto list = (*studio)->display(seconds(time));
    if (!list) return std::unexpected(to_text(list.error()));
    const Document& document = (*studio)->document();
    Drawn out{.list = *list, .width = static_cast<float>(document.width), .height = static_cast<float>(document.height),
              .background = mrender::Color{document.background.r, document.background.g, document.background.b, document.background.a}, .world = {}};
    // A world under the plane: drawn on the device of whoever shows it, at the same moment (the document as it is then).
    if (document.world)
        out.world = [held = held_.get(), stem = split(of).document, time](mlibs::rhi::Device& device, mlibs::rhi::Texture colour, mlibs::rhi::Texture depth,
                                                                         std::uint32_t width, std::uint32_t height) -> std::expected<void, std::string> {
            auto shown = held->studio_of(stem);
            if (!shown) return std::unexpected(shown.error());
            if (auto drawn = (*shown)->draw_world(seconds(time), device, colour, depth, width, height); !drawn) return std::unexpected(to_text(drawn.error()));
            return {};
        };
    return out;
}

std::expected<std::vector<std::string>, std::string> Documents::at(std::string_view of, double x, double y, double time) {
    if (of.empty()) return std::unexpected(std::string("a directory draws a document at a time: `of` names one (ask `tree`)"));
    const Address split_address = split(of);
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    const Document& document = (*studio)->document();
    const int width = std::max(1, static_cast<int>(std::ceil(document.width))), height = std::max(1, static_cast<int>(std::ceil(document.height)));
    mrender::raster::Surface surface(width, height);
    if (auto drawn = (*studio)->render(seconds(time), surface, {.scale = 1, .objects = true}); !drawn) return std::unexpected(to_text(drawn.error()));
    const auto object = (*studio)->object_at(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), width);
    if (!object) {
        // The world's node there, and the steps moving it then.
        const auto hit = (*studio)->world_at(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)));
        if (!hit) return std::vector<std::string>{};
        std::vector<std::string> out{std::format("{}/world/{}", split_address.document, hit->node)};
        for (const Governing& governing : (*studio)->at(seconds(time), hit->node)) out.push_back(address_of(split_address.document, governing.where));
        return out;
    }
    const std::string id = document.objects[*object].id;
    std::vector<std::string> out{std::format("{}/objects/{}", split_address.document, id)};
    // Those bearing on it there: the steps that move it at that moment, innermost first.
    for (const Governing& governing : (*studio)->at(seconds(time), id)) out.push_back(address_of(split_address.document, governing.where));
    return out;
}

namespace {
// The pointer an insert's answer names (`said`'s "pointer").
std::string edit_pointer_of(std::string_view said) {
    auto parsed = mlibs::json::Document::parse(said, "said");
    return parsed ? parsed->root()["pointer"].text().value_or("") : std::string();
}
}  // namespace

void Documents::change(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    const auto refuse = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    // Where: `node` (a designed subject's address), or `file` and `pointer`.
    std::string file, pointer;
    const auto node = request["node"].text();
    std::optional<mlibs::json::Document> parsed;
    std::optional<std::string> term_source;  // a term written: the formula's whole LaTeX after it
    if (node) {
        if (held_->directory.empty()) return refuse("`node` names a node of a designed subject: give `file` and `pointer` here");
        const Address split_address = split(*node);
        auto text = held_->text_of(split_address.document);
        if (!text) return answer.fail(openas::error_code::not_found, text.error());
        file = text->first;
        auto document = mlibs::json::Document::parse(text->second, file);
        if (!document) return refuse(std::format("{} does not read: {}", file, document.error().text()));
        const auto located = locate(document->root(), split_address);
        if (!located) return answer.fail(openas::error_code::not_found, located.error());
        pointer = located->pointer;
        // Into a node: a document's objects, a step's steps.
        if (operation == "document.insert") {
            if (located->kind == "objects") pointer = "/objects";
            else if (located->kind == "step" && document->root().at(pointer)["items"].is_array()) pointer += "/items";
            else return refuse(std::format("`{}` takes nothing inside it: insert into `<doc>/objects` or a step with steps", *node));
        }
        if (operation == "document.set") {
            const auto property = request["property"].text();
            if (!property || property->empty()) return refuse("`node` is given with `property`, the name `props` gives");
            if (located->kind == "term") {
                // A term's LaTeX written in place: the formula's source with the term's bytes replaced.
                if (*property != "latex") return refuse("a term's property is `latex` (its own LaTeX)");
                const auto value = request["value"].text();
                if (!value) return refuse("a term's `latex` is a string: the term's own LaTeX (`3`, `\\frac{1}{2}`)");
                auto tree = formula_tree(document->root().at(pointer));
                if (!tree) return refuse(tree.error());
                const auto* term = tree->find(located->term);
                term_source = tree->source.substr(0, term->source_begin) + *value + tree->source.substr(term->source_end);
                pointer += "/shape/formula/latex";
            } else {
                pointer += "/" + *property;
            }
        }
        parsed = std::move(*document);
    } else {
        file = request["file"].text().value_or("");
        pointer = request["pointer"].text().value_or("");
        if (file.empty() || (pointer.empty() && operation != "document.insert"))
            return refuse(std::format("`{}` names where: `node`, or `file` and `pointer`", operation));
        if (operation == "document.insert" && pointer.empty()) return refuse("`document.insert` names the array: `pointer` (/objects, /program/items)");
    }
    const auto path = file_of(file);
    if (!path) return refuse(path.error());
    std::optional<mlibs::trace::Span> stage(std::in_place, "document.read", "hanim.studio");  // where an edit's time goes
    const auto text = read_file(*path);
    if (!text) return answer.fail(openas::error_code::not_found, std::format("cannot read {}: {}", file, text.error()));
    const std::string before = std::string(edit::value_at(*text, pointer).value_or("null"));
    std::expected<std::string, std::string> changed = std::unexpected(std::string());
    std::string said;
    if (operation == "document.set") {
        const auto value = request["value"];
        if (!value) return refuse("`document.set` needs `value` (null: an optional member taken out)");
        const std::string written = term_source ? agent::json_text(*term_source) : value.dump();
        changed = edit::set(*text, pointer, written);
        said = std::format(R"({{"file":{},"pointer":{},"before":{},"value":{}}})", agent::json_text(file), agent::json_text(pointer), before, written);
    } else if (operation == "document.insert") {
        const auto value = request["value"];
        if (!value) return refuse("`document.insert` needs `value`: the object or step");
        std::string inserted = value.dump();
        // An object's id is its own in the document: a taken one gets a number.
        if (pointer == "/objects" && value["id"].text()) {
            auto document = mlibs::json::Document::parse(*text, file);
            const std::string wanted = *value["id"].text();
            std::string id = wanted;
            const auto taken = [&](std::string_view candidate) {
                if (!document) return false;
                for (const auto& object : document->root()["objects"].items())
                    if (object["id"].text() == candidate) return true;
                return false;
            };
            for (int counter = 2; taken(id); ++counter) id = std::format("{}-{}", wanted, counter);
            if (id != wanted) inserted = edit::set(inserted, "/id", agent::json_text(id)).value_or(inserted);
        }
        const auto array = edit::value_at(*text, pointer);
        const std::size_t length = array ? mlibs::json::Document::parse(*array, "array").transform([](const mlibs::json::Document& one) { return one.root().size(); }).value_or(0) : 0;
        const auto index = static_cast<std::size_t>(std::clamp<std::int64_t>(request["index"].integer().value_or(static_cast<std::int64_t>(length)), 0, static_cast<std::int64_t>(length)));
        changed = edit::insert(*text, pointer, index, inserted);
        said = std::format(R"({{"file":{},"pointer":{},"value":{}}})", agent::json_text(file), agent::json_text(std::format("{}/{}", pointer, index)), inserted);
    } else if (operation == "document.remove") {
        changed = edit::remove(*text, pointer);
        said = std::format(R"({{"file":{},"pointer":{},"before":{}}})", agent::json_text(file), agent::json_text(pointer), before);
    } else if (operation == "document.move") {
        std::string to = request["to"].text().value_or("");
        if (const auto into = request["into"].text()) {
            if (!parsed) return refuse("`into` goes with `node`; with `file` and `pointer`, give the array `to`");
            const auto located = locate(parsed->root(), split(*into));
            if (!located) return answer.fail(openas::error_code::not_found, located.error());
            if (located->kind == "objects") to = "/objects";
            else if (located->kind == "step" && parsed->root().at(located->pointer)["items"].is_array()) to = located->pointer + "/items";
            else return refuse(std::format("`{}` takes nothing inside it", *into));
        }
        if (to.empty()) return refuse("`document.move` names where it goes: `into` (a node) or `to` (an array's pointer)");
        const auto index = request["index"].integer();
        if (!index || *index < 0) return refuse("`document.move` needs `index`, 0 or more");
        changed = edit::move(*text, pointer, to, static_cast<std::size_t>(*index));
        said = std::format(R"({{"file":{},"from":{},"to":{},"index":{}}})", agent::json_text(file), agent::json_text(pointer), agent::json_text(to), *index);
    }
    if (!changed) return refuse(changed.error());
    // The whole document is read and opened before anything is written: what is kept always reads.
    stage.emplace("document.check", "hanim.studio");
    auto document = read(*changed);
    if (!document) {
        std::string problems;
        for (const Problem& problem : document.error()) problems += std::format("{}{}: {}", problems.empty() ? "" : "; ", problem.where, problem.text);
        return refuse(std::format("{} would not read: {}", file, problems));
    }
    document->directory = path->parent_path();
    auto opened = Studio::open(*document);
    if (!opened) return refuse(std::format("{} would not open: {}", file, to_text(opened.error())));
    stage.emplace("document.write", "hanim.studio");
    if (*changed != *text) {
        // A file an earlier write could not keep is written first: failing still, this edit waits, saying why.
        if (held_->writes && !held_->directory.empty())
            if (auto settled = held_->writes->settle(held_->directory); !settled) return answer.fail(openas::error_code::failed, settled.error());
        if (held_->writes && !held_->directory.empty() && path->parent_path() == held_->directory) held_->writes->write(*path, *changed);
        else if (auto written = mcpplibs::os::fs::write_atomic(*path, *changed); !written)
            return answer.fail(openas::error_code::failed, std::format("{}: {}", file, written.error().message()));
    }
    stage.reset();
    // The studio opened to check the edit is the one shown next: a document of this directory is not opened twice.
    if (!held_->directory.empty() && path->parent_path() == held_->directory)
        held_->opened[mcpplibs::os::fs::utf8(path->filename())] = {.text = mlibs::hash::fnv1a(*changed), .studio = std::move(*opened)};
    // What changed, by address (H3), and the request that takes it back: the book of changes keeps both.
    const std::string where = node ? *node : stem_of(file);
    const auto in_file = [&](std::string_view at) { return std::format(R"("file":{},"pointer":{})", agent::json_text(file), agent::json_text(at)); };
    const auto parent_of = [](std::string_view at) { return std::string(at.substr(0, at.rfind('/'))); };
    const auto index_of = [](std::string_view at) { return std::string(at.substr(at.rfind('/') + 1)); };
    if (operation == "document.set") {
        answer.changed(where, node ? request["property"].text().value_or("") : pointer, "set", term_source ? agent::json_text(*term_source) : request["value"].dump());
        answer.undo(std::format(R"({{"op":"document.set",{},"value":{}}})", in_file(pointer), before));
    } else if (operation == "document.insert") {
        const std::string at = edit_pointer_of(said);
        answer.changed(where, {}, "insert");
        answer.undo(std::format(R"({{"op":"document.remove",{}}})", in_file(at)));
    } else if (operation == "document.remove") {
        answer.changed(where, {}, "remove");
        answer.undo(std::format(R"({{"op":"document.insert","file":{},"pointer":{},"index":{},"value":{}}})", agent::json_text(file), agent::json_text(parent_of(pointer)),
                                index_of(pointer), before));
    } else if (operation == "document.move") {
        auto moved = mlibs::json::Document::parse(said, "said");
        const std::string to = moved ? moved->root()["to"].text().value_or("") : std::string();
        const std::int64_t index = moved ? moved->root()["index"].integer().value_or(0) : 0;
        answer.changed(where, {}, "move");
        answer.undo(std::format(R"({{"op":"document.move",{},"to":{},"index":{}}})", in_file(std::format("{}/{}", to, index)), agent::json_text(parent_of(pointer)), index_of(pointer)));
    }
    answer.data(said);
    answer.result();
}

}  // namespace hanim::studio
