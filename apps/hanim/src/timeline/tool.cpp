// hanim.timeline.tool: the subject `timeline` — what the `hanim` command runs beside `document`.
module hanim.timeline.tool;

import std;
import openas;
import hanim.core;
import hanim.timeline;
import mlibs.time;
import mlibs.json;
import mcpplibs.os;
import meng.agent.documents;
import mlibs.hash;
import nlohmann.json;

namespace hanim::timeline::tool {

namespace {

namespace tl = hanim::timeline;
namespace os = mcpplibs::os;
namespace documents = meng::agent::documents;
using Json = nlohmann::json;
using meng::agent::Answer;
using meng::agent::Request;

constexpr std::size_t history_kept = 64;
constexpr std::string_view caption_source = "caption";  // such a clip's name is its words (hanim.timeline's cuts)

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

// ── Names ───────────────────────────────────────────────────────────────

// The names tracks and clips go by in addresses and requests, in the timeline's order: each its own.
struct Names {
    std::vector<std::string>              tracks;
    std::vector<std::vector<std::string>> clips;
};

// `given` each made its own, in order: an empty one is `fallback`'s, one used before gets a number. A name written
// once stays with whoever has it.
std::vector<std::string> own_names(const std::vector<std::pair<std::string, std::string>>& given) {
    std::set<std::string, std::less<>> written, taken;
    for (const auto& [name, fallback] : given)
        if (!name.empty()) written.insert(name);
    std::vector<std::string> out;
    out.reserve(given.size());
    for (const auto& [name, fallback] : given) {
        std::string made = name.empty() ? fallback : name;
        if (taken.contains(made) || (name.empty() && written.contains(made))) {
            const std::string base = std::move(made);
            for (std::size_t number = 2;; ++number) {
                made = std::format("{} ({})", base, number);
                if (!taken.contains(made) && !written.contains(made)) break;
            }
        }
        taken.insert(made);
        out.push_back(std::move(made));
    }
    return out;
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
std::optional<tl::Kind> kind_of(std::string_view name) {
    for (const tl::Kind kind : {tl::Kind::video, tl::Kind::audio, tl::Kind::animation, tl::Kind::events})
        if (kind_name(kind) == name) return kind;
    return std::nullopt;
}

// What a clip without a name is called: its source's file without the folders and the suffix.
std::string named_after(std::string_view source) {
    if (const auto slash = source.find_last_of('/'); slash != std::string_view::npos) source.remove_prefix(slash + 1);
    source = source.substr(0, source.find('.'));
    return source.empty() ? std::string("clip") : std::string(source);
}

// The names of `timeline`, written into it where it had none of its own: the next edit writes them to the file. A
// caption's name is its words, which stay as they are: only its address is made its own.
Names name_all(tl::Timeline& timeline) {
    Names out;
    std::vector<std::pair<std::string, std::string>> given;
    for (const tl::Track& track : timeline.tracks) given.emplace_back(track.name, kind_name(track.kind));
    out.tracks = own_names(given);
    for (std::size_t index = 0; index < timeline.tracks.size(); ++index) {
        tl::Track& track = timeline.tracks[index];
        track.name = out.tracks[index];
        given.clear();
        for (const tl::Clip& clip : track.clips) given.emplace_back(clip.name, named_after(clip.source));
        out.clips.push_back(own_names(given));
        for (std::size_t clip = 0; clip < track.clips.size(); ++clip)
            if (track.clips[clip].source != caption_source) track.clips[clip].name = out.clips.back()[clip];
    }
    return out;
}

// A name as one part of an address: `/`, `%` and a line break written `%XX`.
std::string part_of(std::string_view name) {
    std::string out;
    for (const char c : name)
        if (c == '/' || c == '%' || c == '\n') out += std::format("%{:02X}", static_cast<unsigned char>(c));
        else out += c;
    return out;
}
std::string name_of(std::string_view part) {
    std::string out;
    for (std::size_t at = 0; at < part.size(); ++at) {
        unsigned value = 0;
        if (part[at] == '%' && at + 2 < part.size() && std::from_chars(part.data() + at + 1, part.data() + at + 3, value, 16).ptr == part.data() + at + 3) {
            out += static_cast<char>(value);
            at += 2;
        } else {
            out += part[at];
        }
    }
    return out;
}
std::string row_address(std::string_view stem, const Names& names, std::size_t track) { return std::format("{}/{}", stem, part_of(names.tracks[track])); }
std::string clip_address(std::string_view stem, const Names& names, std::size_t track, std::size_t clip) {
    return std::format("{}/{}", row_address(stem, names, track), part_of(names.clips[track][clip]));
}

// Which of `names` `given` means: a name, else the last part of an address, else an index from 0.
std::optional<std::size_t> which(std::string_view given, std::span<const std::string> names) {
    const auto found = [&](std::string_view name) -> std::optional<std::size_t> {
        const auto at = std::ranges::find(names, name);
        return at == names.end() ? std::nullopt : std::optional(static_cast<std::size_t>(at - names.begin()));
    };
    if (const auto named = found(given)) return named;
    if (const auto slash = given.find_last_of('/'); slash != std::string_view::npos) return found(name_of(given.substr(slash + 1)));
    std::size_t index = 0;
    const auto read = std::from_chars(given.data(), given.data() + given.size(), index);
    if (given.empty() || read.ec != std::errc{} || read.ptr != given.data() + given.size() || index >= names.size()) return std::nullopt;
    return index;
}
std::optional<std::size_t> which(const mlibs::json::Node& given, std::span<const std::string> names) {
    if (const auto text = given.text()) return which(*text, names);
    const auto index = given.integer();
    if (!index || *index < 0 || static_cast<std::size_t>(*index) >= names.size()) return std::nullopt;
    return static_cast<std::size_t>(*index);
}

// A word as it was given: its text, or a number as it is written (a command line reads `2024` as one).
std::optional<std::string> word(const mlibs::json::Node& given) {
    if (const auto text = given.text()) return std::string(*text);
    if (given.number()) return given.dump();
    return std::nullopt;
}

struct Opened {
    std::string text;
    tl::Timeline timeline;
    Names names;
};
std::expected<Opened, Json> open(const documents::Writes* writes, const std::filesystem::path& file) {
    auto text = documents::read_through(writes, file);
    if (!text) return std::unexpected(Json{{"ok", false}, {"error", std::format("cannot read {}: {}", utf8(file), text.error())}});
    auto read = tl::read_timeline(*text, utf8(file.filename()));
    if (!read) {
        Json problems = Json::array();
        for (const auto& p : read.error())
            problems.push_back({{"line", p.line}, {"column", p.column}, {"at", p.at}, {"message", p.message}, {"hint", p.hint}});
        return std::unexpected(Json{{"ok", false}, {"problems", std::move(problems)}});
    }
    Opened out{std::move(*text), std::move(*read), {}};
    out.names = name_all(out.timeline);
    return out;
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
double seconds_of(mlibs::time::Flicks t) { return mlibs::time::to_seconds(t); }
std::string number_text(double value) { return std::format("{}", value); }  // the shortest form that reads back

void check(Answer& answer, const documents::Writes* writes, const std::filesystem::path& file) {
    auto opened = open(writes, file);
    if (!opened) return unopened(answer, opened.error());
    const auto broken = tl::check(opened->timeline);
    Json out = summary(opened->timeline);
    out["ok"] = broken.empty();
    if (!broken.empty()) out["problems"] = broken;
    answer.data(out.dump());
    if (!broken.empty()) answer.fail(openas::error_code::invalid_argument, "the timeline reads but does not hold together: its problems are listed");
}

void at(Answer& answer, const documents::Writes* writes, const std::filesystem::path& file, const Request& request) {
    const auto when = request["time"].text();
    if (!when) return wrong(answer, "timeline.at takes --time T");
    auto opened = open(writes, file);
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

// A property's keys as the design gives them: [[seconds, value], [seconds, value, ease], …] over the clip's own time,
// the ease the one to the next key (none: linear; "hold": the value kept until the next).
Json keys_json(const hanim::Track<double>& keys) {
    Json out = Json::array();
    for (const auto& key : keys.keys()) {
        Json one = Json::array({key.time.count(), key.value});
        if (key.hold) one.push_back("hold");
        else if (const std::string ease = hanim::to_string(key.ease); ease != "linear") one.push_back(ease);
        out.push_back(std::move(one));
    }
    return out;
}
std::expected<hanim::Track<double>, std::string> keys_of(const mlibs::json::Node& given) {
    if (!given.is_array()) return std::unexpected(std::string("`keys` is a list of [seconds, value] or [seconds, value, ease]"));
    hanim::Track<double> out;
    double last = 0;
    for (const auto& key : given.items()) {
        const auto parts = key.items();
        const auto at = parts.size() >= 2 ? parts[0].number() : std::nullopt;
        const auto value = parts.size() >= 2 ? parts[1].number() : std::nullopt;
        if (!key.is_array() || parts.size() > 3 || !at || !value || !std::isfinite(*at) || !std::isfinite(*value) || *at < 0)
            return std::unexpected(std::format("a key is [seconds, value] or [seconds, value, ease], its time 0 or more: not {}", key.dump()));
        if (*at < last) return std::unexpected(std::format("the keys are in order of their times: {} after {}", *at, last));
        last = *at;
        const std::string ease = parts.size() == 3 ? parts[2].text().value_or("") : std::string("linear");
        if (ease == "hold") {
            out.hold(hanim::seconds{*at}, *value);
            continue;
        }
        const auto parsed = hanim::parse_ease(ease);
        if (!parsed || !parsed->valid()) return std::unexpected(std::format("`{}` is not an ease (linear, out_cubic, cubic-bezier(0.2, 0, 0, 1), hold)", ease));
        out.key(hanim::seconds{*at}, *value, *parsed);
    }
    return out;
}

// ── Edits ───────────────────────────────────────────────────────────────

// A time an edit is given: `key` as a time of the timeline's, or `key_seconds` as a number.
std::expected<mlibs::time::Flicks, std::string> time_of(const Request& request, std::string_view key, const tl::Timeline& t) {
    if (const auto seconds = request[std::format("{}_seconds", key)].number()) {
        if (!std::isfinite(*seconds) || *seconds < 0) return std::unexpected(std::format("--{}_seconds is a time in seconds, 0 or more", key));
        return to_frame(*seconds, t.rate);
    }
    const auto text = request[key].text();
    if (!text) return std::unexpected(std::format("{} takes --{} (or --{}_seconds)", request["edit"].text().value_or("the edit"), key, key));
    const auto parsed = tl::parse_time(*text, t.rate);
    if (!parsed) return std::unexpected(std::format("`{}` is not a time (90f, 1.5s, 250ms, 123fl)", *text));
    return *parsed;
}

// What an edit changed: told in its answer, and what an act shows.
struct Changed {
    std::string address, property, kind, value;  // the value as JSON
};
// An edit made on the timeline: what it says of itself, and what it changed.
struct Made {
    std::string          what;
    std::vector<Changed> changes;
};
using Edited = std::expected<Made, std::pair<bool, std::string>>;  // error: an argument wrong (else refused), and why
Edited argument(std::string why) { return std::unexpected(std::pair(true, std::move(why))); }
Edited refused(std::string why) { return std::unexpected(std::pair(false, std::move(why))); }

// The clip of `track` that starts at `at` (clips on a track do not overlap).
std::size_t starting(const tl::Track& track, mlibs::time::Flicks at) {
    return static_cast<std::size_t>(std::ranges::find(track.clips, at, &tl::Clip::at) - track.clips.begin());
}

Edited edit_clip(Opened& opened, const std::string& stem, std::string_view kind, const Request& request, std::size_t track, std::size_t clip) {
    tl::Timeline& t = opened.timeline;
    const tl::Clip was = t.tracks[track].clips[clip];
    const std::string address = clip_address(stem, opened.names, track, clip);
    std::expected<tl::Change, tl::EditFailure> change = std::unexpected(tl::EditFailure{tl::EditError::unknown_step, "no edit"});
    std::size_t to = track;
    mlibs::time::Flicks starts = was.at, when = 0;
    if (kind == "split") {
        const auto at = time_of(request, "at", t);
        if (!at) return argument(at.error());
        when = *at;
        change = tl::split(t, track, clip, when);
    } else if (kind == "trim") {
        const auto at = time_of(request, "at", t);
        if (!at) return argument(at.error());
        // Its new length, or where it ends: as its beginning is dragged, the end stays.
        std::expected<mlibs::time::Flicks, std::string> length = 0;
        if (request["end_seconds"]) {
            const auto end = time_of(request, "end", t);
            if (!end) return argument(end.error());
            length = *end - *at;
        } else {
            length = time_of(request, "length", t);
        }
        if (!length) return argument(length.error());
        starts = *at;
        change = tl::trim(t, track, clip, starts, *length);
        if (change) starts = change->steps.front().clip.at;  // later than asked where its source begins later
    } else if (kind == "stretch") {
        const auto length = time_of(request, "length", t);
        if (!length) return argument(length.error());
        if (request["at"] || request["at_seconds"]) {
            const auto at = time_of(request, "at", t);
            if (!at) return argument(at.error());
            starts = *at;
        }
        change = tl::stretch(t, track, clip, starts, *length);
    } else if (kind == "move") {
        const auto at = time_of(request, "at", t);
        if (!at) return argument(at.error());
        if (const auto given = request["to_track"]) {
            const auto found = which(given, opened.names.tracks);
            if (!found) return refused(std::format("no track {} to move it to", given.dump()));
            to = *found;
        }
        starts = *at;
        change = tl::move(t, track, clip, to, starts);
    } else if (kind == "remove") {
        change = tl::remove(t, track, clip);
    } else if (kind == "ripple-remove") {
        change = tl::ripple_remove(t, track, clip);
    } else {
        const auto property = request["property"].text();
        if (!property || property->empty()) return argument("`keys` names the clip's `property` (opacity, x, …) and gives its `keys`");
        auto keys = keys_of(request["keys"]);
        if (!keys) return argument(keys.error());
        change = tl::set_keys(t, track, clip, *property, std::move(*keys));
    }
    if (!change) return refused(change.error().text());
    // The clips a ripple moves back, by the names they have now.
    std::vector<std::pair<std::string, mlibs::time::Flicks>> follow;
    if (kind == "ripple-remove")
        for (std::size_t later = clip + 1; later < t.tracks[track].clips.size(); ++later)
            follow.emplace_back(clip_address(stem, opened.names, track, later), t.tracks[track].clips[later].at - was.length);
    auto undone = tl::apply(t, *change);
    if (!undone) return refused(undone.error().text());
    opened.names = name_all(t);
    Made made{change->what, {}};
    const auto said = [&](std::string_view at, std::string_view property, mlibs::time::Flicks value) {
        made.changes.push_back({std::string(at), std::string(property), "set", number_text(seconds_of(value))});
    };
    if (kind == "remove" || kind == "ripple-remove") {
        made.changes.push_back({address, "", "remove", ""});
        for (const auto& [later, at] : follow) said(later, "at", at);
        return made;
    }
    if (kind == "split") {
        made.changes.push_back({clip_address(stem, opened.names, track, starting(t.tracks[track], when)), "", "insert", ""});  // the new half
        said(address, "length", when - was.at);
        return made;
    }
    if (kind == "keys") {
        const std::string name(request["property"].text().value_or(""));
        const auto& keyed = t.tracks[track].clips[clip];
        const auto found = std::ranges::find(keyed.properties, name, &tl::Property::name);
        const std::string now = name == "speed" ? keys_json(keyed.speed_keys).dump()
                                : found == keyed.properties.end() ? std::string("[]") : keys_json(found->keys).dump();
        made.changes.push_back({address, "keys." + name, "set", now});
        return made;
    }
    const std::size_t now = starting(t.tracks[to], starts);
    const tl::Clip& is = t.tracks[to].clips[now];
    const std::string moved = clip_address(stem, opened.names, to, now);
    // Gone to another place in the structure: a move of where it was, the value where it is now.
    if (moved != address) made.changes.push_back({address, "", "move", Json(moved).dump()});
    if (is.at != was.at) said(moved, "at", is.at);
    if (is.length != was.length) said(moved, "length", is.length);
    if (is.speed != was.speed) made.changes.push_back({moved, "speed", "set", number_text(is.speed)});
    if (const std::string curve = keys_json(is.speed_keys).dump(); curve != keys_json(was.speed_keys).dump()) made.changes.push_back({moved, "keys.speed", "set", curve});
    if (made.changes.empty()) said(moved, "at", is.at);
    return made;
}

std::string markers_json(const tl::Timeline& t) {
    Json out = Json::array();
    for (const auto& marker : t.markers) out.push_back({{"name", marker.name}, {"at", seconds_of(marker.at)}});
    return out.dump();
}
void order_markers(tl::Timeline& t) { std::ranges::stable_sort(t.markers, {}, &tl::Marker::at); }

// The markers' edits: the whole timeline's, so what changes is the timeline's `markers`.
Edited edit_markers(Opened& opened, const std::string& stem, std::string_view kind, const Request& request) {
    tl::Timeline& t = opened.timeline;
    Made made;
    if (kind == "add-marker") {
        const auto name = word(request["name"]);
        if (!name || name->empty()) return argument("`add-marker` takes its `name` and `at`");
        const auto at = time_of(request, "at", t);
        if (!at) return argument(at.error());
        tl::Marker marker{.at = *at, .name = *name};
        if (const auto given = request["kind"].text()) {
            constexpr std::array<std::string_view, 5> kinds{"cue", "beat", "onset", "word", "chapter"};
            const auto found = std::ranges::find(kinds, *given);
            if (found == kinds.end()) return argument(std::format("`{}` is no marker's kind (cue, beat, onset, word, chapter)", *given));
            marker.kind = static_cast<tl::MarkerKind>(found - kinds.begin());
        }
        made.what = std::format("mark `{}` at {}s", marker.name, seconds_of(marker.at));
        t.markers.push_back(std::move(marker));
    } else {
        std::vector<std::string> names;
        for (const auto& marker : t.markers) names.push_back(marker.name);
        const auto found = which(request["marker"], names);
        if (!found) return refused(std::format("no marker {}", request["marker"] ? request["marker"].dump() : std::string("is named")));
        tl::Marker& marker = t.markers[*found];
        if (kind == "remove-marker") {
            made.what = std::format("unmark `{}`", marker.name);
            t.markers.erase(t.markers.begin() + static_cast<std::ptrdiff_t>(*found));
        } else {
            const auto at = time_of(request, "at", t);
            if (!at) return argument(at.error());
            made.what = std::format("move the marker `{}` to {}s", marker.name, seconds_of(*at));
            marker.at = *at;
        }
    }
    order_markers(t);
    made.changes.push_back({stem, "markers", "set", markers_json(t)});
    return made;
}

// `set`: a property of a clip, of a track (no `clip`) or of a marker.
Edited edit_property(Opened& opened, const std::string& stem, const Request& request) {
    tl::Timeline& t = opened.timeline;
    const std::string property(request["property"].text().value_or(""));
    const auto value = request["value"];
    if (property.empty() || !value) return argument("`set` names a `property` and gives its `value`");
    const auto words = word(value);
    if (const auto marker = request["marker"]) {
        std::vector<std::string> names;
        for (const auto& one : t.markers) names.push_back(one.name);
        const auto found = which(marker, names);
        if (!found) return refused(std::format("no marker {}", marker.dump()));
        if (property != "name" || !words || words->empty()) return argument("a marker's `name` is set; `move-marker` moves it");
        std::string what = std::format("rename the marker `{}`", t.markers[*found].name);
        t.markers[*found].name = *words;
        return Made{std::move(what), {{stem, "markers", "set", markers_json(t)}}};
    }
    const auto track = which(request["track"], opened.names.tracks);
    if (!track) return refused(std::format("no track {}", request["track"] ? request["track"].dump() : std::string("is named")));
    if (!request["clip"]) {
        tl::Track& one = t.tracks[*track];
        const std::string address = row_address(stem, opened.names, *track);
        if (property == "muted") {
            const auto muted = value.boolean();
            if (!muted) return argument("`muted` is true or false");
            one.muted = *muted;
            return Made{std::format("{} `{}`", *muted ? "mute" : "unmute", one.name), {{address, property, "set", *muted ? "true" : "false"}}};
        }
        if (property != "name") return argument(std::format("a track's `name` and `muted` are set, not `{}`", property));
        if (!words || words->empty()) return argument("`name` is a word or more");
        std::string what = std::format("rename `{}` to `{}`", one.name, *words);
        one.name = *words;
        opened.names = name_all(t);
        Made made{std::move(what), {{address, property, "set", Json(t.tracks[*track].name).dump()}}};
        if (const std::string now = row_address(stem, opened.names, *track); now != address) made.changes.push_back({address, "", "move", Json(now).dump()});
        return made;
    }
    const auto clip = which(request["clip"], opened.names.clips[*track]);
    if (!clip) return refused(std::format("no clip {} on `{}`", request["clip"].dump(), t.tracks[*track].name));
    const std::string address = clip_address(stem, opened.names, *track, *clip);
    tl::Clip changed = t.tracks[*track].clips[*clip];
    std::string said;
    if (property == "name" || property == "words") {
        if (property == "words" && changed.source != caption_source) return argument("`words` are a caption's (a clip whose source is `caption`)");
        if (!words || words->empty()) return argument(std::format("`{}` is a word or more", property));
        changed.name = *words;
    } else if (property == "source") {
        if (!words || words->empty()) return argument("`source` names what the clip plays");
        changed.source = *words;
        said = Json(*words).dump();
    } else if (property == "in") {
        std::optional<mlibs::time::Flicks> into;
        if (const auto seconds = value.number(); seconds && std::isfinite(*seconds) && *seconds >= 0) into = to_frame(*seconds, t.rate);
        else if (const auto text = value.text()) into = tl::parse_time(*text, t.rate) ? std::optional(*tl::parse_time(*text, t.rate)) : std::nullopt;
        if (!into) return argument("`in` is a time of the source's, 0 or more");
        changed.in = *into;
        said = number_text(seconds_of(*into));
    } else if (property == "speed") {
        const auto speed = value.number();
        if (!speed || !std::isfinite(*speed) || *speed == 0) return argument("`speed` is a number other than 0");
        changed.speed = *speed;
        changed.speed_keys = {};  // one speed, in place of a curve
        said = number_text(*speed);
    } else {
        return argument(std::format("a clip's `name`, `source`, `in`, `speed` and `words` are set, not `{}`", property));
    }
    std::string what = std::format("set `{}` of `{}`", property, t.tracks[*track].clips[*clip].name);
    if (auto applied = tl::apply(t, {what, {{tl::Step::Kind::replace, *track, *clip, std::move(changed)}}}); !applied) return refused(applied.error().text());
    opened.names = name_all(t);
    if (said.empty()) said = Json(t.tracks[*track].clips[*clip].name).dump();
    Made made{std::move(what), {{address, property, "set", std::move(said)}}};
    if (const std::string now = clip_address(stem, opened.names, *track, *clip); now != address) made.changes.push_back({address, "", "move", Json(now).dump()});
    return made;
}

// What adds or takes a clip or a track.
Edited edit_structure(Opened& opened, const std::string& stem, std::string_view kind, const Request& request) {
    tl::Timeline& t = opened.timeline;
    if (kind == "add-track") {
        tl::Track added{.name = word(request["name"]).value_or(""), .kind = tl::Kind::video, .muted = false, .clips = {}};
        if (const auto given = request["kind"].text()) {
            const auto found = kind_of(*given);
            if (!found) return argument(std::format("`{}` is no track's kind (video, audio, animation, events)", *given));
            added.kind = *found;
        }
        t.tracks.push_back(std::move(added));
        opened.names = name_all(t);
        const std::size_t index = t.tracks.size() - 1;
        return Made{std::format("add the track `{}`", t.tracks[index].name), {{row_address(stem, opened.names, index), "", "insert", ""}}};
    }
    const auto track = which(request["track"], opened.names.tracks);
    if (!track) return refused(std::format("no track {}", request["track"] ? request["track"].dump() : std::string("is named")));
    if (kind == "remove-track") {
        Made made{std::format("remove the track `{}`", t.tracks[*track].name), {{row_address(stem, opened.names, *track), "", "remove", ""}}};
        t.tracks.erase(t.tracks.begin() + static_cast<std::ptrdiff_t>(*track));
        opened.names = name_all(t);
        return made;
    }
    const auto source = word(request["source"]);
    if (!source || source->empty()) return argument("`add` takes the `source` the clip plays, `at` and `length`");
    const auto at = time_of(request, "at", t);
    if (!at) return argument(at.error());
    const auto length = time_of(request, "length", t);
    if (!length) return argument(length.error());
    tl::Clip added{.name = word(request["name"]).value_or(""), .source = *source, .at = *at, .length = *length};
    auto change = tl::insert(t, *track, std::move(added));
    if (!change) return refused(change.error().text());
    if (auto applied = tl::apply(t, *change); !applied) return refused(applied.error().text());
    opened.names = name_all(t);
    return Made{change->what, {{clip_address(stem, opened.names, *track, starting(t.tracks[*track], *at)), "", "insert", ""}}};
}

void edit(Answer& answer, documents::Writes* writes, const std::filesystem::path& file, const Request& request) {
    auto opened = open(writes, file);
    if (!opened) return unopened(answer, opened.error());
    auto& t = opened->timeline;
    const std::string kind = request["edit"].text().value_or("");
    const bool dry_run = request["dry_run"].boolean().value_or(false);
    const std::string stem = stem_of(file);
    const auto made = [&]() -> Edited {
        if (kind == "set") return edit_property(*opened, stem, request);
        if (kind == "add" || kind == "add-track" || kind == "remove-track") return edit_structure(*opened, stem, kind, request);
        if (kind == "add-marker" || kind == "move-marker" || kind == "remove-marker") return edit_markers(*opened, stem, kind, request);
        if (!std::ranges::contains(std::array<std::string_view, 7>{"split", "trim", "stretch", "move", "remove", "ripple-remove", "keys"}, kind))
            return argument(std::format("no edit `{}` (set, split, trim, move, stretch, remove, ripple-remove, keys, add, add-track, remove-track, add-marker, move-marker, remove-marker)", kind));
        if (!request["track"] || !request["clip"]) return argument("an edit of a clip names its --track and --clip (each a name, or an index from 0)");
        const auto track = which(request["track"], opened->names.tracks);
        const auto clip = track ? which(request["clip"], opened->names.clips[*track]) : std::nullopt;
        if (!clip) return refused(std::format("no clip {} on track {}", request["clip"].dump(), request["track"].dump()));
        return edit_clip(*opened, stem, kind, request, *track, *clip);
    }();
    if (!made) return made.error().first ? wrong(answer, made.error().second) : failed(answer, made.error().second);
    const std::string after = tl::write_timeline(t);
    Json out{{"ok", true}, {"edit", made->what}, {"dry_run", dry_run}, {"timeline", summary(t)}};
    if (dry_run) return answer.data(out.dump());
    // The text before, kept: `timeline.undo` puts it back.
    const auto history = history_of(file);
    std::vector<std::string> lines;
    if (auto old = documents::read_through(writes, history)) {
        std::istringstream in(*old);
        for (std::string line; std::getline(in, line);)
            if (!line.empty()) lines.push_back(line);
    }
    lines.push_back(Json{{"edit", made->what}, {"before", opened->text}}.dump());
    if (lines.size() > history_kept) lines.erase(lines.begin(), lines.end() - static_cast<std::ptrdiff_t>(history_kept));
    std::string kept;
    for (const auto& line : lines) kept += line + "\n";
    if (!documents::write_through(writes, history, kept)) return failed(answer, std::format("cannot keep the history in {}", utf8(history)));
    if (!documents::write_through(writes, file, after)) return failed(answer, std::format("cannot write {}", utf8(file)));
    // What changed, by address and value, and how it is taken back for whoever made it: the text before, put back
    // only while the file is what this edit left.
    for (const Changed& one : made->changes) answer.changed(one.address, one.property, one.kind, one.value);
    const Json restore{{"op", "timeline.restore"}, {"file", request["file"].text().value_or(utf8(file))}, {"text", opened->text}, {"left", hash_text(after)}};
    answer.undo(restore.dump());
    out["undo"] = restore;
    answer.data(out.dump());
}

void restore(Answer& answer, documents::Writes* writes, const std::filesystem::path& file, const Request& request) {
    const auto text = request["text"].text();
    const auto left = request["left"].text();
    if (!text || !left) return wrong(answer, "timeline.restore takes --text (the text before) and --left (the hash of what the edit left)");
    auto now = documents::read_through(writes, file);
    if (!now) return failed(answer, std::format("cannot read {}: {}", utf8(file), now.error()));
    if (hash_text(*now) != *left)
        return answer.fail(openas::error_code::stale, std::format("{} changed since that edit: putting its text back would undo what came after", utf8(file)),
                           openas::exit_code::failed,
                           std::format("[{}]", meng::agent::way_out("the timeline as it is now", Json{{"op", "timeline.check"}, {"file", request["file"].text().value_or("")}}.dump())));
    if (auto read = tl::read_timeline(*text, utf8(file.filename())); !read) return wrong(answer, "the text given does not read as a timeline");
    if (!documents::write_through(writes, file, *text)) return failed(answer, std::format("cannot write {}", utf8(file)));
    answer.changed(stem_of(file), "", "set");
    answer.undo(Json{{"op", "timeline.restore"}, {"file", request["file"].text().value_or("")}, {"text", *now}, {"left", hash_text(*text)}}.dump());
    answer.data(Json{{"ok", true}, {"restored", utf8(file.filename())}}.dump());
}

void undo(Answer& answer, documents::Writes* writes, const std::filesystem::path& file) {
    const auto history = history_of(file);
    auto old = documents::read_through(writes, history);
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
    if (!documents::write_through(writes, file, last["before"].get<std::string>()) || !documents::write_through(writes, history, kept))
        return failed(answer, std::format("cannot write {}", utf8(file)));
    answer.data(Json{{"ok", true}, {"undone", last.value("edit", std::string())}, {"left", lines.size()}}.dump());
}

}  // namespace

meng::agent::control::Guide Timelines::guide() const noexcept {
    return ::hanim::timeline::tool::guide;  // the catalog's: its doc and its tasks
}

Timelines::Timelines(std::filesystem::path directory, Pictures pictures, std::function<void()> look)
    : folder_{.directory = directory.empty() ? std::filesystem::path() : documents::directory_of(std::move(directory)),
              .holds = [](std::string_view name) { return name.ends_with(suffix); }},
      pictures_(std::move(pictures)), look_(std::move(look)) {}

void Timelines::poll() {
    if (look_) look_();
}

void Timelines::write_behind(bool on) {
    // A page has no thread to write on, and needs none: its files are memory, kept by the page's store behind it.
    if constexpr (os::is_emscripten) on = false;
    if (folder_.directory.empty() || on == static_cast<bool>(writes_)) return;
    if (writes_) writes_->flush();
    writes_ = on ? std::make_unique<documents::Writes>() : nullptr;
    folder_.writes = writes_.get();
}

documents::Writes::Waiting Timelines::waiting() const { return writes_ ? writes_->waiting() : documents::Writes::Waiting{}; }

void Timelines::flush() {
    if (writes_) writes_->flush();
}

std::filesystem::path Timelines::file_of(std::string_view given) const {
    std::filesystem::path file = os::fs::from_utf8(given);
    if (folder_.directory.empty() || file.is_absolute()) return file;
    return folder_.takes(given) ? folder_.file(given) : folder_.directory / file;
}

void Timelines::operate(std::string_view operation, const Request& request, Answer& answer) {
    const auto file = file_of(request["file"].text().value_or(""));
    documents::Writes* const writes = writes_.get();
    if (operation == "timeline.check") return check(answer, writes, file);
    if (operation == "timeline.at") return tool::at(answer, writes, file, request);  // the design's `at` is another
    if (operation == "timeline.edit" || operation == "timeline.undo" || operation == "timeline.restore") {
        // A file an earlier write could not keep is written first: failing still, this change waits, saying why.
        if (writes)
            if (auto settled = writes->settle(file.parent_path()); !settled) return failed(answer, settled.error());
        if (operation == "timeline.edit") return edit(answer, writes, file, request);
        if (operation == "timeline.undo") return undo(answer, writes, file);
        return restore(answer, writes, file, request);
    }
    answer.fail(openas::error_code::not_found, std::format("`{}` is not one of the timeline's operations", operation));
}

std::uint64_t Timelines::state_hash() const { return folder_.hash(); }

std::map<std::string, std::string> Timelines::texts() { return folder_.texts(); }

std::expected<std::string, std::string> Timelines::apply(const std::map<std::string, std::string>& texts, Reason) {
    // Each read first: nothing is written unless all do.
    for (const auto& [name, text] : texts) {
        if (!folder_.takes(name)) return std::unexpected(std::format("{} is not a timeline of this directory", name));
        if (auto read = tl::read_timeline(text, name); !read) return std::unexpected(std::format("{} does not read: {}", name, read.error().front().message));
    }
    return folder_.apply(texts);
}

std::string Timelines::state() { return std::format("{:016x}", state_hash()); }

std::optional<meng::agent::Design::Place> Timelines::place_of(const Request& request) const {
    if (request.op != "timeline.edit" && request.op != "timeline.restore") return std::nullopt;
    const auto file = file_of(request["file"].text().value_or(""));
    const std::string stem = stem_of(file);
    if (request.op == "timeline.restore") return Place{.address = stem, .property = {}};
    const std::string kind = request["edit"].text().value_or("");
    if (kind == "add-marker" || kind == "move-marker" || kind == "remove-marker") return Place{.address = stem, .property = "markers"};
    auto opened = open(writes_.get(), file);
    const auto track = opened && request["track"] ? which(request["track"], opened->names.tracks) : std::nullopt;
    if (!track) return Place{.address = stem, .property = {}};
    const tl::Timeline& t = opened->timeline;
    const auto seconds = [&](std::string_view key) -> std::optional<double> {
        const auto given = request[key].number();
        return given && std::isfinite(*given) ? std::optional(*given) : std::nullopt;
    };
    const auto clip = request["clip"] ? which(request["clip"], opened->names.clips[*track]) : std::nullopt;
    if (!clip) {
        Place place{.address = row_address(stem, opened->names, *track), .property = kind == "set" ? std::string(request["property"].text().value_or("")) : std::string(), .reach = {}};
        // A clip to be added holds the stretch it will take.
        if (const auto at = seconds("at_seconds"), length = seconds("length_seconds"); kind == "add" && at && length) place.reach.span = std::array{*at, *at + *length};
        return place;
    }
    const std::string property = kind == "move"                        ? "at"
                                 : kind == "trim" || kind == "stretch" ? "length"
                                 : kind == "keys"                      ? "keys." + std::string(request["property"].text().value_or(""))
                                 : kind == "set"                       ? std::string(request["property"].text().value_or(""))
                                                                       : std::string();
    Place place{.address = clip_address(stem, opened->names, *track, *clip), .property = property, .reach = {}};
    // Its reach: the clip's stretch of the timeline, before the edit and after it, so claims on other stretches of the
    // same track stand beside it.
    const tl::Clip& item = t.tracks[*track].clips[*clip];
    double start = seconds_of(item.at), end = seconds_of(item.end());
    const auto at = seconds("at_seconds");
    if (kind == "move" && at) start = std::min(start, *at), end = std::max(end, *at + seconds_of(item.length));
    if (kind == "trim" && at) {
        const double until = seconds("end_seconds").value_or(*at + seconds("length_seconds").value_or(end - start));
        start = std::min(start, *at), end = std::max(end, until);
    }
    if (kind == "stretch")
        if (const auto length = seconds("length_seconds")) end = std::max(end, at.value_or(start) + *length), start = std::min(start, at.value_or(start));
    place.reach.span = std::array{start, end};
    return place;
}

namespace {

// A design address read: the timeline's stem, and the track's and clip's names where given. Error: what is wrong.
struct Where {
    std::string stem;
    std::optional<std::string> track, clip;
};
std::expected<Where, std::string> where_of(std::string_view address) {
    std::vector<std::string> parts;
    for (const auto part : std::views::split(address, '/')) parts.emplace_back(part.begin(), part.end());
    if (parts.empty() || parts.size() > 3 || std::ranges::any_of(parts, &std::string::empty))
        return std::unexpected(std::format("`{}` is no timeline's address (<timeline>/<track>/<clip>)", address));
    Where out{.stem = parts.front(), .track = {}, .clip = {}};
    if (parts.size() > 1) out.track = name_of(parts[1]);
    if (parts.size() > 2) out.clip = name_of(parts[2]);
    return out;
}

// The timeline an address is within, opened, and the indices of the track and clip it names.
struct Found {
    Where where;
    Opened opened;
    std::optional<std::size_t> track, clip;
};
std::expected<Found, std::string> find(const documents::Folder& folder, std::string_view address) {
    auto where = where_of(address);
    if (!where) return std::unexpected(where.error());
    auto opened = open(folder.writes, folder.file(where->stem + std::string(suffix)));
    if (!opened) return std::unexpected(std::format("no timeline `{}` here (ask `tree`)", where->stem));
    Found out{std::move(*where), std::move(*opened), {}, {}};
    if (out.where.track) {
        out.track = which(*out.where.track, out.opened.names.tracks);
        if (!out.track) return std::unexpected(std::format("`{}` has no track `{}`", out.where.stem, *out.where.track));
    }
    if (out.where.clip) {
        out.clip = which(*out.where.clip, out.opened.names.clips[*out.track]);
        if (!out.clip) return std::unexpected(std::format("the track `{}` of `{}` has no clip `{}`", *out.where.track, out.where.stem, *out.where.clip));
    }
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
    const auto found = find(folder_, address);
    if (!found) return std::unexpected(found.error());
    const auto& t = found->opened.timeline;
    const Names& names = found->opened.names;
    if (!found->track) {
        for (std::size_t index = 0; index < t.tracks.size(); ++index)
            out.push_back({.address = row_address(found->where.stem, names, index), .kind = std::string(kind_name(t.tracks[index].kind)), .label = t.tracks[index].name,
                           .children = t.tracks[index].clips.size()});
        return out;
    }
    if (found->clip) return out;  // a clip holds nothing
    const auto& track = t.tracks[*found->track];
    for (std::size_t index = 0; index < track.clips.size(); ++index)
        out.push_back({.address = clip_address(found->where.stem, names, *found->track, index), .kind = "clip", .label = track.clips[index].name, .children = 0});
    return out;
}

std::expected<std::vector<meng::agent::DesignProperty>, std::string> Timelines::properties(std::string_view address) {
    using meng::agent::ValueType;
    const auto found = find(folder_, address);
    if (!found) return std::unexpected(found.error());
    const std::string file = found->where.stem + std::string(suffix);
    const auto& t = found->opened.timeline;
    const Names& names = found->opened.names;
    const auto text = [](std::string_view value) { return Json(std::string(value)).dump(); };
    if (!found->track)
        return std::vector<meng::agent::DesignProperty>{
            {.name = "name", .type = ValueType::text, .value = text(t.name)},
            {.name = "rate", .type = ValueType::text, .value = text(std::format("{}/{}", t.rate.num, t.rate.den)), .unit = "frames/s"},
            {.name = "length", .type = ValueType::duration, .value = number_text(seconds_of(t.duration())), .unit = "s"},
        };
    const auto& track = t.tracks[*found->track];
    const std::string of_track = std::format(R"("op":"timeline.edit","file":{},"track":{})", text(file), text(names.tracks[*found->track]));
    if (!found->clip) {
        const auto set = [&](std::string_view property) { return std::format(R"({{{},"edit":"set","property":"{}","value":{{"$value":{{}}}}}})", of_track, property); };
        return std::vector<meng::agent::DesignProperty>{
            {.name = "name", .type = ValueType::text, .value = text(track.name), .write = set("name")},
            {.name = "kind", .type = ValueType::text, .value = text(kind_name(track.kind))},
            {.name = "muted", .type = ValueType::boolean, .value = track.muted ? "true" : "false", .write = set("muted")},
        };
    }
    const auto& clip = track.clips[*found->clip];
    const std::string edit = std::format(R"({},"clip":{})", of_track, text(names.clips[*found->track][*found->clip]));
    const auto set = [&](std::string_view property) { return std::format(R"({{{},"edit":"set","property":"{}","value":{{"$value":{{}}}}}})", edit, property); };
    std::vector<meng::agent::DesignProperty> out{
        {.name = "name", .type = ValueType::text, .value = text(clip.name), .write = set("name")},
        {.name = "source", .type = ValueType::text, .value = text(clip.source), .write = set("source")},
        // Where it starts and how long it is, in seconds (to the nearest frame): a move, a trim.
        {.name = "at", .type = ValueType::duration, .value = number_text(seconds_of(clip.at)), .unit = "s", .minimum = 0.0,
         .write = std::format(R"({{{},"edit":"move","at_seconds":{{"$value":{{}}}}}})", edit)},
        {.name = "length", .type = ValueType::duration, .value = number_text(seconds_of(clip.length)), .unit = "s", .minimum = 0.0,
         .write = std::format(R"({{{},"edit":"trim","at_seconds":{},"length_seconds":{{"$value":{{}}}}}})", edit, seconds_of(clip.at))},
        {.name = "in", .type = ValueType::duration, .value = number_text(seconds_of(clip.in)), .unit = "s", .minimum = 0.0, .write = set("in")},
    };
    // How fast it plays: a number, or its speed curve, keys over the clip's own time.
    if (clip.speed_keys.empty()) {
        out.push_back({.name = "speed", .type = ValueType::number, .value = number_text(clip.speed), .write = set("speed")});
    } else {
        meng::agent::DesignProperty curve{.name = "keys.speed", .type = ValueType::keys, .value = keys_json(clip.speed_keys).dump(), .unit = "s"};
        curve.write = std::format(R"({{{},"edit":"keys","property":"speed","keys":{{"$value":{{}}}}}})", edit);
        out.push_back(std::move(curve));
    }
    if (clip.source == caption_source) out.push_back({.name = "words", .type = ValueType::text, .value = text(clip.name), .write = set("words")});
    // Each keyed property, its keys over the clip's own time: what a dope sheet moves and scales.
    for (const auto& keyed : clip.properties) {
        meng::agent::DesignProperty property{.name = "keys." + keyed.name, .type = ValueType::keys, .value = keys_json(keyed.keys).dump(), .unit = "s"};
        property.animatable = true;
        property.write = std::format(R"({{{},"edit":"keys","property":{},"keys":{{"$value":{{}}}}}})", edit, text(keyed.name));
        out.push_back(std::move(property));
    }
    return out;
}

std::expected<meng::agent::DesignTime, std::string> Timelines::time(std::string_view at) {
    if (at.empty()) return std::unexpected(std::string("the timelines' time is each one's: name one (`<timeline>`)"));
    const auto found = find(folder_, at);
    if (!found) return std::unexpected(found.error());
    const std::string& stem = found->where.stem;
    const std::string file = stem + std::string(suffix);
    const auto& t = found->opened.timeline;
    const Names& names = found->opened.names;
    meng::agent::DesignTime out{.duration = seconds_of(t.duration()), .rate = static_cast<double>(t.rate.num) / static_cast<double>(t.rate.den), .markers = {}, .spans = {}};
    for (const auto& marker : t.markers) out.markers.push_back({.name = marker.name, .time = seconds_of(marker.at)});
    for (std::size_t track = 0; track < t.tracks.size(); ++track) {
        const std::string row = row_address(stem, names, track);
        out.rows.push_back({.address = row, .label = t.tracks[track].name, .kind = std::string(kind_name(t.tracks[track].kind))});
        for (std::size_t clip = 0; clip < t.tracks[track].clips.size(); ++clip) {
            const auto& one = t.tracks[track].clips[clip];
            const std::string edit = std::format(R"("op":"timeline.edit","file":{},"track":{},"clip":{})", Json(file).dump(), Json(names.tracks[track]).dump(),
                                                 Json(names.clips[track][clip]).dump());
            const auto with = [&](std::string_view rest) { return std::format("{{{},{}}}", edit, rest); };
            out.spans.push_back({.address = clip_address(stem, names, track, clip),
                                 .label = one.name,
                                 .start = seconds_of(one.at),
                                 .end = seconds_of(one.end()),
                                 .write = with(std::format(R"("edit":"trim","at_seconds":{},"length_seconds":{{"$value":{{}}}})", seconds_of(one.at))),
                                 .starts = with(std::format(R"("edit":"trim","at_seconds":{{"$value":{{}}}},"end_seconds":{})", seconds_of(one.end()))),
                                 .moves = with(R"("edit":"move","at_seconds":{"$value":{}},"to_track":{"$row":{}})"),
                                 .row = row,
                                 .stretches = with(R"("edit":"stretch","length_seconds":{"$value":{}})"),
                                 .splits = with(R"("edit":"split","at_seconds":{"$value":{}})"),
                                 .removes = with(R"("edit":"remove")"),
                                 .closes = with(R"("edit":"ripple-remove")")});
        }
    }
    return out;
}

std::expected<meng::agent::Picture, std::string> Timelines::preview(const meng::agent::PreviewAsk& ask) {
    if (!pictures_) return std::unexpected(std::string("these timelines are not drawn here"));
    std::string stem(std::string_view(ask.at).substr(0, ask.at.find('/')));
    const auto held = texts();
    if (stem.empty()) {
        if (held.size() != 1) return std::unexpected(std::string("name the timeline drawn (`at`)"));
        stem = held.begin()->first.substr(0, held.begin()->first.size() - suffix.size());
    }
    const auto text = held.find(stem + std::string(suffix));
    if (text == held.end()) return std::unexpected(std::format("no timeline `{}` here (ask `tree`)", stem));
    return pictures_(stem, text->second, ask);
}

}  // namespace hanim::timeline::tool
