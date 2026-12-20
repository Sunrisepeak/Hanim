// hanim.timeline.tool: the subject `timeline` — what the `hanim` command runs beside `document`.
module hanim.timeline.tool;

import std;
import openas;
import hanim.timeline;
import mlibs.time;
import mlibs.json;
import mcpplibs.os;
import mlibs.hash;
import nlohmann.json;

namespace hanim::timeline::tool {

namespace {

namespace tl = hanim::timeline;
namespace os = mcpplibs::os;
using Json = nlohmann::json;
using meng::agent::Answer;
using meng::agent::Request;

constexpr std::size_t history_kept = 64;

// An argument that is wrong, or what was asked refused or failed: said, with the operation's ways out.
void wrong(Answer& answer, std::string_view text) { answer.fail(openas::error_code::invalid_argument, text); }
void failed(Answer& answer, std::string_view text) { answer.fail("failed", text); }
// What could not be opened: its problems as data, then the failure.
void unopened(Answer& answer, const Json& why) {
    answer.data(why.dump());
    answer.fail(openas::error_code::invalid_argument, why.contains("error") ? why["error"].get<std::string>() : "the timeline does not read: its problems are listed");
}

std::string utf8(const std::filesystem::path& path) {
    const std::u8string u = path.generic_u8string();
    return {reinterpret_cast<const char*>(u.data()), u.size()};
}
std::filesystem::path history_of(const std::filesystem::path& file) {
    return file.parent_path() / os::fs::from_utf8("." + utf8(file.filename()) + ".history.xdef.jsonl");
}

struct Opened {
    std::string text;
    tl::Timeline timeline;
};
std::expected<Opened, Json> open(const std::filesystem::path& file) {
    auto text = os::fs::read(file);
    if (!text) return std::unexpected(Json{{"ok", false}, {"error", std::format("cannot read {}: {}", utf8(file), text.error().message())}});
    auto read = tl::read_timeline(*text, utf8(file.filename()));
    if (!read) {
        Json problems = Json::array();
        for (const auto& p : read.error())
            problems.push_back({{"line", p.line}, {"column", p.column}, {"at", p.at}, {"message", p.message}, {"hint", p.hint}});
        return std::unexpected(Json{{"ok", false}, {"problems", std::move(problems)}});
    }
    return Opened{std::move(*text), std::move(*read)};
}

std::string_view kind_name(tl::Kind kind) {
    switch (kind) {
    case tl::Kind::video: return "video";
    case tl::Kind::audio: return "audio";
    case tl::Kind::animation: return "animation";
    case tl::Kind::events: return "events";
    }
    return "?";
}

Json summary(const tl::Timeline& t) {
    Json tracks = Json::array();
    for (const auto& track : t.tracks) {
        Json clips = Json::array();
        for (const auto& clip : track.clips)
            clips.push_back({{"name", clip.name}, {"source", clip.source}, {"at", tl::time_text(clip.at, t.rate)}, {"length", tl::time_text(clip.length, t.rate)}});
        tracks.push_back({{"name", track.name}, {"kind", kind_name(track.kind)}, {"muted", track.muted}, {"clips", std::move(clips)}});
    }
    Json markers = Json::array();
    for (const auto& marker : t.markers) markers.push_back({{"name", marker.name}, {"at", tl::time_text(marker.at, t.rate)}});
    return {{"name", t.name},
            {"rate", std::format("{}/{}", t.rate.num, t.rate.den)},
            {"size", {t.width, t.height}},
            {"length", tl::time_text(t.duration(), t.rate)},
            {"tracks", std::move(tracks)},
            {"markers", std::move(markers)}};
}

std::optional<std::size_t> index_of(const mlibs::json::Node& node) {
    const auto value = node.integer();
    if (!value || *value < 0) return std::nullopt;
    return static_cast<std::size_t>(*value);
}

constexpr std::string_view suffix = ".timeline.xdef.json";
// A timeline's name in a directory's design: its file's name without the suffix.
std::string stem_of(const std::filesystem::path& file) {
    const std::string name = utf8(file.filename());
    return name.ends_with(suffix) ? name.substr(0, name.size() - suffix.size()) : name;
}
// A text's hash as `left` says it: 16 hexadecimal digits.
std::string hash_text(std::string_view text) { return std::format("{:016x}", mlibs::hash::fnv1a(text)); }
// Seconds to the nearest frame of the timeline's rate: what an editor's field writes, made exact.
mlibs::time::Flicks to_frame(double seconds, mlibs::time::Rate rate) {
    const mlibs::time::Flicks raw = mlibs::time::from_seconds(std::max(0.0, seconds)), frame = rate.frame_length();
    return frame > 0 ? (raw + frame / 2) / frame * frame : raw;
}

void check(Answer& answer, const std::filesystem::path& file) {
    auto opened = open(file);
    if (!opened) return unopened(answer, opened.error());
    const auto broken = tl::check(opened->timeline);
    Json out = summary(opened->timeline);
    out["ok"] = broken.empty();
    if (!broken.empty()) out["problems"] = broken;
    answer.data(out.dump());
    if (!broken.empty()) answer.fail(openas::error_code::invalid_argument, "the timeline reads but does not hold together: its problems are listed");
}

void at(Answer& answer, const std::filesystem::path& file, const Request& request) {
    const auto when = request["time"].text();
    if (!when) return wrong(answer, "timeline.at takes --time T");
    auto opened = open(file);
    if (!opened) return unopened(answer, opened.error());
    const auto& t = opened->timeline;
    const auto time = tl::parse_time(*when, t.rate);
    if (!time) return wrong(answer, std::format("`{}` is not a time (90f, 1.5s, 250ms, 123fl)", *when));
    std::vector<tl::Playing> now;
    tl::playing(t, *time, now);
    Json list = Json::array();
    for (const auto& p : now) {
        const auto& clip = t.tracks[p.track].clips[p.clip];
        list.push_back({{"track", t.tracks[p.track].name}, {"clip", clip.name}, {"source", clip.source}, {"source_at", tl::time_text(p.source, t.rate)}, {"level", p.level}});
    }
    answer.data(Json{{"ok", true}, {"time", tl::time_text(*time, t.rate)}, {"playing", std::move(list)}}.dump());
}

void edit(Answer& answer, const std::filesystem::path& file, const Request& request) {
    auto opened = open(file);
    if (!opened) return unopened(answer, opened.error());
    auto& t = opened->timeline;
    const std::string kind = request["edit"].text().value_or("");
    const auto track = index_of(request["track"]), clip = index_of(request["clip"]), to_track = index_of(request["to_track"]);
    const bool dry_run = request["dry_run"].boolean().value_or(false);
    if (!track || !clip) return wrong(answer, "an edit names its --track and --clip (indices from 0)");
    if (*track >= t.tracks.size() || *clip >= t.tracks[*track].clips.size()) return failed(answer, std::format("no clip {} on track {}", *clip, *track));
    const auto time = [&](std::string_view key) -> std::expected<mlibs::time::Flicks, std::string> {
        if (const auto seconds = request[std::format("{}_seconds", key)].number()) {
            if (!std::isfinite(*seconds) || *seconds < 0) return std::unexpected(std::format("--{}_seconds is a time in seconds, 0 or more", key));
            return to_frame(*seconds, t.rate);
        }
        const auto text = request[key].text();
        if (!text) return std::unexpected(std::format("{} takes --{} (or --{}_seconds)", kind, key, key));
        const auto parsed = tl::parse_time(*text, t.rate);
        if (!parsed) return std::unexpected(std::format("`{}` is not a time (90f, 1.5s, 250ms, 123fl)", *text));
        return *parsed;
    };
    std::expected<tl::Change, tl::EditFailure> change = std::unexpected(tl::EditFailure{tl::EditError::unknown_step, "no edit"});
    if (kind == "split") {
        const auto when = time("at");
        if (!when) return wrong(answer, when.error());
        change = tl::split(t, *track, *clip, *when);
    } else if (kind == "trim") {
        const auto when = time("at");
        const auto length = time("length");
        if (!when) return wrong(answer, when.error());
        if (!length) return wrong(answer, length.error());
        change = tl::trim(t, *track, *clip, *when, *length);
    } else if (kind == "move") {
        const auto when = time("at");
        if (!when) return wrong(answer, when.error());
        change = tl::move(t, *track, *clip, to_track.value_or(*track), *when);
    } else if (kind == "remove") {
        change = tl::remove(t, *track, *clip);
    } else if (kind == "ripple-remove") {
        change = tl::ripple_remove(t, *track, *clip);
    } else {
        return wrong(answer, std::format("no edit `{}` (split, trim, move, remove, ripple-remove)", kind));
    }
    if (!change) return failed(answer, change.error().text());
    auto undone = tl::apply(t, *change);
    if (!undone) return failed(answer, undone.error().text());
    const std::string after = tl::write_timeline(t);
    Json out{{"ok", true}, {"edit", change->what}, {"dry_run", dry_run}, {"timeline", summary(t)}};
    if (dry_run) return answer.data(out.dump());
    // The text before, kept: `timeline.undo` puts it back.
    const auto history = history_of(file);
    std::vector<std::string> lines;
    if (auto old = os::fs::read(history)) {
        std::istringstream in(*old);
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) lines.push_back(line);
    }
    lines.push_back(Json{{"edit", change->what}, {"before", opened->text}}.dump());
    if (lines.size() > history_kept) lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(history_kept));
    std::string kept;
    for (const auto& line : lines) kept += line + "\n";
    if (!os::fs::write_atomic(history, kept)) return failed(answer, std::format("cannot keep the history in {}", utf8(history)));
    if (!os::fs::write_atomic(file, after)) return failed(answer, std::format("cannot write {}", utf8(file)));
    // What changed, by the clip's address, and how it is taken back for whoever made it: the text before, put back
    // only while the file is what this edit left.
    const std::string clip_at = std::format("{}/{}/{}", stem_of(file), *track, *clip);
    answer.changed(clip_at, kind == "move" ? "at" : kind == "trim" ? "length" : "", kind == "remove" || kind == "ripple-remove" ? "remove" : "set");
    const Json restore{{"op", "timeline.restore"}, {"file", request["file"].text().value_or(utf8(file))}, {"text", opened->text}, {"left", hash_text(after)}};
    answer.undo(restore.dump());
    out["undo"] = restore;
    answer.data(out.dump());
}

void restore(Answer& answer, const std::filesystem::path& file, const Request& request) {
    const auto text = request["text"].text();
    const auto left = request["left"].text();
    if (!text || !left) return wrong(answer, "timeline.restore takes --text (the text before) and --left (the hash of what the edit left)");
    auto now = os::fs::read(file);
    if (!now) return failed(answer, std::format("cannot read {}: {}", utf8(file), now.error().message()));
    if (hash_text(*now) != *left)
        return answer.fail(openas::error_code::stale, std::format("{} changed since that edit: putting its text back would undo what came after", utf8(file)),
                           openas::exit_code::failed,
                           std::format("[{}]", meng::agent::way_out("the timeline as it is now", Json{{"op", "timeline.check"}, {"file", request["file"].text().value_or("")}}.dump())));
    if (auto read = tl::read_timeline(*text, utf8(file.filename())); !read) return wrong(answer, "the text given does not read as a timeline");
    if (!os::fs::write_atomic(file, *text)) return failed(answer, std::format("cannot write {}", utf8(file)));
    answer.changed(stem_of(file), "", "set");
    answer.undo(Json{{"op", "timeline.restore"}, {"file", request["file"].text().value_or("")}, {"text", *now}, {"left", hash_text(*text)}}.dump());
    answer.data(Json{{"ok", true}, {"restored", utf8(file.filename())}}.dump());
}

void undo(Answer& answer, const std::filesystem::path& file) {
    const auto history = history_of(file);
    auto old = os::fs::read(history);
    std::vector<std::string> lines;
    if (old) {
        std::istringstream in(*old);
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) lines.push_back(line);
    }
    if (lines.empty()) return failed(answer, "nothing to take back: no edit made by this command is kept");
    const Json last = Json::parse(lines.back(), nullptr, false);
    if (last.is_discarded() || !last.contains("before") || !last["before"].is_string()) return failed(answer, std::format("{} is damaged", utf8(history)));
    lines.pop_back();
    std::string kept;
    for (const auto& line : lines) kept += line + "\n";
    if (!os::fs::write_atomic(file, last["before"].get<std::string>()) || !os::fs::write_atomic(history, kept)) return failed(answer, std::format("cannot write {}", utf8(file)));
    answer.data(Json{{"ok", true}, {"undone", last.value("edit", std::string())}, {"left", lines.size()}}.dump());
}

}  // namespace

meng::agent::control::Guide Timelines::guide() const noexcept {
    return ::hanim::timeline::tool::guide;  // the catalog's: its doc and its tasks
}

std::filesystem::path Timelines::file_of(std::string_view given) const {
    std::filesystem::path file = os::fs::from_utf8(given);
    if (!directory_.empty() && file.is_relative()) file = directory_ / file;
    return file;
}

void Timelines::operate(std::string_view operation, const Request& request, Answer& answer) {
    const auto file = file_of(request["file"].text().value_or(""));
    if (operation == "timeline.check") return check(answer, file);
    if (operation == "timeline.at") return tool::at(answer, file, request);  // the design's `at` is another
    if (operation == "timeline.edit") return edit(answer, file, request);
    if (operation == "timeline.undo") return undo(answer, file);
    if (operation == "timeline.restore") return restore(answer, file, request);
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the timeline's operations", operation));
}

std::uint64_t Timelines::state_hash() const {
    if (directory_.empty()) return 0;
    std::string all;
    for (const auto& [name, text] : const_cast<Timelines*>(this)->texts()) all += name + '\n' + text;
    return mlibs::hash::fnv1a(all);
}

std::map<std::string, std::string> Timelines::texts() {
    std::map<std::string, std::string> out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error)) {
        const std::string name = utf8(entry.path().filename());
        if (!entry.is_regular_file() || !name.ends_with(suffix)) continue;
        if (auto text = os::fs::read(entry.path())) out.emplace(name, std::move(*text));
    }
    return out;
}

std::expected<std::string, std::string> Timelines::apply(const std::map<std::string, std::string>& texts, Reason) {
    // Each read first: nothing is written unless all do.
    for (const auto& [name, text] : texts) {
        if (!name.ends_with(suffix) || name.contains('/')) return std::unexpected(std::format("{} is not a timeline of this directory", name));
        if (auto read = tl::read_timeline(text, name); !read) return std::unexpected(std::format("{} does not read: {}", name, read.error().front().message));
    }
    Json changed = Json::array(), removed = Json::array();
    for (const auto& [name, text] : this->texts())
        if (!texts.contains(name)) {
            std::error_code error;
            std::filesystem::remove(directory_ / os::fs::from_utf8(name), error);
            removed.push_back(name);
        }
    for (const auto& [name, text] : texts) {
        const auto file = directory_ / os::fs::from_utf8(name);
        if (os::fs::read(file).value_or("") == text) continue;
        if (!os::fs::write_atomic(file, text)) return std::unexpected(std::format("{} not written", name));
        changed.push_back(name);
    }
    return Json{{"changed", changed}, {"removed", removed}}.dump();
}

std::string Timelines::state() { return std::format("{:016x}", state_hash()); }

std::optional<meng::agent::Design::Place> Timelines::place_of(const Request& request) const {
    if (request.op != "timeline.edit" && request.op != "timeline.restore") return std::nullopt;
    const std::string stem = stem_of(file_of(request["file"].text().value_or("")));
    if (request.op == "timeline.restore") return Place{.address = stem, .property = {}};
    const auto track = request["track"].integer(), clip = request["clip"].integer();
    if (!track || !clip) return Place{.address = stem, .property = {}};
    const std::string kind = request["edit"].text().value_or("");
    return Place{.address = std::format("{}/{}/{}", stem, *track, *clip), .property = kind == "move" ? "at" : kind == "trim" ? "length" : ""};
}

namespace {

// A design address read: the timeline's stem, and the track's and clip's indices where given. Error: what is wrong.
struct Where {
    std::string stem;
    std::optional<std::size_t> track, clip;
};
std::expected<Where, std::string> where_of(std::string_view address) {
    Where out;
    std::vector<std::string> parts;
    for (const auto part : std::views::split(address, '/')) parts.emplace_back(part.begin(), part.end());
    if (parts.empty() || parts.size() > 3 || parts.front().empty()) return std::unexpected(std::format("`{}` is no timeline's address (<timeline>/<track>/<clip>)", address));
    out.stem = parts.front();
    const auto number = [](std::string_view text) -> std::optional<std::size_t> {
        std::size_t value = 0;
        if (text.empty() || std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc{}) return std::nullopt;
        return value;
    };
    if (parts.size() > 1 && !(out.track = number(parts[1]))) return std::unexpected(std::format("`{}`: a track by its index", address));
    if (parts.size() > 2 && !(out.clip = number(parts[2]))) return std::unexpected(std::format("`{}`: a clip by its index", address));
    return out;
}

}  // namespace

std::expected<std::vector<meng::agent::DesignNode>, std::string> Timelines::children(std::string_view address) {
    std::vector<meng::agent::DesignNode> out;
    if (address.empty()) {
        for (const auto& [name, text] : texts()) {
            auto read = tl::read_timeline(text, name);
            const std::string stem = name.substr(0, name.size() - suffix.size());
            out.push_back({.address = stem, .kind = "timeline", .label = read ? read->name : stem, .children = read ? read->tracks.size() : 0});
        }
        return out;
    }
    const auto where = where_of(address);
    if (!where) return std::unexpected(where.error());
    auto opened = open(directory_ / os::fs::from_utf8(where->stem + std::string(suffix)));
    if (!opened) return std::unexpected(std::format("no timeline `{}` here (ask `tree`)", where->stem));
    const auto& t = opened->timeline;
    if (!where->track) {
        for (std::size_t index = 0; index < t.tracks.size(); ++index)
            out.push_back({.address = std::format("{}/{}", where->stem, index), .kind = std::string(kind_name(t.tracks[index].kind)), .label = t.tracks[index].name,
                           .children = t.tracks[index].clips.size()});
        return out;
    }
    if (*where->track >= t.tracks.size()) return std::unexpected(std::format("`{}` has no track {}", where->stem, *where->track));
    if (where->clip) return out;  // a clip holds nothing
    const auto& track = t.tracks[*where->track];
    for (std::size_t index = 0; index < track.clips.size(); ++index)
        out.push_back({.address = std::format("{}/{}/{}", where->stem, *where->track, index), .kind = "clip", .label = track.clips[index].name, .children = 0});
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> Timelines::properties(std::string_view address) {
    using meng::agent::ValueType;
    const auto where = where_of(address);
    if (!where) return std::unexpected(where.error());
    const std::string file = where->stem + std::string(suffix);
    auto opened = open(directory_ / os::fs::from_utf8(file));
    if (!opened) return std::unexpected(std::format("no timeline `{}` here (ask `tree`)", where->stem));
    const auto& t = opened->timeline;
    const auto text = [](std::string_view value) { return Json(std::string(value)).dump(); };
    const auto number = [](double value) { return std::format("{}", value); };  // the shortest form that reads back
    if (!where->track)
        return std::vector<meng::agent::DesignProperty>{
            {.name = "name", .type = ValueType::text, .value = text(t.name)},
            {.name = "rate", .type = ValueType::text, .value = text(std::format("{}/{}", t.rate.num, t.rate.den)), .unit = "frames/s"},
            {.name = "length", .type = ValueType::duration, .value = number(mlibs::time::to_seconds(t.duration())), .unit = "s"},
        };
    if (*where->track >= t.tracks.size()) return std::unexpected(std::format("`{}` has no track {}", where->stem, *where->track));
    const auto& track = t.tracks[*where->track];
    if (!where->clip)
        return std::vector<meng::agent::DesignProperty>{
            {.name = "name", .type = ValueType::text, .value = text(track.name)},
            {.name = "kind", .type = ValueType::text, .value = text(kind_name(track.kind))},
            {.name = "muted", .type = ValueType::boolean, .value = track.muted ? "true" : "false"},
        };
    if (*where->clip >= track.clips.size()) return std::unexpected(std::format("track {} of `{}` has no clip {}", *where->track, where->stem, *where->clip));
    const auto& clip = track.clips[*where->clip];
    const std::string edit = std::format(R"("op":"timeline.edit","file":{},"track":{},"clip":{})", text(file), *where->track, *where->clip);
    return std::vector<meng::agent::DesignProperty>{
        {.name = "name", .type = ValueType::text, .value = text(clip.name)},
        {.name = "source", .type = ValueType::text, .value = text(clip.source)},
        // Where it starts and how long it is, in seconds (to the nearest frame): a move, a trim.
        {.name = "at", .type = ValueType::duration, .value = number(mlibs::time::to_seconds(clip.at)), .unit = "s", .minimum = 0.0,
         .write = std::format(R"({{{},"edit":"move","at_seconds":{{"$value":{{}}}}}})", edit)},
        {.name = "length", .type = ValueType::duration, .value = number(mlibs::time::to_seconds(clip.length)), .unit = "s", .minimum = 0.0,
         .write = std::format(R"({{{},"edit":"trim","at_seconds":{},"length_seconds":{{"$value":{{}}}}}})", edit, mlibs::time::to_seconds(clip.at))},
    };
}

std::expected<meng::agent::DesignTime, std::string> Timelines::time(std::string_view at) {
    const auto where = where_of(at);
    if (!where) return std::unexpected(at.empty() ? std::string("the timelines' time is each one's: name one (`<timeline>`)") : where.error());
    const std::string file = where->stem + std::string(suffix);
    auto opened = open(directory_ / os::fs::from_utf8(file));
    if (!opened) return std::unexpected(std::format("no timeline `{}` here (ask `tree`)", where->stem));
    const auto& t = opened->timeline;
    meng::agent::DesignTime out{.duration = mlibs::time::to_seconds(t.duration()), .rate = static_cast<double>(t.rate.num) / static_cast<double>(t.rate.den), .markers = {}, .spans = {}};
    for (const auto& marker : t.markers) out.markers.push_back({.name = marker.name, .time = mlibs::time::to_seconds(marker.at)});
    for (std::size_t track = 0; track < t.tracks.size(); ++track)
        for (std::size_t clip = 0; clip < t.tracks[track].clips.size(); ++clip) {
            const auto& one = t.tracks[track].clips[clip];
            out.spans.push_back({.address = std::format("{}/{}/{}", where->stem, track, clip),
                                 .label = std::format("{} · {}", t.tracks[track].name, one.name),
                                 .start = mlibs::time::to_seconds(one.at),
                                 .end = mlibs::time::to_seconds(one.end()),
                                 .write = std::format(R"({{"op":"timeline.edit","file":{},"track":{},"clip":{},"edit":"trim","at_seconds":{},"length_seconds":{{"$value":{{}}}}}})",
                                                      Json(file).dump(), track, clip, mlibs::time::to_seconds(one.at))});
        }
    return out;
}

}  // namespace hanim::timeline::tool
