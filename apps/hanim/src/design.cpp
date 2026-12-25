// hanim.studio's subject `document` as a designed subject (meng.agent.design@1; the plan's H1, H2): a directory's
// animation documents as a tree of nodes, each node's properties typed and written by `document.set`, its
// structure by `document.insert`, `remove` and `move`; each document's time; its picture at a moment and the object
// that drew a pixel. The edits themselves (`change`) splice the text at a JSON pointer (:edit) and read the whole
// document before writing it, for the command line as for an editor.
module hanim.studio;

import mlibs.geom;
import std;
import mlibs.rhi;
import openas;
import meng.agent;
import meng.agent.documents;
import meng.agent.documents.code;
import mlibs.json;
import mlibs.ts;
import mlibs.hash;
import mlibs.trace;
import mlibs.xdef.tool;
import mcpplibs.os;
import mlibs.text.math;
import mlibs.utf8;

namespace hanim::studio {

namespace {

namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
using agent::DesignNode;
using agent::DesignProperty;
using agent::ValueType;

constexpr std::string_view suffix = ".animation.xdef.json";

// A document made in code is named by its module's file and export (`src/shots/walk.ts#walk`; `src/film.ts`, its
// default): slashes and all, the one name its file, its stem and the first part of its nodes' addresses.
bool in_code(std::string_view name) { return name.ends_with(".ts") || name.contains(".ts#"); }

std::string stem_of(std::string_view file) { return std::string(in_code(file) ? file : file.substr(0, file.size() - suffix.size())); }
// An animation a module exports as the JSON a document's file holds; one that is not data, why (which does not read,
// and says so where it is asked for).
std::string document_of(const mlibs::ts::Export& one) {
    std::string text = one.problem.empty() ? one.data.json : one.problem;
    if (one.problem.empty() && text.starts_with("{"))
        if (const auto parsed = mlibs::json::Document::parse(text, one.address); parsed && !parsed->root()["version"])
            text = text == "{}" ? std::string(R"({"version":1})") : R"({"version":1,)" + text.substr(1);
    return text;
}

// What an animation is, told to its project: the node a pointer of one is in, and why one that changed is not read —
// whoever changes it, `code.write` too. A document opened to check it is kept, the one shown next.
void reads(code::Project& project, std::filesystem::path directory, std::shared_ptr<agent::documents::Kept<Studio>> opened) {
    project.reads({.kind = "animation",
                   .subject = "document",
                   .node =
                       [](const mlibs::ts::Export& one, std::string_view pointer) {
                           const auto read = mlibs::json::Document::parse(document_of(one), one.address);
                           if (!read) return agent::Design::Place{.address = one.address, .property = std::string(pointer), .reach = {}};
                           auto [address, property] = node_place(one.address, read->root(), pointer);
                           return agent::Design::Place{.address = std::move(address), .property = std::move(property), .reach = {}};
                       },
                   .refused = [directory = std::move(directory), opened = std::move(opened)](const mlibs::ts::Export& one) -> std::optional<std::string> {
                       const std::string text = document_of(one);
                       if (opened->find(one.address, text)) return std::nullopt;
                       auto document = read(text, extensions());
                       if (!document) {
                           std::string problems;
                           for (const Problem& problem : document.error()) problems += std::format("{}{}: {}", problems.empty() ? "" : "; ", problem.where, problem.text);
                           return problems;
                       }
                       document->directory = directory;
                       auto studio = Studio::open(*document);
                       if (!studio) return std::format("it would not open: {}", to_text(studio.error()));
                       opened->keep(one.address, text, std::move(*studio));
                       return std::nullopt;
                   }});
}

// A node's address, read: its document and what is inside it.
struct Address {
    std::string document;             // the stem
    std::vector<std::string> inside;  // "objects", "<id>"; or "program", "2", "0"
};
Address split(std::string_view address) {
    Address out;
    std::size_t end = std::string_view::npos;  // where the document's name ends
    if (const auto named = address.find(".ts#"); named != std::string_view::npos) end = address.find('/', named);
    else if (const auto bare = address.find(".ts/"); bare != std::string_view::npos) end = bare + 3;
    else if (!address.ends_with(".ts")) end = address.find('/');
    out.document = address.substr(0, end);
    if (end == std::string_view::npos) return out;
    for (const auto part : std::views::split(address.substr(end + 1), '/')) out.inside.emplace_back(part.begin(), part.end());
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
            mlibs::utf8::append(out, code);
        }
    }
    return out;
}
// ── a character in the world: its file's joints, and what it does by them ──

constexpr std::array<std::string_view, 6> character_sections{"joints", "plays", "goes", "turns", "looks", "reaches"};
std::string_view item_kind(std::string_view section) {
    return section == "joints" ? "joint" : section == "plays" ? "play" : section == "goes" ? "go" : section == "turns" ? "turn" : section == "looks" ? "look" : "reach";
}
// What an item of a list is called in its address: a turn by its joint, a look and a reach by their names, a play by its place.
std::string item_name(std::string_view section, mlibs::json::Node item, std::size_t index) {
    if (section == "plays" || section == "goes") return std::to_string(index);
    return item[section == "turns" ? "joint" : "name"].text().value_or("?");
}
// Inside a world's node: `joints`, a joint of its file; a list of what its character does, an item of one.
std::expected<Located, std::string> locate_character(mlibs::json::Node node, const std::string& pointer, std::span<const std::string> inside) {
    const std::string name = node["id"].text().value_or("?");
    if (!node["character"].is_object())
        return std::unexpected(node["mesh"]["gltf"] ? std::format("`{}` has no character: write its property `character` ({{}} is one at rest)", name)
                                                    : std::format("`{}` has no nodes inside it: a glTF file's skeleton has", name));
    const std::string& section = inside[0];
    if (!std::ranges::contains(character_sections, section)) return std::unexpected(std::format("`{}` is no part of a character (joints, plays, goes, turns, looks, reaches)", section));
    const std::string at = std::format("{}/character/{}", pointer, section);
    if (inside.size() == 1) return Located{at, section};
    if (inside.size() > 2) return std::unexpected(std::format("a {} has no nodes inside it", item_kind(section)));
    if (section == "joints") return Located{pointer, "joint", inside[1]};
    const auto items = node["character"][section].items();
    for (std::size_t index = 0; index < items.size(); ++index)
        if (item_name(section, items[index], index) == inside[1]) return Located{std::format("{}/{}", at, index), std::string(item_kind(section))};
    return std::unexpected(std::format("`{}` has no {} `{}`", name, item_kind(section), inside[1]));
}
std::string item_label(std::string_view section, mlibs::json::Node item) {
    const auto text = [&](std::string_view key) { return item[key].text().value_or(item[key] ? item[key].dump() : "?"); };
    if (section == "plays") return std::format("{} from {} s", text("clip"), item["start"].number().value_or(0));
    if (section == "goes") return std::format("to {} from {} s", text("to"), item["start"].number().value_or(0));
    if (section == "turns") return std::format("{} · {} {}", text("joint"), item["keys"].size(), item["keys"].size() == 1 ? "key" : "keys");
    if (section == "looks") return std::format("{}: {} looks at {}", text("name"), text("joint"), text("at"));
    return std::format("{}: {} reaches for {}", text("name"), text("joint"), text("to"));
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
        const auto nodes = root["world"]["nodes"].items();
        for (std::size_t index = 0; index < nodes.size(); ++index) {
            if (nodes[index]["id"].text() != inside[1]) continue;
            const std::string pointer = std::format("/world/nodes/{}", index);
            return inside.size() == 2 ? Located{pointer, "node"} : locate_character(nodes[index], pointer, std::span(inside).subspan(2));
        }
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

// What applies where a document leaves out a member of an object, or of a world's node: the reader's own default, as JSON
// ("": there is none, or it is another for each, as what fills a shape is).
std::string fallback_of(std::string_view key, bool in_world) {
    static const hanim::document::ObjectSpec object{};
    static const hanim::document::NodeSpec node{};
    if (key == "hidden") return object.hidden ? "true" : "false";
    if (key == "at") return in_world ? std::format("[{},{},{}]", node.at.x, node.at.y, node.at.z) : std::format("[{},{}]", object.at.x, object.at.y);
    if (key == "scale") return std::format("{}", in_world ? node.scale.x : object.scale.x);
    if (key == "rotation") return in_world ? std::string("[0,0,0,1]") : std::format("{}", object.rotation * 180 / std::numbers::pi);
    if (key == "roughness") return std::format("{}", node.roughness);
    if (key == "metallic") return std::format("{}", node.metallic);
    return {};
}

constexpr std::string_view step_names =
    "sequence parallel stagger wait loop marker move_to move_by rotate_to rotate_by scale_to scale_by fill_to fade_to morph drop pulse shake wobble "
    "fade_in rise_in sink_in slide_in settle_in pop_in zoom_in spin_in unfold_in write_in drop_in fade_out rise_out sink_out slide_out settle_out "
    "pop_out zoom_out spin_out fold_out unwrite bounce flash heartbeat rubber_band swing tada nudge bob breathe spin sway orbit blink arc_to swap reorder turn "
    "place_to turn_to turn_through scale3_to color3_to camera_to camera_orbit camera_dolly camera_through camera_hand focus_to place_through";

bool container(std::string_view kind) { return kind == "sequence" || kind == "parallel" || kind == "stagger" || kind == "loop"; }

}  // namespace

struct Documents::Held {
    std::filesystem::path directory;  // empty: not designed
    std::function<mlibs::rhi::Device*()> device;  // draw_on's (empty: the CPU)
    mlibs::rhi::Drawers drawers;                  // render_on's
    // When a document last changed: a picture asked within a moment of it is a sharp one (Studio::Drawing).
    static double steady() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }  // seconds
    std::function<double()> now = steady;
    std::optional<double> changed;
    void touch() { changed = now(); }
    [[nodiscard]] bool changing() const { return changed && now() - *changed < 0.3; }
    // When each document was first read: a window's first picture of it is a sharp one, at once (by address).
    std::map<std::string, double, std::less<>> first_read;
    [[nodiscard]] bool just_read(std::string_view stem) const {
        const auto found = first_read.find(stem);
        return found != first_read.end() && now() - found->second < 0.3;
    }
    agent::documents::Moves shown;  // the moments the documents are shown at
    // The project's code (D-425), its owner's: evaluated, changed and written there, shared with what else reads it —
    // and where edits are written off the caller's thread, the files' too (before `sources`: it outlives them).
    std::shared_ptr<code::Project> project = std::make_shared<code::Project>(std::filesystem::path(), std::vector<mlibs::ts::NamedModule>());
    agent::documents::Replaced replaced;  // the texts its changes of files were made of
    std::optional<DocumentSources> sources;
    // Another state of the documents (`version`): their texts by file name, read in place of the directory's.
    std::optional<std::map<std::string, std::string>> fixed;
    std::shared_ptr<agent::documents::Kept<Studio>> opened = std::make_shared<agent::documents::Kept<Studio>>();  // by file name
    // A document's JSON, parsed once while its text is the same (a tree of every document reads each a few times).
    agent::documents::Kept<mlibs::json::Document> parsed;  // by file name
    agent::documents::FileHashes hashes;                   // of the files the documents name
    agent::documents::Kept<agent::Design::Extent> sizes;   // each document's stage, by file name
    // How large a document's picture is, as its text says it: nothing of it is prepared (none: no such document, or one
    // that does not read).
    [[nodiscard]] std::optional<agent::Design::Extent> size_of(std::string_view stem) {
        if (const Read* const same = read_of(stem))
            if (const auto* const kept = sizes.of(stem, same->text)) return *kept;
        const auto text = text_of(stem);
        if (!text) return std::nullopt;
        if (!fixed && in_code(stem)) read_.insert_or_assign(std::string(stem), Read{.project = project->revision(), .text = agent::documents::text_hash(text->second)});
        if (const auto* kept = sizes.find(text->first, text->second)) return *kept;
        const auto document = read(text->second, extensions());
        if (!document) return std::nullopt;
        return sizes.keep(text->first, text->second, {std::ceil(document->width), std::ceil(document->height)});
    }
    [[nodiscard]] std::expected<const mlibs::json::Document*, std::string> parsed_of(const std::string& file, const std::string& text) {
        if (const auto* kept = parsed.find(file, text)) return kept;
        auto document = mlibs::json::Document::parse(text, file);
        if (!document) {
            parsed.drop(file);
            return std::unexpected(std::format("{} does not read: {}", file, document.error().text()));
        }
        return &parsed.keep(file, text, std::move(*document));
    }

    // What the project's code gives, a document by its address: the animations its modules export, as of what the
    // project holds (none: the directory is no project with content made in code, or a state of its documents is given).
    std::map<std::string, std::string> coded_;
    std::uint64_t coded_at_ = 0;
    [[nodiscard]] const code::Project::Now* code() { return fixed ? nullptr : project->now(); }
    [[nodiscard]] static std::map<std::string, std::string> documents_of(const mlibs::ts::Contents& contents) {
        std::map<std::string, std::string> out;
        for (const auto& one : contents.exports)
            if (one.data.kind == "animation") out.emplace(one.address, document_of(one));
        return out;
    }
    [[nodiscard]] const std::map<std::string, std::string>& coded() { return coded(code()); }
    [[nodiscard]] const std::map<std::string, std::string>& coded(const code::Project::Now* in) {  // `in`: `code()`, just read
        if (!in) coded_.clear(), coded_at_ = 0;
        else if (std::exchange(coded_at_, project->revision()) != project->revision()) coded_ = documents_of(in->contents);
        return coded_;
    }

    [[nodiscard]] std::map<std::string, std::string> texts() {
        if (fixed) return *fixed;
        auto out = sources ? sources->texts() : std::map<std::string, std::string>{};
        const auto& made = coded();
        out.insert(made.begin(), made.end());
        return out;
    }
    // A document's text by its stem: its file alone read (a tree of every document asks once a node).
    [[nodiscard]] std::expected<std::pair<std::string, std::string>, std::string> text_of(std::string_view stem) {
        const std::string file = in_code(stem) ? std::string(stem) : std::format("{}{}", stem, suffix);
        std::optional<std::string> text;
        if (const auto* in = stem == "mcpp.toml" ? code() : nullptr; in && !in->problem.empty()) return std::unexpected(in->problem);  // the project's code, not read
        if (fixed) {
            if (const auto found = fixed->find(file); found != fixed->end()) text = found->second;
        } else if (in_code(stem)) {
            const auto* in = code();
            if (!in) return std::unexpected(std::format("no document `{}` here: a design of its project's directory holds it", stem));
            const auto& documents = coded(in);
            if (const auto found = documents.find(file); found != documents.end()) text = found->second;
            else if (!in->problem.empty()) return std::unexpected(std::format("`{}` is not read: {}", stem, in->problem));
        } else if (directory.empty()) {
            // A command run alone keeps no directory: a document is the file of its name beside whoever asks.
            if (auto read = mcpplibs::os::fs::read(mcpplibs::os::fs::from_utf8(file))) text = std::move(*read);
            else return std::unexpected(std::format("no document `{}` here: {} is not in the directory this runs in", stem, file));
        } else if (sources) {
            text = sources->text(file);
        }
        if (!text) return std::unexpected(std::format("no document `{}` here (ask `tree`)", stem));
        return std::pair{file, std::move(*text)};
    }
    // The character an address is in, as its document has it at the start.
    [[nodiscard]] std::expected<Studio::CharacterState, std::string> character_of(const Address& address, double time = 0) {
        auto studio = studio_of(address.document);
        if (!studio) return std::unexpected(studio.error());
        auto all = (*studio)->characters(seconds(time));
        if (!all) return std::unexpected(to_text(all.error()));
        const auto found = address.inside.size() < 2 ? all->end() : std::ranges::find(*all, address.inside[1], &Studio::CharacterState::node);
        if (found == all->end()) return std::unexpected(std::format("`{}` has no character there: name a world's node that has one (`<doc>/world/<node>`)", address.document));
        return std::move(*found);
    }
    // A document made in code, by its address: its text's hash as of the project's state it was read at. While the project
    // stays, what was made of it is found by that alone, its text neither copied nor compared.
    struct Read {
        std::uint64_t project = 0, text = 0;
    };
    std::map<std::string, Read, std::less<>> read_;
    [[nodiscard]] const Read* read_of(std::string_view stem) {
        if (fixed || !in_code(stem) || !code()) return nullptr;
        const auto found = read_.find(stem);
        return found != read_.end() && found->second.project == project->revision() ? &found->second : nullptr;
    }
    // The boxes of a document's objects at a moment, the last asked for: another view of it, or the same one come back,
    // asks for them again.
    struct Boxes {
        std::uint64_t project = 0;
        double time = 0;
        std::vector<agent::DesignBox> boxes;
    };
    std::map<std::string, Boxes, std::less<>> boxes_;

    // The document of a stem, opened (kept while its text is the same).
    [[nodiscard]] std::expected<Studio*, std::string> studio_of(std::string_view stem) {
        if (const Read* const same = read_of(stem))
            if (Studio* const kept = opened->of(stem, same->text)) return kept;
        auto text = text_of(stem);
        if (!text) return std::unexpected(text.error());
        if (!fixed && in_code(stem)) read_.insert_or_assign(std::string(stem), Read{.project = project->revision(), .text = agent::documents::text_hash(text->second)});
        if (Studio* kept = opened->find(text->first, text->second)) return kept;
        auto studio = Studio::open(text->second, directory);
        if (!studio) return std::unexpected(std::format("{}: {}", text->first, to_text(studio.error())));
        if (!opened->has(text->first)) first_read.insert_or_assign(std::string(stem), now());
        else touch();  // changed outside: its file, a module
        return &opened->keep(text->first, text->second, std::move(*studio));
    }

    // The design's sources: the directory's documents, and where it is a project's, the modules its content is made
    // from, each once by its path from the project's root (`src/shots/home.ts`, `src/stage.ts`).
    struct Designed final : agent::Sources {
        explicit Designed(Held& of) : held(of) {}
        Held& held;

        [[nodiscard]] static bool document(std::string_view path) { return path.ends_with(suffix) && !path.contains('/') && !path.contains('\\'); }
        // The project with these modules in place of its own: it evaluates, and every document it changes opens.
        [[nodiscard]] std::expected<mlibs::ts::Contents, std::string> checked(const std::map<std::string, std::string>& given) const {
            auto files = files_of(given);
            if (!files) return std::unexpected(files.error());
            return held.project->with(*files);
        }
        // Modules by their paths, as their files.
        [[nodiscard]] std::expected<std::map<std::filesystem::path, std::optional<std::string>>, std::string> files_of(const std::map<std::string, std::string>& given) const {
            std::map<std::filesystem::path, std::optional<std::string>> out;
            for (const auto& [path, text] : given) {
                const auto file = held.project->module_file(path);
                if (!file) return std::unexpected(std::format("{} is no source of this design: an animation document of this directory, or a module of its project", path));
                out.emplace(*file, text);
            }
            return out;
        }

        [[nodiscard]] std::map<std::string, std::string> texts() override {
            auto out = held.sources->texts();
            out.merge(held.project->modules());
            return out;
        }
        // The documents and the modules that differ written, once all of it reads; a module no longer reached is left
        // where it is (it is no source of the design then).
        std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override {
            std::map<std::string, std::string> documents, given;
            for (const auto& [path, text] : texts) (document(path) ? documents : given).emplace(path, text);
            const auto* in = held.code();
            if (given.empty() || !in) {
                if (!given.empty()) documents.merge(given);  // refused there, by its name
                auto out = held.sources->apply(documents, reason);
                if (out) held.touch();
                return out;
            }
            const auto now = held.project->modules();
            std::map<std::string, std::string> differ;
            for (const auto& [path, text] : given)
                if (const auto was = now.find(path); was == now.end() || was->second != text) differ.emplace(path, text);
            std::optional<mlibs::ts::Contents> read;
            if (!differ.empty()) {
                auto one = checked(differ);
                if (!one) return std::unexpected(one.error());
                read = std::move(*one);
            }
            auto said = held.sources->apply(documents, reason);
            if (!said) return said;
            if (read) {
                const auto files = files_of(differ);
                if (!files) return std::unexpected(files.error());
                if (auto kept = held.project->keep(*files, std::move(*read)); !kept) return std::unexpected(kept.error());
            }
            held.touch();
            const auto answered = mlibs::json::Document::parse(*said, "apply");
            std::string changed, removed;
            const auto add = [](std::string& list, std::string_view name) { list += std::format("{}{}", list.empty() ? "" : ",", agent::json_text(name)); };
            if (answered) {
                for (const auto& one : answered->root()["changed"].items()) add(changed, one.text().value_or(""));
                for (const auto& one : answered->root()["removed"].items()) add(removed, one.text().value_or(""));
            }
            for (const auto& [path, text] : differ) add(changed, path);
            return std::format(R"({{"changed":[{}],"removed":[{}]}})", changed, removed);
        }
        [[nodiscard]] std::string state() override {
            std::string documents = held.sources->state();
            if (!held.code()) return documents;
            mlibs::hash::Fnv1a hash;
            hash.str(documents);
            for (const auto& [address, text] : held.coded()) hash.str(address).str(text);
            return std::format("{:016x}", hash.value());
        }
        [[nodiscard]] std::map<std::string, std::string> files() override {
            auto documents = held.sources->texts();
            const auto& made = held.coded();
            documents.insert(made.begin(), made.end());
            return held.sources->files_named(documents);
        }
        [[nodiscard]] std::expected<std::string, std::string> file_bytes(std::string_view name) override {
            if (!files().contains(std::string(name))) return std::unexpected(std::format("no document names a file `{}`", name));
            auto bytes = mcpplibs::os::fs::read(held.directory / mcpplibs::os::fs::from_utf8(name));
            if (!bytes) return std::unexpected(std::format("`{}`: {}", name, bytes.error().message()));
            return std::string(std::move(*bytes));
        }
        std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) override { return held.sources->bring_file(name, bytes); }
        // The documents merged as documents are made, the modules by their lines; merged modules evaluate or it is refused.
        [[nodiscard]] std::optional<std::expected<agent::Merged, std::string>> merge(const std::map<std::string, std::string>& base,
                                                                                    const std::map<std::string, std::string>& ours,
                                                                                    const std::map<std::string, std::string>& theirs) override {
            const auto part = [](const std::map<std::string, std::string>& texts, bool documents) {
                std::map<std::string, std::string> out;
                for (const auto& [path, text] : texts)
                    if (document(path) == documents) out.emplace(path, text);
                return out;
            };
            auto documents = held.sources->merge(part(base, true), part(ours, true), part(theirs, true));
            const auto base_modules = part(base, false), our_modules = part(ours, false), their_modules = part(theirs, false);
            if (base_modules.empty() && our_modules.empty() && their_modules.empty()) return documents;
            if (documents && !*documents) return documents;
            agent::Merged out = documents ? std::move(**documents) : agent::merge_lines(part(base, true), part(ours, true), part(theirs, true));
            auto lines = agent::merge_lines(base_modules, our_modules, their_modules);
            if (held.code() && lines.conflicts.empty() && lines.texts != our_modules)
                if (auto read = checked(lines.texts); !read) return std::unexpected(std::format("the merged modules do not read: {}", read.error()));
            out.texts.merge(lines.texts);
            std::ranges::move(lines.conflicts, std::back_inserter(out.conflicts));
            return out;
        }
    };
    std::unique_ptr<Designed> designed;
};

Documents::Documents() : held_(std::make_unique<Held>()) {}
Documents::Documents(std::filesystem::path directory, std::vector<mlibs::ts::NamedModule> modules, code::Projects* projects) : held_(std::make_unique<Held>()) {
    modules.push_back({"hanim", std::string(hanim::document::typescript())});
    held_->directory = directory.empty() ? std::filesystem::path() : agent::documents::directory_of(std::move(directory));
    held_->project = projects ? projects->of(held_->directory, modules) : std::make_shared<code::Project>(held_->directory, std::move(modules));
    reads(*held_->project, held_->directory, held_->opened);
    held_->sources.emplace(held_->directory, held_->project->writes());
    held_->designed = std::make_unique<Held::Designed>(*held_);
}
Documents::~Documents() = default;

void Documents::clock(std::function<double()> now) {
    held_->now = now ? std::move(now) : std::function<double()>(Held::steady);
    held_->changed.reset(), held_->shown.clear(), held_->first_read.clear();  // another clock's moments
}
void Documents::draw_on(std::function<mlibs::rhi::Device*()> device) { held_->device = std::move(device); }
void Documents::render_on(mlibs::rhi::Drawers drawers) { held_->drawers = std::move(drawers); }
std::expected<mlibs::rhi::Drawer, std::string> Documents::drawer(std::string_view asked) const {
    if (held_->drawers) return held_->drawers(asked);
    mlibs::rhi::Device* const here = asked != "cpu" && held_->device ? held_->device() : nullptr;
    if (!here || (asked != "auto" && asked != "gpu")) return mlibs::rhi::without_device(asked, "this program gives none");
    return mlibs::rhi::Drawer{.device = std::make_unique<mlibs::rhi::SharedDevice>(*here), .name = here->caps().device, .why = {}};
}

void Documents::write_behind(bool on) {
    if (held_->directory.empty() || on == static_cast<bool>(held_->project->writes())) return;
    held_->sources.reset();  // (it writes where the project does)
    held_->project->write_behind(on);
    held_->sources.emplace(held_->directory, held_->project->writes());
}

agent::documents::Writes::Waiting Documents::waiting() const {
    const auto* writes = held_->project->writes();
    return writes ? writes->waiting() : agent::documents::Writes::Waiting{};
}

void Documents::flush() {
    if (auto* writes = held_->project->writes()) writes->flush();
}

std::expected<std::string, std::string> Documents::read_file(const std::filesystem::path& file) const {
    return agent::documents::read_through(held_->project->writes(), file);
}

std::uint64_t Documents::state_hash() const {
    if (held_->directory.empty()) return 0;  // it keeps nothing between requests
    mlibs::hash::Fnv1a hash;
    for (const auto& [file, text] : held_->texts()) hash.str(file).str(text);
    if (held_->designed)
        for (const auto& [file, text] : held_->project->modules()) hash.str(file).str(text);
    return hash.value();
}

agent::Design* Documents::design() noexcept { return held_->directory.empty() ? nullptr : this; }
agent::Facets Documents::facets() const noexcept {
    if (held_->directory.empty()) return {};
    return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .time = true, .space = true, .diff = true, .assets = true,
            .world = true};
}
agent::Sources* Documents::sources() noexcept { return held_->designed.get(); }

// What the documents name beside them: each world node's glTF file, once by its name, with its content's hash (where it
// reads) and every node naming it.
std::expected<std::vector<agent::DesignAsset>, std::string> Documents::assets() {
    std::vector<agent::DesignAsset> out;
    for (const auto& [file, text] : held_->texts()) {
        auto parsed = held_->parsed_of(file, text);
        if (!parsed) continue;
        const std::string stem = stem_of(file);
        const auto name = [&](const std::string& named, std::string_view kind, std::string by) {
            auto asset = std::ranges::find(out, named, &agent::DesignAsset::id);
            if (asset == out.end()) {
                agent::DesignAsset made{.id = named, .kind = std::string(kind), .label = named, .hash = {}, .origin = "a file beside the documents", .license = {}, .uses = {}, .used_by = {}};
                if (!named.contains("..") && !held_->directory.empty())
                    if (auto hash = held_->hashes.of(held_->directory / mcpplibs::os::fs::from_utf8(named))) made.hash = std::move(*hash);
                out.push_back(std::move(made));
                asset = out.end() - 1;
            }
            asset->used_by.push_back(std::move(by));
        };
        // A document's files, those of the animations its pictures show among them.
        const auto look = [&](this const auto& self, const auto& document, const std::string& at) -> void {
            for (const auto& node : document["world"]["nodes"].items())
                if (const auto named = node["mesh"]["gltf"].text()) name(std::string(*named), "scene", std::format("{}/world/{}", at, node["id"].text().value_or("")));
            for (const auto& object : document["objects"].items()) {
                const auto picture = object["shape"]["picture"];
                const std::string by = std::format("{}/objects/{}", at, object["id"].text().value_or(""));
                if (const auto named = picture["file"].text()) name(std::string(*named), "image", by);
                // Written as data, as a snapshot (`$format`), or as `animation({…})` gives it in a module (`value`).
                const auto inner = picture["animation"];
                if (inner.is_object()) self(inner["value"].is_object() ? inner["value"] : inner["animation"].is_object() ? inner["animation"] : inner, by);
            }
        };
        look((*parsed)->root(), stem);
    }
    return out;
}

// The documents as other texts make them: each given read and opened first (a problem refused with its file), the
// others as they are now; the directory's files beside them (a glTF) the same.
std::expected<std::unique_ptr<agent::Design>, std::string> Documents::version(const std::map<std::string, std::string>& texts) {
    if (held_->directory.empty()) return std::unexpected(std::string("a version is of a directory's documents"));
    std::map<std::string, std::string> state = held_->texts();
    std::map<std::string, std::string> modules;
    for (const auto& [path, text] : texts) {
        if (!Held::Designed::document(path)) {
            modules.emplace(path, text);
            continue;
        }
        auto document = read(text, extensions());
        if (!document) return std::unexpected(std::format("{}: {}", path, to_text(document.error())));
        state.insert_or_assign(path, text);
    }
    if (!modules.empty()) {
        if (!held_->code()) return std::unexpected(std::format("{} is no animation document of this directory (<name>{})", modules.begin()->first, suffix));
        auto contents = held_->designed->checked(modules);
        if (!contents) return std::unexpected(contents.error());
        std::erase_if(state, [](const auto& one) { return in_code(one.first); });
        for (auto& [address, text] : Held::documents_of(*contents)) state.insert_or_assign(address, std::move(text));
    }
    auto out = std::make_unique<Documents>();
    out->held_->directory = held_->directory;
    out->held_->fixed = std::move(state);
    return std::unique_ptr<agent::Design>(std::move(out));
}

const std::filesystem::path& Documents::directory() const noexcept { return held_->directory; }

std::expected<std::filesystem::path, std::string> Documents::file_of(std::string_view file) const {
    if (file.empty()) return std::unexpected(std::string("no `file` given"));
    if (held_->directory.empty()) return mcpplibs::os::fs::from_utf8(file);
    if (!file.ends_with(suffix) || file.contains('/') || file.contains('\\') || file.starts_with('.'))
        return std::unexpected(std::format("`{}` is no document of this directory: a <name>{} there", file, suffix));
    return held_->sources ? held_->sources->file(file) : held_->directory / mcpplibs::os::fs::from_utf8(file);
}

std::expected<std::vector<DesignNode>, std::string> Documents::children(std::string_view address) {
    std::vector<DesignNode> out;
    if (address.empty()) {
        const auto& texts = held_->texts();
        std::map<std::string, int, std::less<>> called;
        for (const auto& [file, text] : texts) ++called[agent::documents::called(stem_of(file))];
        for (const auto& [file, text] : texts) {
            const auto parsed = held_->parsed_of(file, text);
            // By its name where it is the only one called so, else by its address.
            std::string label = agent::documents::called(stem_of(file));
            if (called[label] > 1) label = stem_of(file);
            if (parsed) {
                const auto size = (*parsed)->root()["size"].items();
                if (size.size() == 2) label += std::format(" ({}×{})", fixed(size[0].number().value_or(0)), fixed(size[1].number().value_or(0)));
            } else {
                label += " (does not read)";
            }
            const std::size_t inner = parsed ? ((*parsed)->root()["world"].is_object() ? 3u : 2u) : 0u;
            out.push_back({.address = stem_of(file), .kind = "document", .label = std::move(label), .children = inner});
        }
        if (const auto* in = held_->code(); in && !in->problem.empty())
            out.push_back({.address = "mcpp.toml", .kind = "document", .label = std::format("content made in code is not read: {}", in->problem), .children = 0});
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
                           .label = std::format("{} ({})", node["id"].text().value_or("?"), mesh.empty() ? std::string("?") : mesh.front().first),
                           .children = node["character"].is_object() ? character_sections.size() : 0});
        }
    } else if (located->kind == "node" && root.at(located->pointer)["character"].is_object()) {
        const auto joints = held_->character_of(split_address);
        for (const std::string_view section : character_sections) {
            const std::size_t inner = section == "joints" ? (joints ? joints->joints.size() : 0) : root.at(located->pointer)["character"][section].size();
            out.push_back({.address = std::format("{}/{}", base, section), .kind = std::string(section), .label = std::string(section), .children = inner});
        }
    } else if (located->kind == "joints") {
        const auto character = held_->character_of(split_address);
        if (!character) return std::unexpected(character.error());
        for (const auto& joint : character->joints)
            out.push_back({.address = std::format("{}/{}", base, joint.name), .kind = "joint", .label = joint.parent.empty() ? joint.name : std::format("{} ← {}", joint.name, joint.parent), .children = 0});
    } else if (std::ranges::contains(character_sections, located->kind)) {
        const auto items = root.at(located->pointer).items();
        for (std::size_t index = 0; index < items.size(); ++index)
            out.push_back({.address = std::format("{}/{}", base, item_name(located->kind, items[index], index)), .kind = std::string(item_kind(located->kind)), .label = item_label(located->kind, items[index]), .children = 0});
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
    // A copy is an insert of what is at `$address` (`from`).
    constexpr const char* copy = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"from":{"$address":{}}})";
    return {
        {.kind = "document", .summary = "an animation document: its stage, its objects, its program"},
        {.kind = "objects", .summary = "a document's objects, drawn in their order",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"id":"shape","shape":{"circle":24},"fill":"#8899aa","at":[120,120]}})"},
        {.kind = "object", .summary = "a shape with a fill or a stroke, where it stands",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
        {.kind = "world", .summary = "a document's 3D stage behind its plane: the camera, the sun and the nodes",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"id":"node","mesh":{"box":[1,1,1]},"color":"#8899aa","at":[0,0,0]}})"},
        {.kind = "node", .summary = "a node of the world: a mesh (made by code, or a glTF file's), its colour and its place, rotation (a quaternion) and scale",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
        {.kind = "joints", .summary = "the joints of a character's skeleton, parents first, as its file has them"},
        {.kind = "joint", .summary = "a joint: turned beyond what plays by `document.key`"},
        {.kind = "plays", .summary = "the clips a character plays, one after another",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"clip":"walk","start":0}})"},
        {.kind = "play", .summary = "a clip of the file from its start on, gone over to in `fade` seconds",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
        {.kind = "goes", .summary = "where a character goes, on which gaits (`gaits`: clips that walk, jog, run)",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"to":[0,2],"start":0}})"},
        {.kind = "go", .summary = "from its start on, to a place of the ground [x, z] on a gait; its feet stay where they are put",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
        {.kind = "turns", .summary = "the joints a character turns beyond what plays, each by its keys",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"joint":"head","keys":[{"time":0,"to":[0,0,0,1]}]}})"},
        {.kind = "turn", .summary = "a joint's keys: how it is turned at each time, eased from one to the next",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})"},
        {.kind = "looks", .summary = "what a character looks at",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"name":"look","joint":"head","at":[0,1.6,2]}})"},
        {.kind = "look", .summary = "a joint turned to look at a node or a place, the ones above it sharing the turn",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
        {.kind = "reaches", .summary = "what a character's limbs reach for",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"name":"reach","joint":"hand_r","to":[0,1,0.5]}})"},
        {.kind = "reach", .summary = "a joint brought to a node or a place by the joints above it",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
        {.kind = "term", .summary = "a term of a formula, by its address in the formula's tree (`0.sup`): its LaTeX written in place"},
        {.kind = "axes", .summary = "a graph's axes (or number plane): its ranges, its size, its grid"},
        {.kind = "function", .summary = "a function a graph draws: y of x, its colour"},
        {.kind = "step", .summary = "a step of the program: a recipe or a move, or steps composed in a sequence, a parallel, a stagger or a loop",
         .insert = R"({"op":"document.insert","node":{"$parent":{}},"index":{"$index":{}},"value":{"do":"wait","duration":0.5}})",
         .remove = R"({"op":"document.remove","node":{"$address":{}}})",
         .move = R"({"op":"document.move","node":{"$address":{}},"into":{"$parent":{}},"index":{"$index":{}}})",
         .duplicate = copy},
    };
}

// A document made in code: a property whose value its module computes has no write, and says where.
std::expected<std::vector<DesignProperty>, std::string> Documents::properties(std::string_view address) {
    auto out = written_properties(address);
    const Address split_address = split(address);
    if (!out || !in_code(split_address.document)) return out;
    const auto* in = held_->code();
    auto text = held_->text_of(split_address.document);
    if (!in || !text) return out;
    const auto parsed = held_->parsed_of(text->first, text->second);
    if (!parsed) return out;
    const auto located = locate((*parsed)->root(), split_address);
    if (!located) return out;
    mlibs::xdef::Places places(in->made, in->contents, held_->project->unwritten());
    for (DesignProperty& property : *out) {
        if (property.write.empty()) continue;
        const auto request = mlibs::json::Document::parse(property.write, "write");
        if (!request) continue;
        const std::string name = request->root()["property"].text().value_or("");
        const std::string pointer = located->kind == "term" ? located->pointer + "/shape/formula/latex" : located->pointer + "/" + name;
        if (auto where = places.computed(split_address.document, pointer)) {
            property.computed = std::move(*where);
            property.write.clear();
        }
    }
    return out;
}

std::expected<std::vector<DesignProperty>, std::string> Documents::written_properties(std::string_view address) {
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
            if (value && value.is_object() && key != "light") {  // a camera that follows a node
                out.push_back({.name = std::string(key), .type = ValueType::json, .value = value.dump(), .write = set_request(address, property)});
                continue;
            }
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
        if (node["mesh"]["gltf"])
            out.push_back({.name = "character", .type = ValueType::json, .value = node["character"] ? node["character"].dump() : std::string("null"), .optional = !node["character"], .write = set_request(address, "character")});
        for (const std::string_view key : {"color", "roughness", "metallic", "at", "scale"}) {
            if (key == "at" && node[key].is_object()) {
                out.push_back({.name = "at", .type = ValueType::json, .value = node[key].dump(), .write = set_request(address, "at")});
                continue;
            }
            DesignProperty one = member_property(address, key, key, node[key]);
            if (key == "at" || key == "scale") one.unit = "";
            if (key == "roughness" || key == "metallic") one.minimum = 0.0, one.maximum = 1.0;
            if (!node[key]) {
                one.optional = true, one.fallback = fallback_of(key, true);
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
        // Absent, it is null (its default, no turn, applies), as an optional property's value is.
        out.push_back({.name = "rotation", .type = ValueType::rotation, .value = node["rotation"] ? quaternion : std::string("null"), .optional = !node["rotation"],
                       .write = set_request(address, "rotation"), .computed = {}, .fallback = node["rotation"] ? std::string() : fallback_of("rotation", true)});
        return out;
    }
    if (std::ranges::contains(character_sections, located->kind)) return out;
    if (std::ranges::contains(std::array<std::string_view, 5>{"joint", "play", "turn", "look", "reach"}, located->kind)) {
        const auto character = held_->character_of(split_address);
        if (!character) return std::unexpected(character.error());
        const auto names = [](const auto& items) {
            std::string all;
            for (const auto& item : items) all += (all.empty() ? "" : " ") + item.name;
            return all;
        };
        if (located->kind == "joint") {
            const auto joint = std::ranges::find(character->joints, located->term, &Studio::CharacterState::Joint::name);
            if (joint == character->joints.end()) return std::unexpected(std::format("the skeleton has no joint `{}` (ask `tree`)", located->term));
            out.push_back({.name = "name", .type = ValueType::text, .value = agent::json_text(joint->name)});
            out.push_back({.name = "parent", .type = ValueType::text, .value = agent::json_text(joint->parent)});
            return out;
        }
        // Each member there may be, its type said when it is left out.
        const auto add = [&](std::string_view key, ValueType type, std::string values = {}, std::string unit = {}, bool optional = true) -> DesignProperty& {
            DesignProperty one = member_property(address, key, key, node[key]);
            one.type = type, one.values = std::move(values), one.unit = std::move(unit), one.optional = optional;
            return out.emplace_back(std::move(one));
        };
        const auto goal = [&](std::string_view key) {
            const bool node_named = node[key].is_string();
            add(key, node_named ? ValueType::reference : ValueType::vector, node_named ? "node" : "", "", false);
        };
        const auto constraint = [&] {
            add("name", ValueType::text, {}, {}, false);
            add("joint", ValueType::choice, names(character->joints), {}, false);
            DesignProperty& joints = add("joints", ValueType::integer);
            joints.minimum = 1.0, joints.maximum = 31.0;
            DesignProperty& mix = add("mix", ValueType::number);
            mix.minimum = 0.0, mix.maximum = 1.0;
            for (const std::string_view key : {"start", "until", "fade"}) add(key, ValueType::duration, {}, "s").minimum = 0.0;
        };
        if (located->kind == "play") {
            add("clip", ValueType::choice, names(character->clips), {}, false);
            add("start", ValueType::duration, {}, "s").minimum = 0.0;
            add("speed", ValueType::number);
            add("loop", ValueType::boolean);
            add("fade", ValueType::duration, {}, "s").minimum = 0.0;
        } else if (located->kind == "turn") {
            add("joint", ValueType::choice, names(character->joints), {}, false);
            add("keys", ValueType::json, {}, {}, false);
        } else if (located->kind == "look") {
            constraint(), goal("at");
            DesignProperty& most = add("most", ValueType::number, {}, "deg");
            most.minimum = 0.0, most.maximum = 180.0;
            add("facing", ValueType::vector);
        } else {
            constraint(), goal("to");
            add("pole", ValueType::vector);
        }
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
                DesignProperty one = member_property(address, kind == "circle" ? "radius" : kind, std::format("shape/{}", kind), value);
                if (kind == "path") one.type = ValueType::path;  // SVG path data: what a vector editor edits (ED9)
                out.push_back(std::move(one));
            }
        }
        for (const std::string_view key : {"fill", "stroke", "at", "rotation", "scale", "hidden"}) {
            DesignProperty property = member_property(address, key, key, node[key]);
            if (!node[key]) {
                property.optional = true, property.fallback = fallback_of(key, false);
                if (key == "stroke") property.type = ValueType::json;
                if (key == "at") property.type = ValueType::vector;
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
    // Several edits (`document.edit`): the node every one of them is at or inside (none: an edit that names no node
    // but inserts), so a claim on any part of it is met.
    if (request.op == "document.edit") {
        std::optional<std::vector<std::string_view>> common;  // the shared leading words of the edits' addresses
        std::vector<std::string> nodes;
        for (const auto& edit : request["edits"].items())
            if (const auto node = edit["node"].text(); node && edit["op"].text().value_or("") != "document.insert") nodes.push_back(*node);
        for (const std::string& node : nodes) {
            std::vector<std::string_view> words;
            for (const auto word : std::views::split(std::string_view(node), '/')) words.emplace_back(word.begin(), word.end());
            if (!common) common = std::move(words);
            else common->resize(static_cast<std::size_t>(std::ranges::mismatch(*common, words).in1 - common->begin()));
        }
        if (!common || common->empty()) return std::nullopt;
        std::string address;
        for (const std::string_view word : *common) address += std::format("{}{}", address.empty() ? "" : "/", word);
        return Place{.address = address, .property = {}};
    }
    const auto node = request["node"].text();
    if (!node || request.op == "document.insert") return std::nullopt;
    return Place{.address = *node, .property = request["property"].text().value_or("")};
}

std::expected<agent::Picture, std::string> Documents::preview(const agent::PreviewAsk& ask) {
    if (!ask.asset.empty())
        return std::unexpected(std::format("the documents draw a document, not `{}`: a scene's picture is the project's assets' (`preview` of the subject `asset`)", ask.asset));
    if (ask.at.empty()) return std::unexpected(std::string("a directory draws a document at a time: `at` names one (ask `tree`)"));
    const Address split_address = split(ask.at);
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    const Document& document = (*studio)->document();
    const auto scale = static_cast<float>(ask.scale);
    const int width = std::max(1, static_cast<int>(std::ceil(document.width * scale))), height = std::max(1, static_cast<int>(std::ceil(document.height * scale)));
    mrender::raster::Surface surface(width, height);
    // While it is changed, or its moment is on its way, without the shutter's blur: the one part of a look that costs a
    // picture many times over.
    const bool sharp = document.look.shutter.has_value() && (held_->changing() || ask.moving);
    // (One not seen through its look the CPU draws as fast.)
    mlibs::rhi::Device* const device = (*studio)->developed() && held_->device ? held_->device() : nullptr;
    if (auto drawn = (*studio)->render(seconds(ask.time), surface, {.scale = scale, .objects = false, .sharp = sharp, .device = device, .let_go = ask.let_go}); !drawn) return std::unexpected(to_text(drawn.error()));
    agent::Picture picture{.format = std::string(agent::rgba8), .width = static_cast<std::uint32_t>(width), .height = static_cast<std::uint32_t>(height), .bytes = {}, .sharp = sharp};
    const auto bytes = surface.bytes();  // over the document's opaque background: the same as straight alpha
    picture.bytes.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return picture;
}

std::optional<agent::Design::Extent> Documents::extent(std::string_view of) {
    if (of.empty()) return std::nullopt;
    return held_->size_of(split(of).document);
}

void Documents::device_leaves() {
    held_->opened->each([](Studio& studio) { studio.device_leaves(); });
}

std::expected<Documents::Drawn, std::string> Documents::drawn(std::string_view of, double time) {
    if (of.empty()) return std::unexpected(std::string("a directory draws a document at a time: `of` names one (ask `tree`)"));
    auto studio = held_->studio_of(split(of).document);
    if (!studio) return std::unexpected(studio.error());
    const Document& document = (*studio)->document();
    Drawn out{.list = nullptr, .width = static_cast<float>(document.width), .height = static_cast<float>(document.height),
              .background = mrender::Color{document.background.r, document.background.g, document.background.b, document.background.a}, .world = {}};
    const bool developed = (*studio)->developed();
    // Seen through its look, all of it is light, its plane among it, drawn whole on the device. While it is changed, or its
    // moment moves (played, scrubbed), without the shutter's blur.
    // (Asked at every draw, so that the next moment is known for a move.)
    const bool moving = held_->shown.moving(of, time, held_->now());
    out.sharp = developed && document.look.shutter.has_value() && (moving || held_->changing() || held_->just_read(split(of).document));
    if (!developed) {
        auto list = (*studio)->display(seconds(time));
        if (!list) return std::unexpected(to_text(list.error()));
        out.list = *list;
    }
    // Drawn on the device of whoever shows it, at the same moment (the document as it is then).
    if (developed || document.world)
        out.world = [held = held_.get(), stem = split(of).document, time, sharp = out.sharp](mlibs::rhi::Device& device, mlibs::rhi::Texture onto, std::uint32_t width, std::uint32_t height) -> std::expected<void, std::string> {
            auto shown = held->studio_of(stem);
            if (!shown) return std::unexpected(shown.error());
            if (auto drawn = (*shown)->draw(seconds(time), device, onto, width, height, sharp); !drawn) return std::unexpected(to_text(drawn.error()));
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
    if (auto drawn = (*studio)->render(seconds(time), surface, {.scale = 1, .objects = true, .unlit = true}); !drawn) return std::unexpected(to_text(drawn.error()));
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

std::expected<agent::SourcePlace, std::string> Documents::source_of(std::string_view address) {
    if (held_->directory.empty()) return std::unexpected(std::string("a command run alone keeps no sources"));
    const Address split_address = split(address);
    auto text = held_->text_of(split_address.document);
    if (!text) return std::unexpected(text.error());
    const auto parsed = held_->parsed_of(text->first, text->second);
    if (!parsed) return std::unexpected(parsed.error());
    const auto located = locate((*parsed)->root(), split_address);
    if (!located) return std::unexpected(located.error());
    const std::string pointer = located->kind == "document" ? std::string() : located->pointer;
    if (!in_code(split_address.document)) {
        const auto place = mlibs::ts::source::place(text->second, pointer);
        if (!place) return std::unexpected(place.error());
        return agent::SourcePlace{.path = text->first, .line = place->line, .column = place->column};
    }
    const auto* in = held_->code();
    if (!in) return std::unexpected(std::format("no document `{}` here", split_address.document));
    mlibs::xdef::Places places(in->made, in->contents, held_->project->unwritten());
    const auto written = places.written(split_address.document, pointer);
    if (!written) return std::unexpected(written.error());
    return agent::SourcePlace{.path = written->file, .line = written->place.line, .column = written->place.column};
}

// Each object drawn at the moment, by the pixels it drew (the same drawing `at` reads): its box, moved by its `at`.
std::expected<std::vector<agent::DesignBox>, std::string> Documents::boxes(std::string_view of, double time) {
    if (of.empty()) return std::unexpected(std::string("a directory draws a document at a time: `of` names one (ask `tree`)"));
    const Address split_address = split(of);
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    const Held::Read* const same = held_->read_of(split_address.document);
    if (const auto kept = held_->boxes_.find(split_address.document); same && kept != held_->boxes_.end() && kept->second.project == same->project && kept->second.time == time)
        return kept->second.boxes;
    const Document& document = (*studio)->document();
    const int width = std::max(1, static_cast<int>(std::ceil(document.width))), height = std::max(1, static_cast<int>(std::ceil(document.height)));
    auto drawn = (*studio)->drawn(seconds(time), width, height);
    if (!drawn) return std::unexpected(to_text(drawn.error()));
    // The world's nodes drawn under the plane have boxes too, by name (moved in three dimensions, not by hand here).
    const auto& [extents, nodes] = *drawn;
    std::optional<mlibs::xdef::Places> places;
    std::vector<agent::DesignBox> out;
    for (const auto& [node, extent] : nodes)
        out.push_back({.address = std::format("{}/world/{}", split_address.document, node),
                       .label = node,
                       .x = static_cast<double>(extent->left),
                       .y = static_cast<double>(extent->top),
                       .width = static_cast<double>(extent->right - extent->left + 1),
                       .height = static_cast<double>(extent->bottom - extent->top + 1),
                       .moves = {},
                       .sizes = {}});
    // In a document made in code, what code computes is not moved by hand (`properties` says where it is computed).
    const auto* const in = in_code(split_address.document) ? held_->code() : nullptr;
    std::optional<std::pair<std::string, std::string>> text;
    if (in)
        if (auto read = held_->text_of(split_address.document)) text = std::move(*read);
    for (std::size_t index = 0; index < extents.size(); ++index) {
        if (!extents[index]) continue;  // nothing of it drawn now
        const Studio::Extent& extent = *extents[index];
        const std::string& id = document.objects[index].id;
        agent::DesignBox box{.address = std::format("{}/objects/{}", split_address.document, id),
                             .label = id,
                             .x = static_cast<double>(extent.left),
                             .y = static_cast<double>(extent.top),
                             .width = static_cast<double>(extent.right - extent.left + 1),
                             .height = static_cast<double>(extent.bottom - extent.top + 1),
                             .moves = {"at/0", "at/1"},
                             .sizes = {}};
        if (text) {
            if (!places) places.emplace(in->made, in->contents, held_->project->unwritten());
            const auto parsed = held_->parsed_of(text->first, text->second);
            const auto located = parsed ? std::optional(locate((*parsed)->root(), split(box.address))) : std::nullopt;
            if (located && *located && places->computed(split_address.document, (*located)->pointer + "/at")) box.moves = {};
        }
        out.push_back(std::move(box));
    }
    if (same) held_->boxes_.insert_or_assign(split_address.document, Held::Boxes{.project = same->project, .time = time, .boxes = out});
    return out;
}

std::expected<std::vector<agent::DesignPlacement>, std::string> Documents::placements(std::string_view of, double time) {
    if (of.empty()) return std::unexpected(std::string("a directory places a world at a time: `of` names a document or its world (ask `tree`)"));
    const Address split_address = split(of);
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    const Document& document = (*studio)->document();
    if (!document.world) return std::unexpected(std::format("`{}` has no world: a document's 3D stage is its `world`", split_address.document));
    auto placed = (*studio)->world_nodes(seconds(time));
    if (!placed) return std::unexpected(to_text(placed.error()));
    std::vector<agent::DesignPlacement> out;
    for (const Studio::NodePlace& each : *placed) {
        const auto spec = std::ranges::find(document.world->nodes, each.node, &NodeSpec::id);
        if (spec == document.world->nodes.end()) continue;
        // The mesh's own size and the shape an editor draws it as: what is none of an editor's own is given by `form`.
        const MeshSpec& mesh = spec->mesh;
        std::array<double, 3> size{1, 1, 1};
        std::string shape = "box";
        switch (mesh.kind) {
        case MeshKind::box: size = {mesh.size.x, mesh.size.y, mesh.size.z}; break;
        case MeshKind::sphere: size = {2 * mesh.radius, 2 * mesh.radius, 2 * mesh.radius}, shape = "sphere"; break;
        case MeshKind::cylinder: size = {2 * mesh.radius, mesh.height, 2 * mesh.radius}, shape = "cylinder"; break;
        case MeshKind::surface:
        case MeshKind::axes:
        case MeshKind::plate:
        case MeshKind::gltf: shape = "own"; break;
        case MeshKind::cloud: break;
        }
        const auto& world = each.world;
        // A pose is in floats: each number as the float's shortest decimal (`-0.9`, not -0.8999999761581421).
        const auto shortest = [](double value) {
            const float single = static_cast<float>(value);
            const std::string text = std::format("{}", single);
            double out = value;
            std::from_chars(text.data(), text.data() + text.size(), out);
            return out;
        };
        out.push_back({.address = std::format("{}/world/{}", split_address.document, each.node),
                       .label = each.node,
                       .shape = shape,
                       .position = {shortest(world.translation.x), shortest(world.translation.y), shortest(world.translation.z)},
                       .size = {shortest(size[0] * world.scale.x), shortest(size[1] * world.scale.y), shortest(size[2] * world.scale.z)},
                       .rotation = {shortest(world.rotation.x), shortest(world.rotation.y), shortest(world.rotation.z), shortest(world.rotation.w)},
                       .colour = std::array<double, 3>{shortest(spec->color.r), shortest(spec->color.g), shortest(spec->color.b)},
                       .moves = "at",
                       .turns = "rotation",
                       .sizes = "scale"});
    }
    return out;
}

std::expected<agent::DesignForm, std::string> Documents::form(std::string_view address, double time) {
    const Address split_address = split(address);
    if (split_address.inside.size() != 2 || split_address.inside[0] != "world") return std::unexpected(std::format("`{}` is no node of a world: name one (`<doc>/world/<node>`)", address));
    auto studio = held_->studio_of(split_address.document);
    if (!studio) return std::unexpected(studio.error());
    auto made = (*studio)->form_of(split_address.inside[1], seconds(time));
    if (!made) return std::unexpected(made.error());
    const std::vector<std::uint8_t> bytes = mlibs::geom::stored(*made);
    return agent::DesignForm{.bytes = std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size())};
}

namespace {
// The pointer an insert's answer names (`said`'s "pointer").
std::string edit_pointer_of(std::string_view said) {
    auto parsed = mlibs::json::Document::parse(said, "said");
    return parsed ? parsed->root()["pointer"].text().value_or("") : std::string();
}
}  // namespace

void Documents::change(std::string_view operation, const agent::Request& request, agent::Answer& answer) {
    // One edit worked out on a document's text: where it is, the text after it, and what the book of changes keeps of
    // it (where, what, the request that takes it back).
    struct Prepared {
        std::string file;
        std::filesystem::path path;
        std::string text_before, text;  // the document's text before this edit and after it
        std::string said, where, property, kind, value, undo;
    };
    // Of documents made in code: the values the edits so far change where the modules write them.
    std::optional<code::Changing> changing;
    struct Refused {
        std::string_view code;
        std::string text;
    };
    const auto wrong = [](std::string text) { return std::unexpected(Refused{openas::error_code::invalid_argument, std::move(text)}); };
    const auto missing = [](std::string text) { return std::unexpected(Refused{openas::error_code::not_found, std::move(text)}); };
    // `text_now`: the document's text as the edits before this one left it (a `document.edit`), else its file's.
    const auto prepare = [&](std::string_view op, mlibs::json::Node asked, const std::string* text_now) -> std::expected<Prepared, Refused> {
        if (op != "document.set" && op != "document.insert" && op != "document.remove" && op != "document.move")
            return wrong(std::format("`{}` is no edit of a document: document.set, .insert, .remove or .move", op));
        // Where: `node` (a designed subject's address), or `file` and `pointer`.
        std::string file, pointer;
        const auto node = asked["node"].text();
        std::optional<mlibs::json::Document> parsed;
        std::optional<std::string> term_source;  // a term written: the formula's whole LaTeX after it
        if (node) {
            if (held_->directory.empty()) return wrong("`node` names a node of a designed subject: give `file` and `pointer` here");
            const Address split_address = split(*node);
            auto text = held_->text_of(split_address.document);
            if (!text) return missing(text.error());
            file = text->first;
            auto document = mlibs::json::Document::parse(text_now ? std::string_view(*text_now) : std::string_view(text->second), file);
            if (!document) return wrong(std::format("{} does not read: {}", file, document.error().text()));
            const auto located = locate(document->root(), split_address);
            if (!located) return missing(located.error());
            pointer = located->pointer;
            // Into a node: a document's objects, a step's steps.
            if (op == "document.insert") {
                if (located->kind == "objects") pointer = "/objects";
                else if (located->kind == "world") pointer = "/world/nodes";
                else if (located->kind == "step" && document->root().at(pointer)["items"].is_array()) pointer += "/items";
                else if (located->kind == "joints" || !std::ranges::contains(character_sections, located->kind))
                    return wrong(std::format("`{}` takes nothing inside it: insert into `<doc>/objects`, `<doc>/world`, a step with steps, or what a character does (`<doc>/world/<node>/plays`, turns, looks, reaches)", *node));
            }
            if (op == "document.set") {
                const auto property = asked["property"].text();
                if (!property || property->empty()) return wrong("`node` is given with `property`, the name `props` gives");
                if (located->kind == "term") {
                    // A term's LaTeX written in place: the formula's source with the term's bytes replaced.
                    if (*property != "latex") return wrong("a term's property is `latex` (its own LaTeX)");
                    const auto value = asked["value"].text();
                    if (!value) return wrong("a term's `latex` is a string: the term's own LaTeX (`3`, `\\frac{1}{2}`)");
                    auto tree = formula_tree(document->root().at(pointer));
                    if (!tree) return wrong(tree.error());
                    const auto* term = tree->find(located->term);
                    term_source = tree->source.substr(0, term->source_begin) + *value + tree->source.substr(term->source_end);
                    pointer += "/shape/formula/latex";
                } else {
                    pointer += "/" + *property;
                }
            }
            parsed = std::move(*document);
        } else {
            file = asked["file"].text().value_or("");
            pointer = asked["pointer"].text().value_or("");
            if (file.empty() || (pointer.empty() && op != "document.insert")) return wrong(std::format("`{}` names where: `node`, or `file` and `pointer`", op));
            if (op == "document.insert" && pointer.empty()) return wrong("`document.insert` names the array: `pointer` (/objects, /program/items)");
        }
        // A thing put into a document's list has an id of its own there: one taken gets a number.
        const auto with_own_id = [&pointer](const mlibs::json::Node& document, const mlibs::json::Node& value) {
            std::string inserted = agent::documents::inline_text(value);
            const auto wanted = value["id"].text();
            if (!wanted || (pointer != "/objects" && pointer != "/world/nodes")) return inserted;
            const auto taken = [&](std::string_view id) { return std::ranges::any_of(document.at(pointer).items(), [&](const auto& one) { return one["id"].text() == id; }); };
            std::string id = *wanted;
            for (int counter = 2; taken(id); ++counter) id = std::format("{}-{}", *wanted, counter);
            return id == *wanted ? inserted : mlibs::ts::source::set(inserted, "/id", agent::json_text(id)).value_or(inserted);
        };
        // A copy (`from`): the item at that node as it is — its JSON, and its source as it is written, its expressions
        // kept — under a name of its own in the list it goes into.
        struct Copy {
            std::string json, written;
        };
        std::optional<Copy> copy;
        if (const auto from = asked["from"].text(); from && op == "document.insert") {
            if (held_->directory.empty()) return wrong("`from` names a node of a designed subject");
            const Address source = split(*from);
            const auto held = held_->text_of(source.document);
            if (!held) return missing(held.error());
            const auto evaluated = held_->parsed_of(held->first, held->second);
            if (!evaluated) return wrong(std::format("{} does not read: {}", held->first, evaluated.error()));
            const auto located = locate((*evaluated)->root(), source);
            if (!located) return missing(located.error());
            const auto item = (*evaluated)->root().at(located->pointer);
            const std::size_t slash = located->pointer.rfind('/');
            if (!item || slash == std::string::npos || !agent::documents::index_of(std::string_view(located->pointer).substr(slash + 1)))
                return wrong(std::format("`{}` is no item of a list: an object, a node or a step is copied", *from));
            if (!parsed) {
                const auto target = held_->text_of(stem_of(file));
                if (!target) return missing(target.error());
                auto document = mlibs::json::Document::parse(target->second, file);
                if (!document) return wrong(std::format("{} does not read: {}", file, document.error().text()));
                parsed = std::move(*document);
            }
            // Where it is named and the list it goes into has that name: the name with a number.
            const std::string_view key = item["id"].text() ? "id" : item["name"].text() ? "name" : "";
            std::string name;
            if (!key.empty()) {
                const auto taken = [&](std::string_view one) { return std::ranges::any_of(parsed->root().at(pointer).items(), [&](const auto& each) { return each[key].text() == one; }); };
                const std::string wanted = *item[key].text();
                name = wanted;
                for (int counter = 2; taken(name); ++counter) name = std::format("{}-{}", wanted, counter);
                if (name == wanted) name.clear();
            }
            const std::string inside = std::format("/{}", key);
            std::string json = item.dump();
            if (!name.empty()) json = mlibs::ts::source::set(json, inside, agent::json_text(name)).value_or(json);
            // Its source: the literal written for it, followed through names to where it is written; a call that gives it
            // is kept and spread under the new name. A data file's text is its own.
            std::string written;
            if (in_code(held->first)) {
                const auto* in = held_->code();
                if (!in || !in->problem.empty()) return wrong(in ? in->problem : std::format("`{}` is of a project: design its directory", held->first));
                const auto texts = changing ? changing->texts() : held_->project->unwritten();
                mlibs::xdef::Places places(in->made, changing ? changing->contents() : in->contents, texts);
                const auto where = places.written(held->first, located->pointer);
                if (!where) return wrong(where.error());
                if (where->absent || where->place.what == "a spread")
                    return wrong(std::format("`{}` is given by a spread ({}:{}): copy it in the code", *from, where->file, where->place.line));
                const std::filesystem::path module = in->made.root / mcpplibs::os::fs::from_utf8(where->file);
                std::string text;
                if (const auto unwritten = texts.find(module); unwritten != texts.end()) text = unwritten->second;
                else if (auto read = read_file(module)) text = std::move(*read);
                else return missing(std::format("cannot read {}: {}", where->file, read.error()));
                written = text.substr(where->place.begin, where->place.end - where->place.begin);
                if (!name.empty()) {
                    auto own = where->place.literal ? mlibs::ts::source::set(written, inside, agent::json_text(name)) : std::unexpected(std::string());
                    written = own ? std::move(*own) : std::format("{{ ...{}, {}: {} }}", written, key, agent::json_text(name));
                }
            } else {
                const auto path = file_of(held->first);
                if (!path) return wrong(path.error());
                std::expected<std::string, std::string> text = text_now && held->first == file ? std::expected<std::string, std::string>(*text_now) : read_file(*path);
                if (!text) return missing(std::format("cannot read {}: {}", held->first, text.error()));
                written = std::string(mlibs::ts::source::value_at(*text, located->pointer).value_or(json));
                if (!name.empty()) written = mlibs::ts::source::set(written, inside, agent::json_text(name)).value_or(json);
            }
            copy = Copy{std::move(json), std::move(written)};
        }
        if (in_code(file)) {
            // Content made in code is changed where its modules write it, checked by evaluating again.
            using What = mlibs::xdef::Asked::What;
            const auto value = asked["value"];
            if ((op == "document.set" || op == "document.insert") && !value && !copy)
                return wrong(op == "document.set" ? "`document.set` needs `value` (null: an optional member taken out)" : "`document.insert` needs `value`: the object or step");
            const auto* in = held_->code();
            if (!in || !in->problem.empty()) return wrong(in ? in->problem : std::format("`{}` is of a project: design its directory", file));
            if (!changing) changing.emplace(*held_->project);
            if (!parsed) {
                const auto documents = Held::documents_of(changing->contents());
                const auto found = documents.find(file);
                if (found == documents.end()) return missing(std::format("no document `{}` here (ask `tree`)", file));
                auto document = mlibs::json::Document::parse(found->second, file);
                if (!document) return wrong(std::format("{} does not read: {}", file, document.error().text()));
                parsed = std::move(*document);
            }
            const std::string list = pointer.substr(0, pointer.rfind('/'));
            mlibs::xdef::Asked change{.address = file, .pointer = pointer, .value = {}, .written = asked["written"].text().value_or("")};
            std::string wanted;
            std::size_t place = 0;  // of what is moved
            bool lone = false;      // an insert that made its list
            if (op == "document.set") {
                wanted = change.value = term_source ? agent::json_text(*term_source) : agent::documents::inline_text(value);
            } else if (op == "document.insert") {
                const auto there = parsed->root().at(pointer);
                wanted = copy ? copy->json : with_own_id(parsed->root(), value);
                if (copy) change.written = copy->written;
                lone = !there && pointer.contains("/character/");
                if (lone) {
                    change.value = std::format("[{}]", wanted);
                    if (copy) change.written = std::format("[{}]", copy->written);
                } else {
                    const auto length = static_cast<std::int64_t>(there.size());
                    change.what = What::insert;
                    change.index = static_cast<std::size_t>(std::clamp<std::int64_t>(asked["index"].integer().value_or(length), 0, length));
                    change.value = wanted;
                    if (change.written.empty())
                        if (const auto put = mlibs::json::Document::parse(wanted, "value")) change.written = agent::documents::inline_text(put->root(), true);
                }
            } else if (op == "document.remove") {
                change.what = What::remove;
            } else {
                const auto index = asked["index"].integer();
                if (!index || *index < 0) return wrong("`document.move` needs `index`, 0 or more");
                std::string to = asked["to"].text().value_or("");
                if (const auto into = asked["into"].text()) {
                    const auto located = locate(parsed->root(), split(*into));
                    if (!located) return missing(located.error());
                    to = located->kind == "objects" ? "/objects" : located->kind == "world" ? "/world/nodes" : located->kind == "step" ? located->pointer + "/items" : located->pointer;
                }
                if (to != list) return wrong(std::format("`{}` is made in code: a move there stays in its own list (`{}`)", file, list));
                change.what = What::move;
                change.index = static_cast<std::size_t>(*index);
                place = agent::documents::index_of(pointer.substr(list.size() + 1)).value_or(0);
            }
            auto done = changing->change(change, "document");
            // A copy whose source does not give its value where it lands (a name not known there): the values it gave.
            std::string note;
            if (!done && copy) {
                const std::string why = done.error();
                change.written.clear();
                if (!lone)
                    if (const auto put = mlibs::json::Document::parse(wanted, "value")) change.written = agent::documents::inline_text(put->root(), true);
                if (auto again = changing->change(change, "document")) done = std::move(again), note = agent::documents::as_values(why);
            }
            if (!done) return wrong(done.error());
            const mlibs::xdef::Change* changed = &done->change;
            const std::string was = changed->was.empty() ? "null" : changed->was, module = done->module;
            std::string also;
            for (const std::string& other : changed->also) also += (also.empty() ? "" : ",") + agent::json_text(other);
            // What takes it back: each written as it was written before.
            const auto back = [&](std::string_view undo, std::string_view at, const std::string& more) {
                return std::format(R"({{"op":"{}","file":{},"pointer":{}{}}})", undo, agent::json_text(changed->address), agent::json_text(at), more);
            };
            const std::string written = changed->written.empty() ? std::string() : std::format(R"(,"written":{})", agent::json_text(changed->written));
            const std::string own_list = changed->pointer.substr(0, changed->pointer.rfind('/'));
            // The document asked, as it is with the change: what a next edit of the same `document.edit` is worked out on.
            auto documents = Held::documents_of(changing->contents());
            Prepared out{.file = file, .path = changed->file, .text_before = {}, .text = std::move(documents[file]),
                         .said = std::format(R"({{"file":{},"pointer":{},"before":{},"value":{},"module":{},"also":[{}]{}}})", agent::json_text(changed->address),
                                             agent::json_text(changed->pointer), was, wanted.empty() ? std::string("null") : wanted, agent::json_text(module), also, note),
                         .where = node ? *node : file, .property = {}, .kind = std::string(op.substr(op.find('.') + 1)), .value = wanted, .undo = {}};
            if (op == "document.set") {
                out.property = node ? asked["property"].text().value_or("") : pointer;
                out.undo = back("document.set", changed->pointer, std::format(R"(,"value":{}{})", was, written));
            } else if (op == "document.insert") {
                out.undo = lone ? back("document.set", changed->pointer, R"(,"value":null)") : back("document.remove", changed->pointer, {});
            } else if (op == "document.remove") {
                out.undo = back("document.insert", own_list, std::format(R"(,"index":{},"value":{}{})", changed->pointer.substr(own_list.size() + 1), was, written));
            } else {
                const std::size_t ended = change.index > place ? change.index - 1 : change.index;
                out.undo = back("document.move", std::format("{}/{}", own_list, ended), std::format(R"(,"to":{},"index":{})", agent::json_text(own_list), place > ended ? place + 1 : place));
            }
            return out;
        }
        const auto path = file_of(file);
        if (!path) return wrong(path.error());
        const mlibs::trace::Span stage("document.read", "hanim.studio");  // where an edit's time goes
        std::expected<std::string, std::string> read_text = text_now ? std::expected<std::string, std::string>(*text_now) : read_file(*path);
        if (!read_text) return missing(std::format("cannot read {}: {}", file, read_text.error()));
        const std::string& text = *read_text;
        const std::string before = std::string(mlibs::ts::source::value_at(text, pointer).value_or("null"));
        std::expected<std::string, std::string> changed = std::unexpected(std::string());
        std::string said;
        bool lone = false;  // an insert that made its list
        if (op == "document.set") {
            const auto value = asked["value"];
            if (!value) return wrong("`document.set` needs `value` (null: an optional member taken out)");
            const std::string written = term_source ? agent::json_text(*term_source) : agent::documents::inline_text(value);
            changed = meng::agent::documents::assign(text, pointer, written);
            said = std::format(R"({{"file":{},"pointer":{},"before":{},"value":{}}})", agent::json_text(file), agent::json_text(pointer), before, written);
        } else if (op == "document.insert") {
            const auto value = asked["value"];
            if (!value && !copy) return wrong("`document.insert` needs `value`: the object or step");
            const auto now = mlibs::json::Document::parse(text, file);
            // Into a data document goes data: a module's source that is none goes in as the values it gave.
            std::string note;
            if (copy && !mlibs::json::Document::parse(copy->written, "copy"))
                if (const auto values = mlibs::json::Document::parse(copy->json, "copy"))
                    copy->written = agent::documents::inline_text(values->root()), note = agent::documents::as_values({});
            const std::string inserted = copy ? copy->written : now ? with_own_id(now->root(), value) : agent::documents::inline_text(value);
            const auto array = mlibs::ts::source::value_at(text, pointer);
            const std::size_t length = array ? mlibs::json::Document::parse(*array, "array").transform([](const mlibs::json::Document& one) { return one.root().size(); }).value_or(0) : 0;
            const auto index = static_cast<std::size_t>(std::clamp<std::int64_t>(asked["index"].integer().value_or(static_cast<std::int64_t>(length)), 0, static_cast<std::int64_t>(length)));
            // A list a character has not yet is made with its first item, and goes with it.
            lone = !array && pointer.contains("/character/");
            changed = lone ? agent::documents::assign(text, pointer, std::format("[{}]", inserted)) : mlibs::ts::source::insert(text, pointer, index, inserted);
            said = std::format(R"({{"file":{},"pointer":{},"value":{}{}}})", agent::json_text(file), agent::json_text(std::format("{}/{}", pointer, index)), copy ? copy->json : inserted, note);
        } else if (op == "document.remove") {
            changed = mlibs::ts::source::remove(text, pointer);
            said = std::format(R"({{"file":{},"pointer":{},"before":{}}})", agent::json_text(file), agent::json_text(pointer), before);
        } else if (op == "document.move") {
            std::string to = asked["to"].text().value_or("");
            if (const auto into = asked["into"].text()) {
                if (!parsed) return wrong("`into` goes with `node`; with `file` and `pointer`, give the array `to`");
                const auto located = locate(parsed->root(), split(*into));
                if (!located) return missing(located.error());
                if (located->kind == "objects") to = "/objects";
                else if (located->kind == "world") to = "/world/nodes";
                else if (located->kind != "joints" && std::ranges::contains(character_sections, located->kind)) to = located->pointer;
                else if (located->kind == "step" && parsed->root().at(located->pointer)["items"].is_array()) to = located->pointer + "/items";
                else return wrong(std::format("`{}` takes nothing inside it", *into));
            }
            if (to.empty()) return wrong("`document.move` names where it goes: `into` (a node) or `to` (an array's pointer)");
            const auto index = asked["index"].integer();
            if (!index || *index < 0) return wrong("`document.move` needs `index`, 0 or more");
            changed = mlibs::ts::source::move(text, pointer, to, static_cast<std::size_t>(*index));
            said = std::format(R"({{"file":{},"from":{},"to":{},"index":{}}})", agent::json_text(file), agent::json_text(pointer), agent::json_text(to), *index);
        }
        if (!changed) return wrong(changed.error());
        // What changed, by address (H3), and the request that takes it back: the book of changes keeps both.
        Prepared out{.file = file, .path = *path, .text_before = text, .text = std::move(*changed), .said = said, .where = node ? *node : stem_of(file),
                     .property = {}, .kind = {}, .value = {}, .undo = {}};
        const auto in_file = [&](std::string_view at) { return std::format(R"("file":{},"pointer":{})", agent::json_text(file), agent::json_text(at)); };
        const auto parent_of = [](std::string_view at) { return std::string(at.substr(0, at.rfind('/'))); };
        const auto index_of = [](std::string_view at) { return std::string(at.substr(at.rfind('/') + 1)); };
        if (op == "document.set") {
            out.property = node ? asked["property"].text().value_or("") : pointer;
            out.kind = "set";
            out.value = term_source ? agent::json_text(*term_source) : asked["value"].dump();
            out.undo = std::format(R"({{"op":"document.set",{},"value":{}}})", in_file(pointer), before);
        } else if (op == "document.insert") {
            out.kind = "insert";
            out.undo = lone ? std::format(R"({{"op":"document.set",{},"value":null}})", in_file(pointer)) : std::format(R"({{"op":"document.remove",{}}})", in_file(edit_pointer_of(said)));
        } else if (op == "document.remove") {
            out.kind = "remove";
            out.undo = std::format(R"({{"op":"document.insert","file":{},"pointer":{},"index":{},"value":{}}})", agent::json_text(file), agent::json_text(parent_of(pointer)),
                                   index_of(pointer), before);
        } else {
            auto moved = mlibs::json::Document::parse(said, "said");
            const std::string to = moved ? moved->root()["to"].text().value_or("") : std::string();
            const std::int64_t index = moved ? moved->root()["index"].integer().value_or(0) : 0;
            // Where it ended: `index` is before which element as the array was before the move, so a move later in
            // the same array ends one sooner; taken back, it goes before the element now at its old place (one later
            // when it goes back down the same array).
            const std::string from_array = parent_of(pointer);
            const std::string from_text = index_of(pointer);
            std::int64_t from_index = 0;
            (void)std::from_chars(from_text.data(), from_text.data() + from_text.size(), from_index);
            const bool same = from_array == to;
            const std::int64_t ended = same && index > from_index ? index - 1 : index;
            const std::int64_t back = same && from_index > ended ? from_index + 1 : from_index;
            out.kind = "move";
            out.undo = std::format(R"({{"op":"document.move",{},"to":{},"index":{}}})", in_file(std::format("{}/{}", to, ended)), agent::json_text(from_array), back);
        }
        return out;
    };
    // The document after the edits: read and opened whole before anything is written (what is kept always reads),
    // written once, and the studio opened to check it the one shown next.
    const auto keep = [&](const std::string& file, const std::filesystem::path& path, const std::string& text_before, std::string text) -> bool {
        std::optional<mlibs::trace::Span> stage(std::in_place, "document.check", "hanim.studio");
        text = held_->replaced.back(std::move(text), text_before, agent::documents::same_value);
        auto document = read(text, extensions());
        if (!document) {
            std::string problems;
            for (const Problem& problem : document.error()) problems += std::format("{}{}: {}", problems.empty() ? "" : "; ", problem.where, problem.text);
            answer.fail(openas::error_code::invalid_argument, std::format("{} would not read: {}", file, problems));
            return false;
        }
        document->directory = held_->directory.empty() ? mlibs::xdef::base_of(path) : held_->directory;
        auto opened = Studio::open(*document);
        if (!opened) {
            answer.fail(openas::error_code::invalid_argument, std::format("{} would not open: {}", file, to_text(opened.error())));
            return false;
        }
        stage.emplace("document.write", "hanim.studio");
        if (text != text_before) {
            // A file an earlier write could not keep is written first: failing still, this edit waits, saying why.
            if (held_->project->writes() && !held_->directory.empty())
                if (auto settled = held_->project->writes()->settle(held_->directory); !settled) {
                    answer.fail(openas::error_code::failed, settled.error());
                    return false;
                }
            if (auto written = agent::documents::write_through(held_->directory.empty() ? nullptr : held_->project->writes(), path, text); !written) {
                answer.fail(openas::error_code::failed, std::format("{}: {}", file, written.error()));
                return false;
            }
            held_->replaced.step(text_before, text);
        }
        stage.reset();
        // The studio opened to check the edit is the one shown next: a document of this directory is not opened twice.
        if (!held_->directory.empty())
            held_->opened->keep(mcpplibs::os::fs::utf8(path.filename()), text, std::move(*opened));
        held_->touch();
        return true;
    };
    // The edits of modules, written: every document they change read and opened first (the project's check, ours
    // among its domains'), so what is kept always opens; what they changed for other domains told under their subjects.
    const auto keep_code = [&]() -> bool {
        if (auto why = held_->project->refusal(changing->contents())) {
            answer.fail(openas::error_code::invalid_argument, std::move(*why));
            return false;
        }
        auto kept = changing->keep();
        if (!kept) {
            answer.fail(openas::error_code::failed, kept.error());
            return false;
        }
        std::erase_if(*kept, [](const code::Changed& one) { return one.subject == "document" || one.subject == "code"; });
        code::tell(answer, "document", *kept);
        held_->touch();
        return true;
    };
    // What was put in is told as the node it is now, what moved with where it is.
    const agent::documents::Placing::Inside inside = [this](std::string_view address) { return agent::documents::addresses_in(*this, address); };
    const auto tell = [&answer](const Prepared& one, const std::string& now) {
        if (one.kind == "insert") answer.changed(now.empty() ? one.where : now, one.property, one.kind, one.value);
        else answer.changed(one.where, one.property, one.kind, one.kind == "move" && !now.empty() && now != one.where ? agent::json_text(now) : one.value);
    };
    // Several edits of one document as one change (`document.edit`): each worked out on the text the ones before it
    // left, then the document read, opened and written once; taken back the last first.
    if (operation == "document.edit") {
        const auto edits = request["edits"];
        if (!edits.is_array() || edits.size() == 0)
            return answer.fail(openas::error_code::invalid_argument, "`edits` lists the edits in order, each a request of document.set, .insert, .remove or .move: "
                                                                       R"([{"op":"document.insert","node":"intro/objects","value":{…}}, …])");
        std::vector<Prepared> done;
        std::size_t index = 0;
        const std::vector<mlibs::json::Node> listed = edits.items();
        agent::documents::Placing placing(inside, listed);
        for (const auto& edit : listed) {
            const std::string op = edit["op"].text().value_or("");
            auto one = prepare(op, edit, done.empty() ? nullptr : &done.back().text);
            if (!one) return answer.fail(one.error().code, std::format("edits/{}: {}", index, one.error().text));
            if (!done.empty() && one->file != done.front().file)
                return answer.fail(openas::error_code::invalid_argument, std::format("edits/{}: the edits are of one document ({}), not {}: one document.edit a document", index, done.front().file, one->file));
            done.push_back(std::move(*one));
            ++index;
        }
        if (!(changing ? keep_code() : keep(done.front().file, done.front().path, done.front().text_before, done.back().text))) return;
        std::string undo, said;
        for (std::size_t at = 0; at < done.size(); ++at) {
            const Prepared& one = done[at];
            tell(one, placing.now(at));
            said += std::format("{}{}", said.empty() ? "" : ",", one.said);
        }
        for (auto one = done.rbegin(); one != done.rend(); ++one) undo += std::format("{}{}", undo.empty() ? "" : ",", one->undo);
        answer.undo(std::format("[{}]", undo));
        answer.data(std::format(R"({{"file":{},"edits":[{}],"undo":{{"op":"document.edit","edits":[{}]}}}})", agent::json_text(done.front().file), said, undo));
        answer.result();
        return;
    }
    const mlibs::json::Node asked = request.document->root();
    agent::documents::Placing placing(inside, std::span(&asked, 1));
    auto one = prepare(operation, asked, nullptr);
    if (!one) return answer.fail(one.error().code, one.error().text);
    if (!(changing ? keep_code() : keep(one->file, one->path, one->text_before, one->text))) return;
    tell(*one, placing.now(0));
    answer.undo(one->undo);
    // What was done, and the request that takes it back: as the other kinds of document answer.
    answer.data(std::format(R"({},"undo":{}}})", std::string_view(one->said).substr(0, one->said.size() - 1), one->undo));
    answer.result();
}

// ── a character read and keyed at a moment ──

namespace {
// A number as an answer and a document have it: a hundred-thousandth is finer than what is seen.
double tidy(double value) {
    const double out = std::round(value * 1e5) / 1e5;
    return out == 0 ? 0 : out;
}
std::string text_of(const Rotation& turn) { return std::format("[{},{},{},{}]", tidy(turn.x), tidy(turn.y), tidy(turn.z), tidy(turn.w)); }
std::string text_of(const mlibs::math::Vec3& place) { return std::format("[{},{},{}]", tidy(place.x), tidy(place.y), tidy(place.z)); }

// A rotation as a request gives it: a quaternion, or an axis and degrees.
std::optional<Rotation> rotation_of(mlibs::json::Node value) {
    if (value.is_object()) {
        const auto axis = value["axis"].items();
        const auto angle = value["degrees"].number();
        if (axis.size() != 3 || !axis[0].number() || !axis[1].number() || !axis[2].number() || !angle) return std::nullopt;
        return mlibs::math::Quat::about({static_cast<float>(*axis[0].number()), static_cast<float>(*axis[1].number()), static_cast<float>(*axis[2].number())},
                                        static_cast<float>(*angle * std::numbers::pi / 180));
    }
    const auto parts = value.items();
    if (parts.size() != 4 || !std::ranges::all_of(parts, [](const auto& part) { return part.number().has_value(); })) return std::nullopt;
    const Rotation out{static_cast<float>(*parts[0].number()), static_cast<float>(*parts[1].number()), static_cast<float>(*parts[2].number()), static_cast<float>(*parts[3].number())};
    return out.x * out.x + out.y * out.y + out.z * out.z + out.w * out.w > 1e-12f ? std::optional(mlibs::math::normalized(out)) : std::nullopt;
}
}  // namespace

void Documents::character(const agent::Request& request, agent::Answer& answer) {
    const auto node = request["node"].text();
    const double time = request["time"].number().value_or(0);
    if (!node || !(time >= 0)) return answer.fail(openas::error_code::invalid_argument, "`document.character` names the character (`node`: `<doc>/world/<node>`) and the `time`, 0 or more");
    const auto state = held_->character_of(split(*node), time);
    if (!state) return answer.fail(openas::error_code::not_found, state.error());
    std::string joints, clips, looks, reaches, unfitted;
    for (const auto& joint : state->joints)
        joints += std::format(R"({}{{"name":{},"parent":{},"at":{},"rotation":{},"turned":{}}})", joints.empty() ? "" : ",", agent::json_text(joint.name), agent::json_text(joint.parent),
                              text_of(joint.world.translation), text_of(joint.world.rotation), text_of(joint.turned));
    for (const auto& clip : state->clips) clips += std::format(R"({}{{"name":{},"duration":{}}})", clips.empty() ? "" : ",", agent::json_text(clip.name), tidy(clip.duration));
    for (const auto& look : state->looks) looks += std::format(R"({}{{"name":{},"left":{}}})", looks.empty() ? "" : ",", agent::json_text(look.name), tidy(look.off * 180 / std::numbers::pi));
    for (const auto& reach : state->reaches) reaches += std::format(R"({}{{"name":{},"apart":{}}})", reaches.empty() ? "" : ",", agent::json_text(reach.name), tidy(reach.off));
    for (const auto& joint : state->unfitted) unfitted += std::format("{}{}", unfitted.empty() ? "" : ",", agent::json_text(joint));
    answer.data(std::format(R"({{"node":{},"time":{},"speed":{},"joints":[{}],"clips":[{}],"looks":[{}],"reaches":[{}],"unfitted":[{}]}})", agent::json_text(*node), tidy(time), tidy(state->speed), joints, clips,
                            looks, reaches, unfitted));
    answer.result();
}

void Documents::key(const agent::Request& request, agent::Answer& answer) {
    const auto wrong = [&](std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); };
    const auto node = request["node"].text(), name = request["joint"].text();
    const auto time = request["time"].number();
    if (!node || !name || !time || !(*time >= 0)) return wrong("`document.key` names the character (`node`: `<doc>/world/<node>`), the `joint` and the `time`, 0 or more");
    const Address address = split(*node);
    const auto state = held_->character_of(address, *time);
    if (!state) return answer.fail(openas::error_code::not_found, state.error());
    const auto joint = std::ranges::find(state->joints, *name, &Studio::CharacterState::Joint::name);
    if (joint == state->joints.end()) return answer.fail(openas::error_code::not_found, std::format("the skeleton has no joint `{}`: `document.character` names them", *name));
    // How it is to be turned beyond what plays: said outright, more than now, or so that it is turned so in the world.
    Rotation turned = joint->turned;
    for (const std::string_view way : {"to", "by", "world"}) {
        const auto given = request[way];
        if (!given) continue;
        const auto rotation = rotation_of(given);
        if (!rotation) return wrong(std::format("`{}` is a rotation: [x, y, z, w], or {{\"axis\": [x, y, z], \"degrees\": d}}", way));
        turned = way == "to" ? *rotation : way == "by" ? turned * *rotation : turned * (conjugate(joint->world.rotation) * *rotation);
    }
    turned = mlibs::math::normalized(turned);
    // Where: the joint's keys as the document has them.
    auto text = held_->text_of(address.document);
    if (!text) return answer.fail(openas::error_code::not_found, text.error());
    const auto parsed = held_->parsed_of(text->first, text->second);
    if (!parsed) return wrong(parsed.error());
    const auto located = locate((*parsed)->root(), {address.document, {address.inside.begin(), address.inside.begin() + 2}});
    if (!located) return answer.fail(openas::error_code::not_found, located.error());
    const std::string turns = located->pointer + "/character/turns";
    const auto held = (*parsed)->root().at(turns).items();
    const auto ask = [&](std::string_view operation, std::string_view pointer, std::string_view rest) {
        auto made = agent::parse_request(std::format(R"({{"op":{},"file":{},"pointer":{},{}}})", agent::json_text(operation), agent::json_text(text->first), agent::json_text(pointer), rest));
        if (!made) return answer.fail(openas::error_code::failed, made.error());
        made->actor = request.actor;
        change(operation, *made, answer);
    };
    const double at = std::round(*time * 1e4) / 1e4;
    const auto one_key = [&](std::string_view ease) { return std::format(R"({{"time":{},"to":{}{}}})", at, text_of(turned), ease.empty() ? std::string() : std::format(R"(,"ease":{})", ease)); };
    const std::string asked_ease = request["ease"].text() ? agent::json_text(*request["ease"].text()) : std::string();
    const auto mine = std::ranges::find_if(held, [&](const auto& turn) { return turn["joint"].text() == *name; });
    if (mine == held.end()) return ask("document.insert", turns, std::format(R"("value":{{"joint":{},"keys":[{}]}})", agent::json_text(*name), one_key(asked_ease)));
    const std::string keys = std::format("{}/{}/keys", turns, mine - held.begin());
    const auto list = (*mine)["keys"].items();
    std::size_t index = 0;
    while (index < list.size() && list[index]["time"].number().value_or(0) < at - 5e-5) ++index;
    if (index < list.size() && std::abs(list[index]["time"].number().value_or(0) - at) < 5e-5)
        return asked_ease.empty() ? ask("document.set", std::format("{}/{}/to", keys, index), std::format(R"("value":{})", text_of(turned)))
                                  : ask("document.set", std::format("{}/{}", keys, index), std::format(R"("value":{})", one_key(asked_ease)));
    // Between two keys the new one goes on by the ease it divides.
    const std::string eased = !asked_ease.empty() ? asked_ease : index > 0 && list[index - 1]["ease"] ? list[index - 1]["ease"].dump() : std::string();
    ask("document.insert", keys, std::format(R"("index":{},"value":{})", index, one_key(eased)));
}

}  // namespace hanim::studio
