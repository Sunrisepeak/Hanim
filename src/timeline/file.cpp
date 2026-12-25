// Reading and writing timelines: the JSON a `*.timeline.xdef.ts` evaluates
// to (D-139), every problem at its JSON pointer and its line and column.
module hanim.timeline;

import std;
import mlibs.quote;
import mlibs.xdef;
import hanim.core;
import mlibs.json.reader;

namespace hanim::timeline {

namespace {

using mlibs::json::Node;

constexpr std::array<std::string_view, 7> timeline_keys{"name", "rate", "sample_rate", "size", "markers", "tracks", "doc"};
constexpr std::array<std::string_view, 4> marker_keys{"at", "name", "kind", "strength"};
constexpr std::array<std::string_view, 5> marker_kinds{"cue", "beat", "onset", "word", "chapter"};
constexpr std::array<std::string_view, 5> track_keys{"name", "kind", "muted", "clips", "doc"};
constexpr std::array<std::string_view, 10> clip_keys{"name", "source", "at", "length", "in", "speed", "level", "fade", "properties", "doc"};
constexpr std::array<std::string_view, 3> fade_keys{"in", "out", "ease"};
constexpr std::array<std::string_view, 2> property_keys{"name", "keys"};
constexpr std::array<std::string_view, 4> kinds{"video", "audio", "animation", "events"};

struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;
    Rate rate{};

    // A time: text ("90f", "1.5s", "250ms", "123fl") or a number of seconds.
    std::optional<Flicks> time(const Node& n, std::string_view what) {
        if (!n) return std::nullopt;
        if (auto s = n.text()) {
            if (auto t = parse_time(*s, rate)) return t;
            say(n, std::format("`{}` is not {}", *s, what), "90f (frames), 1.5s, 250ms or 123fl (flicks): a whole number of flicks");
            return std::nullopt;
        }
        if (auto v = n.number()) return from_seconds(*v);
        say(n, std::format("{} is a time", what), "\"90f\", \"1.5s\", or a number of seconds");
        return std::nullopt;
    }
    // Each object of a list, with these keys and no others.
    template <class F>
    void objects(const Node& n, std::string_view of, std::span<const std::string_view> keys, std::string_view one, F&& each) {
        for (const Node& item : list(n, of))
            if (object(item, keys, one)) each(item);
    }

    Property property(const Node& t) {
        Property p;
        if (auto s = text(t["name"], "a property's `name`")) p.name = *s;
        else if (!t["name"]) say(t, "a property has a `name`", "name: \"opacity\"");
        const Node given = t["keys"];
        if (!given.is_array()) {
            say(given ? given : t, "a property's `keys` are [time, value] pairs", "keys: [[\"0f\", 0, \"out_cubic\"], [\"15f\", 1]]");
            return p;
        }
        keys(given, p.keys);
        return p;
    }

    // [[time, value] or [time, value, ease], …] into `out`.
    void keys(const Node& list, hanim::Track<double>& out) {
        for (const Node& k : list.items()) {
            if (!k.is_array() || k.size() < 2 || k.size() > 3) {
                say(k, "a key is [time, value] or [time, value, ease]", "[\"15f\", 1, \"out_cubic\"]; \"hold\" in place of the ease holds it");
                continue;
            }
            const auto at = time(k[0], "a key's time");
            const auto v = number(k[1], "a key's value");
            if (!at || !v) continue;
            const hanim::seconds when(to_seconds(*at));
            if (k.size() == 3) {
                const auto e = text(k[2], "a key's ease");
                if (!e) continue;
                if (*e == "hold") {
                    out.hold(when, *v);
                    continue;
                }
                if (auto ease = hanim::parse_ease(*e)) out.key(when, *v, *ease);
                else say(k[2], std::format("`{}` is not an ease", *e), "linear, out_cubic, cubic-bezier(0.2, 0, 0, 1), steps(4, jump-end), hold");
            } else {
                out.key(when, *v);
            }
        }
    }

    Clip clip(const Node& t, std::string_view track) {
        Clip c;
        if (auto s = text(t["name"], "a clip's `name`")) c.name = *s;
        if (auto s = text(t["source"], "a clip's `source`")) c.source = *s;
        if (auto v = time(t["at"], "a clip's `at`")) c.at = *v;
        if (auto v = time(t["length"], "a clip's `length`")) c.length = *v;
        else if (!t["length"]) say(t, std::format("clip `{}` has a `length`", c.name), "length: \"3s\"");
        if (auto v = time(t["in"], "a clip's `in`")) c.in = *v;
        // A number, or its keys over the clip's own time.
        if (const Node speed = t["speed"]; speed.is_array()) keys(speed, c.speed_keys);
        else if (auto v = number(speed, "a clip's `speed`")) c.speed = *v;
        if (auto v = number(t["level"], "a clip's `level`")) c.level = static_cast<float>(*v);
        if (const Node f = t["fade"]) {
            if (object(f, fade_keys, "a fade")) {
                if (auto v = time(f["in"], "a fade's `in`")) c.fade.in = *v;
                if (auto v = time(f["out"], "a fade's `out`")) c.fade.out = *v;
                if (auto e = text(f["ease"], "a fade's `ease`")) {
                    if (auto ease = hanim::parse_ease(*e)) c.fade.ease = *ease;
                    else say(f["ease"], std::format("`{}` is not an ease", *e), "linear, out_cubic, cubic-bezier(…)");
                }
            }
        }
        objects(t["properties"], "`properties`", property_keys, "a property", [&](const Node& p) { c.properties.push_back(property(p)); });
        return c;
    }
};

std::string number_text(double v) { return std::format("{}", v); }

// Keys as a file has them: [[time, value], [time, value, ease], …].
template <class When>
std::string keys_text(const hanim::Track<double>& keys, const When& when) {
    std::string s = "[";
    for (const auto& key : keys.keys()) {
        s += std::format("{}[{}, {}", s.size() > 1 ? ", " : "", when(from_seconds(key.time.count())), number_text(key.value));
        if (key.hold) s += ", \"hold\"";
        else if (!(key.ease == hanim::ease::linear)) s += std::format(", {}", mlibs::quote::json(hanim::to_string(key.ease)));
        s += "]";
    }
    return s + "]";
}

}  // namespace

std::expected<Timeline, std::vector<mlibs::json::Problem>> read_timeline(std::string_view text, std::string_view file) {
    auto doc = mlibs::json::Document::parse(text, std::string(file));
    if (!doc) return std::unexpected(std::vector<mlibs::json::Problem>{doc.error()});
    Reading r(*doc);
    constexpr std::string_view shape = "{ \"$format\": \"timeline@1\", \"timeline\": { name, rate, size, markers: […], tracks: […] } }, as defineTimeline({ … }) evaluates";
    const auto found = mlibs::xdef::body(r, doc->root(), "timeline", 1, {.file = "a timeline file", .otherwise = "a timeline file is a timeline: an object", .shape = shape});
    if (!found) return std::unexpected(std::move(r.problems));
    const Node t = *found;
    Timeline tl;
    r.object(t, timeline_keys, "a timeline");
    if (auto s = r.text(t["name"], "the timeline's `name`")) tl.name = *s;
    if (const Node rn = t["rate"]) {
        if (auto n = rn.integer()) tl.rate = {static_cast<std::int32_t>(*n), 1};
        else if (auto s = rn.text(); s && s->find('/') != std::string::npos) {
            std::int32_t num = 0, den = 0;
            const auto slash = s->find('/');
            const auto [p1, e1] = std::from_chars(s->data(), s->data() + slash, num);
            const auto [p2, e2] = std::from_chars(s->data() + slash + 1, s->data() + s->size(), den);
            if (e1 == std::errc{} && e2 == std::errc{} && p2 == s->data() + s->size()) tl.rate = {num, den};
            else r.say(rn, std::format("`{}` is not a rate", *s), "60, or \"30000/1001\"");
        } else {
            r.say(rn, "a rate is frames a second", "rate: 60, or rate: \"30000/1001\"");
        }
        if (!tl.rate.exact()) r.say(rn, std::format("a frame at {}/{} is not a whole number of flicks", tl.rate.num, tl.rate.den), "24, 25, 30, 48, 50, 60, 120, \"30000/1001\" …");
    }
    if (auto v = r.number(t["sample_rate"], "the `sample_rate`")) {
        tl.sample_rate = static_cast<std::int32_t>(*v);
        if (!exact_samples(tl.sample_rate)) r.say(t["sample_rate"], std::format("a sample at {} Hz is not a whole number of flicks", tl.sample_rate), "44100, 48000, 96000");
    }
    if (const Node sn = t["size"]) {
        if (sn.is_array() && sn.size() == 2 && sn[0].integer() && sn[1].integer()) {
            tl.width = static_cast<std::int32_t>(*sn[0].integer());
            tl.height = static_cast<std::int32_t>(*sn[1].integer());
        } else {
            r.say(sn, "`size` is [width, height]", "size: [1920, 1080]");
        }
    }
    r.rate = tl.rate;
    r.objects(t["markers"], "`markers`", marker_keys, "a marker", [&](const Node& m) {
        Marker marker;
        if (auto v = r.time(m["at"], "a marker's `at`")) marker.at = *v;
        if (auto s = r.text(m["name"], "a marker's `name`")) marker.name = *s;
        if (const auto k = r.choice(m["kind"], marker_kinds, "a kind of marker")) marker.kind = static_cast<MarkerKind>(*k);
        if (const auto v = r.number(m["strength"], "a marker's `strength`", {0, 1})) marker.strength = static_cast<float>(*v);
        tl.markers.push_back(std::move(marker));
    });
    r.objects(t["tracks"], "`tracks`", track_keys, "a track", [&](const Node& n) {
        Track track;
        if (auto s = r.text(n["name"], "a track's `name`")) track.name = *s;
        if (const auto k = r.choice(n["kind"], kinds, "a kind of track")) track.kind = static_cast<Kind>(*k);
        if (const auto muted = r.boolean(n["muted"], "`muted`")) track.muted = *muted;
        r.objects(n["clips"], "`clips`", clip_keys, std::format("a clip on `{}`", track.name), [&](const Node& c) { track.clips.push_back(r.clip(c, track.name)); });
        tl.tracks.push_back(std::move(track));
    });
    // The rules a timeline keeps (order, overlap, fades), said with where the track is.
    if (r.problems.empty())
        for (const std::string& why : check(tl)) r.problems.push_back({.file = std::string(file), .message = why});
    if (!r.problems.empty()) return std::unexpected(std::move(r.problems));
    return tl;
}

std::string write_timeline(const Timeline& tl) {
    const Rate rate = tl.rate;
    auto when = [&](Flicks t) { return mlibs::quote::json(time_text(t, rate)); };
    std::string s = std::format("{{\"$format\": \"timeline@1\", \"timeline\": {{\n  \"name\": {}, \"rate\": {}, \"sample_rate\": {}, \"size\": [{}, {}]", mlibs::quote::json(tl.name),
                                rate.den == 1 ? std::format("{}", rate.num) : std::format("\"{}/{}\"", rate.num, rate.den), tl.sample_rate, tl.width, tl.height);
    if (!tl.markers.empty()) {
        s += ",\n  \"markers\": [";
        for (std::size_t i = 0; i < tl.markers.size(); ++i)
        {
            const Marker& marker = tl.markers[i];
            s += std::format("{}\n    {{\"at\": {}, \"name\": {}", i ? "," : "", when(marker.at), mlibs::quote::json(marker.name));
            if (marker.kind != MarkerKind::cue) s += std::format(", \"kind\": \"{}\"", marker_kinds[static_cast<std::size_t>(marker.kind)]);
            if (marker.strength != 1) s += std::format(", \"strength\": {}", marker.strength);
            s += "}";
        }
        s += "\n  ]";
    }
    s += ",\n  \"tracks\": [";
    for (std::size_t t = 0; t < tl.tracks.size(); ++t) {
        const Track& track = tl.tracks[t];
        s += std::format("{}\n    {{\"name\": {}, \"kind\": \"{}\"", t ? "," : "", mlibs::quote::json(track.name), kinds[static_cast<std::size_t>(track.kind)]);
        if (track.muted) s += ", \"muted\": true";
        s += ", \"clips\": [";
        for (std::size_t k = 0; k < track.clips.size(); ++k) {
            const Clip& c = track.clips[k];
            s += std::format("{}\n      {{\"name\": {}", k ? "," : "", mlibs::quote::json(c.name));
            if (!c.source.empty()) s += std::format(", \"source\": {}", mlibs::quote::json(c.source));
            s += std::format(", \"at\": {}, \"length\": {}", when(c.at), when(c.length));
            if (c.in != 0) s += std::format(", \"in\": {}", when(c.in));
            if (!c.speed_keys.empty()) s += std::format(", \"speed\": {}", keys_text(c.speed_keys, when));
            else if (c.speed != 1) s += std::format(", \"speed\": {}", number_text(c.speed));
            if (c.level != 1) s += std::format(", \"level\": {}", number_text(c.level));
            if (c.fade.in != 0 || c.fade.out != 0) {
                s += std::format(", \"fade\": {{\"in\": {}, \"out\": {}", when(c.fade.in), when(c.fade.out));
                if (!(c.fade.ease == hanim::ease::linear)) s += std::format(", \"ease\": {}", mlibs::quote::json(hanim::to_string(c.fade.ease)));
                s += "}";
            }
            if (!c.properties.empty()) {
                s += ", \"properties\": [";
                for (std::size_t p = 0; p < c.properties.size(); ++p) {
                    const Property& property = c.properties[p];
                    s += std::format("{}{{\"name\": {}, \"keys\": {}}}", p ? ", " : "", mlibs::quote::json(property.name), keys_text(property.keys, when));
                }
                s += "]";
            }
            s += "}";
        }
        s += track.clips.empty() ? "]}" : "\n    ]}";
    }
    s += "\n  ]\n}}\n";
    return s;
}

}  // namespace hanim::timeline
