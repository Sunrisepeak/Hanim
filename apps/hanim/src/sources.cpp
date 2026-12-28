// hanim.studio:sources (sources.cppm): animation documents as a design's sources.
module hanim.studio;

import std;
import meng.agent.documents;
import mcpplibs.os;
import mlibs.hash;
import mlibs.json;
import mlibs.ts;
import mlibs.xdef.tool;
import mlibs.quote;

namespace hanim::studio {

namespace {

constexpr std::string_view suffix = ".animation.xdef.json";
constexpr int moments = 16;

}  // namespace

// ── the sources ─────────────────────────────────────────────────────────────────────────────────────────────────

DocumentSources::DocumentSources(std::filesystem::path directory, meng::agent::documents::Writes* writes)
    : folder_{.directory = meng::agent::documents::directory_of(std::move(directory)),
              .holds = [](std::string_view name) { return name.ends_with(suffix); },
              .writes = writes} {}

std::map<std::string, std::string> DocumentSources::texts() { return folder_.texts(); }

namespace {

// A file's name a document may give: beside it or below, none of its parts hidden or climbing out.
bool beside(std::string_view name) {
    if (!meng::agent::documents::below(name)) return false;
    for (const auto part : std::views::split(name, '/'))
        if (std::string_view(part.begin(), part.end()).starts_with('.')) return false;
    return true;
}

}  // namespace

std::map<std::string, std::string> DocumentSources::files() { return files_named(texts()); }

std::map<std::string, std::string> DocumentSources::files_named(const std::map<std::string, std::string>& texts) {
    std::set<std::string> named;
    for (const auto& [file, text] : texts) {
        const auto read = mlibs::json::Document::parse(text, file);
        if (!read) continue;
        for (const auto& node : read->root()["world"]["nodes"].items())
            if (auto mesh = node["mesh"]["gltf"].text(); mesh && beside(*mesh)) named.insert(std::move(*mesh));
    }
    // What a .gltf keeps in files of its own (its buffers, its images), beside it.
    for (const std::string& name : std::vector(named.begin(), named.end())) {
        if (!name.ends_with(".gltf")) continue;
        const auto text = mcpplibs::os::fs::read(folder_.directory / mcpplibs::os::fs::from_utf8(name));
        const auto read = text ? mlibs::json::Document::parse(*text, name) : std::expected<mlibs::json::Document, mlibs::json::Problem>(std::unexpect);
        if (!read) continue;
        const std::string folder = name.contains('/') ? name.substr(0, name.rfind('/') + 1) : std::string();
        for (const char* list : {"buffers", "images"})
            for (const auto& item : read->root()[list].items())
                if (const auto uri = item["uri"].text(); uri && !uri->starts_with("data:") && beside(folder + *uri)) named.insert(folder + *uri);
    }
    std::map<std::string, std::string> out;
    for (const std::string& name : named) {
        if (auto hash = hashes_.of(folder_.directory / mcpplibs::os::fs::from_utf8(name))) out.emplace(name, std::move(*hash));  // named and not there: the document says so itself
    }
    return out;
}
std::expected<std::string, std::string> DocumentSources::file_bytes(std::string_view name) {
    // (What the documents name, and nothing else of the directory.)
    if (!files().contains(std::string(name))) return std::unexpected(std::format("no document names a file `{}`", name));
    auto bytes = mcpplibs::os::fs::read(folder_.directory / mcpplibs::os::fs::from_utf8(name));
    if (!bytes) return std::unexpected(std::format("`{}`: {}", name, bytes.error().message()));
    return std::string(std::move(*bytes));
}
std::expected<void, std::string> DocumentSources::bring_file(std::string_view name, std::string_view bytes) {
    if (!beside(name) || name.ends_with(suffix)) return std::unexpected(std::format("`{}` names no file beside the documents", name));
    const auto file = folder_.directory / mcpplibs::os::fs::from_utf8(name);
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (auto written = mcpplibs::os::fs::write_atomic(file, bytes); !written) return std::unexpected(std::format("`{}`: {}", name, written.error().message()));
    return {};
}

std::expected<std::string, std::string> DocumentSources::apply(const std::map<std::string, std::string>& texts, Reason) {
    // Checked whole first: what is written is only ever a design that reads.
    for (const auto& [path, text] : texts) {
        if (!folder_.takes(path)) return std::unexpected(std::format("{} is no animation document of this directory (<name>{})", path, suffix));
        if (auto opened = Studio::open(text, folder_.directory); !opened) return std::unexpected(std::format("{}: {}", path, to_text(opened.error())));
    }
    return folder_.apply(texts);
}

std::pair<std::string, std::string> node_place(std::string_view stem, const mlibs::json::Node& root, std::string_view pointer) {
    std::vector<std::string> words;
    if (!pointer.empty())
        for (const auto part : std::views::split(pointer.substr(1), '/')) words.emplace_back(part.begin(), part.end());
    const auto rest = [&](std::size_t from) {
        std::string out;
        for (std::size_t at = from; at < words.size(); ++at) out += std::format("{}{}", out.empty() ? "" : "/", words[at]);
        return out;
    };
    const auto index = [&](std::size_t at) -> std::optional<std::size_t> {
        std::size_t value = 0;
        const std::string& word = words[at];
        const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
        return error == std::errc{} && end == word.data() + word.size() && !word.empty() ? std::optional(value) : std::nullopt;
    };
    if (words.size() >= 2 && words[0] == "objects")
        if (const auto at = index(1); at && *at < root["objects"].size())
            return {std::format("{}/objects/{}", stem, root["objects"][*at]["id"].text().value_or(words[1])), rest(2)};
    if (words.size() >= 3 && words[0] == "world" && words[1] == "nodes")
        if (const auto at = index(2); at && *at < root["world"]["nodes"].size())
            return {std::format("{}/world/{}", stem, root["world"]["nodes"][*at]["id"].text().value_or(words[2])), rest(3)};
    if (!words.empty() && words[0] == "program") {
        std::string address = std::format("{}/program", stem);
        std::size_t at = 1;
        for (;;) {
            if (at + 1 < words.size() && words[at] == "items" && index(at + 1)) {
                address += "/" + words[at + 1];
                at += 2;
            } else if (at < words.size() && words[at] == "item") {
                address += "/0";
                ++at;
            } else {
                break;
            }
        }
        return {address, rest(at)};
    }
    return {std::string(stem), rest(0)};
}

std::optional<std::expected<meng::agent::Merged, std::string>> DocumentSources::merge(const std::map<std::string, std::string>& base,
                                                                                   const std::map<std::string, std::string>& ours,
                                                                                   const std::map<std::string, std::string>& theirs) {
    meng::agent::Merged out;
    std::set<std::string> files;
    for (const auto& [path, text] : ours) files.insert(path);
    for (const auto& [path, text] : theirs) files.insert(path);
    for (const std::string& file : files) {
        const auto was = base.find(file), mine = ours.find(file), yours = theirs.find(file);
        const std::string stem = file.ends_with(suffix) ? file.substr(0, file.size() - suffix.size()) : file;
        // A document one side has alone: added there, or taken out on the other side as it was.
        if (mine == ours.end() || yours == theirs.end()) {
            const bool kept = mine != ours.end();
            const std::string& present = kept ? mine->second : yours->second;
            if (was == base.end()) {
                out.texts.emplace(file, present);
            } else if (was->second != present) {  // changed on one side, taken out on the other: ours kept
                out.conflicts.push_back({.address = stem, .property = {}, .base = "null", .ours = "null", .theirs = "null", .take_theirs = {}});
                if (kept) out.texts.emplace(file, present);
            }
            continue;
        }
        if (mine->second == yours->second || (was != base.end() && was->second == yours->second)) {
            out.texts.emplace(file, mine->second);
            continue;
        }
        if (was != base.end() && was->second == mine->second) {
            out.texts.emplace(file, yours->second);
            continue;
        }
        auto first = mlibs::json::Document::parse(was == base.end() ? std::string_view("{}") : std::string_view(was->second), file);
        auto second = mlibs::json::Document::parse(mine->second, file);
        auto third = mlibs::json::Document::parse(yours->second, file);
        if (!first || !second || !third) return std::unexpected(std::format("{} does not read in each state", file));
        const mlibs::json::ThreeWay merged = mlibs::json::merge(first->root(), second->root(), third->root());
        std::string text = mine->second;
        for (const mlibs::json::Edit& change : merged.edits) {
            const auto edited = change.kind == mlibs::json::Edit::Kind::set      ? meng::agent::documents::assign(text, change.pointer, change.value)
                                : change.kind == mlibs::json::Edit::Kind::insert ? mlibs::ts::source::insert(text, change.pointer, change.index, change.value)
                                                                                 : mlibs::ts::source::remove(text, change.pointer);
            if (!edited) return std::unexpected(std::format("{}: {} at {}", file, edited.error(), change.pointer));
            text = std::move(*edited);
        }
        for (const mlibs::json::Conflict& conflict : merged.conflicts) {
            const auto [address, property] = node_place(stem, conflict.in_theirs ? third->root() : second->root(), conflict.pointer);
            const std::string value = conflict.theirs.empty() ? std::string("null") : conflict.theirs;
            out.conflicts.push_back({.address = address,
                                     .property = property,
                                     .base = conflict.base.empty() ? std::string("null") : conflict.base,
                                     .ours = conflict.ours.empty() ? std::string("null") : conflict.ours,
                                     .theirs = value,
                                     .take_theirs = conflict.in_theirs || conflict.pointer.empty()
                                                        ? std::string()
                                                        : std::format(R"({{"op":"document.set","file":{},"pointer":{},"value":{}}})", mlibs::quote::json(file),
                                                                      mlibs::quote::json(conflict.pointer), value)});
        }
        // What is kept reads and opens, as an edit's does.
        if (auto opened = Studio::open(text, folder_.directory); !opened) return std::unexpected(std::format("{} merged: {}", file, to_text(opened.error())));
        out.texts.emplace(file, std::move(text));
    }
    return out;
}

std::string DocumentSources::state() {
    mlibs::hash::Fnv1a hash;
    for (const auto& [path, text] : texts()) {
        hash.str(path);
        auto studio = Studio::open(text, folder_.directory);
        if (!studio) {
            hash.str("does not read");
            continue;
        }
        double length = studio->duration().count();
        if (!std::isfinite(length)) length = 10;
        hash.f64(length);
        for (int moment = 0; moment < moments; ++moment) {
            const seconds at{length * moment / (moments - 1)};
            auto objects = studio->state(at);
            if (!objects) continue;
            for (const ObjectState& object : *objects) {
                hash.str(object.id).byte(object.drawn ? 1 : 0).f64(object.position.x).f64(object.position.y).f64(object.scale.x).f64(object.scale.y);
                hash.f64(object.rotation).f64(object.opacity);
                if (object.fill) hash.f32(object.fill->r).f32(object.fill->g).f32(object.fill->b).f32(object.fill->a);
            }
            // The world's: where each node is, and each joint of a character.
            const auto placed = [&](std::string_view name, const Placement& at) {
                hash.str(name).f32(at.translation.x).f32(at.translation.y).f32(at.translation.z);
                hash.f32(at.rotation.x).f32(at.rotation.y).f32(at.rotation.z).f32(at.rotation.w).f32(at.scale.x).f32(at.scale.y).f32(at.scale.z);
            };
            if (const auto nodes = studio->world_nodes(at))
                for (const Studio::NodePlace& node : *nodes) placed(node.node, node.world);
            if (const auto characters = studio->characters(at))
                for (const Studio::CharacterState& character : *characters)
                    for (const auto& joint : character.joints) placed(joint.name, joint.world);
        }
    }
    return std::format("{:016x}", hash.value());
}

std::expected<Studio::Written, std::string> Studio::written(std::string_view address) {
    const std::array built_in{mlibs::ts::NamedModule{"hanim", std::string(document::typescript())}};
    auto content = mlibs::xdef::content(address, built_in);
    if (!content) return std::unexpected(content.error());
    if (const std::string& kind = content->data.kind; !kind.empty() && kind != "animation")
        return std::unexpected(std::format("{} is a {}, not an animation (`animation({{…}})` of \"hanim\")", address, kind));
    return Written{content->text(), content->base};
}

}  // namespace hanim::studio
