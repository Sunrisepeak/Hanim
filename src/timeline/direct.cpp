// The director (FE4): a show's timeline from the beats of a history, and its rules read as data.
module hanim.timeline;

import std;
import hanim.core;
import mlibs.json.reader;
import mlibs.xdef;
import mlibs.names;

namespace hanim::timeline {

namespace {

struct Camera {
    double x = 0, y = 0, zoom = 1;
};

// Where something changed the frame: whether anything shows, the share of the frame, the bounds of its rectangles and
// their centre by weight.
struct Place {
    bool   visible = false;
    double share = 0;
    double left = 0, top = 0, right = 0, bottom = 0;
    double centre_x = 0, centre_y = 0;
};

Place place_of(std::span<const Region> regions, double width, double height) {
    Place place;
    double area = 0, weights = 0, weighted_x = 0, weighted_y = 0;
    for (const Region& region : regions) {
        const double left = std::clamp(region.x, 0.0, width), right = std::clamp(region.x + region.width, 0.0, width);
        const double top = std::clamp(region.y, 0.0, height), bottom = std::clamp(region.y + region.height, 0.0, height);
        if (right <= left || bottom <= top) continue;
        const double size = (right - left) * (bottom - top);
        if (!place.visible) place.left = left, place.top = top, place.right = right, place.bottom = bottom;
        place.left = std::min(place.left, left), place.top = std::min(place.top, top);
        place.right = std::max(place.right, right), place.bottom = std::max(place.bottom, bottom);
        place.visible = true;
        area += size;
        // A rectangle weighs what it is said to; one said to weigh nothing (or less) weighs its area.
        const double weight = region.weight > 0 ? region.weight : size;
        weights += weight;
        weighted_x += weight * (left + right) / 2;
        weighted_y += weight * (top + bottom) / 2;
    }
    if (!place.visible) return place;
    place.share = std::min(1.0, area / (width * height));
    place.centre_x = weighted_x / weights;
    place.centre_y = weighted_y / weights;
    return place;
}

// The camera that shows a visible change: the whole frame, or pushed in on a small change so that its longer side
// fills the share of the frame's shorter side the rules ask, never showing outside the frame.
Camera camera_for(const Place& place, double width, double height, const Direction& rules) {
    Camera camera{width / 2, height / 2, 1};
    if (place.share >= rules.near) return camera;
    const double side = std::max(place.right - place.left, place.bottom - place.top);
    if (side <= 0) return camera;
    camera.zoom = std::clamp(rules.fill * std::min(width, height) / side, 1.0, std::max(1.0, rules.deepest));
    if (camera.zoom <= 1) return camera;
    const double half_width = width / (2 * camera.zoom), half_height = height / (2 * camera.zoom);
    camera.x = std::clamp(place.centre_x, half_width, width - half_width);
    camera.y = std::clamp(place.centre_y, half_height, height - half_height);
    return camera;
}

// A next place close to where the camera is, at about its depth: the camera stays, not pulled back and forth.
bool stays(const Camera& from, const Camera& to, double shorter, const Direction& rules) {
    const double across = to.x - from.x, down = to.y - from.y, reach = rules.stay * shorter;
    const double ratio = to.zoom / from.zoom;
    return across * across + down * down <= reach * reach && ratio >= 0.8 && ratio <= 1.25;
}

// The transition into a beat: what most of its nodes had happen; a tie in the order the list is in.
std::string transition_of(const Beat& beat, const Direction& rules) {
    const std::array<std::pair<std::uint32_t, const std::string*>, 5> kinds{{
        {beat.appeared, &rules.appear},
        {beat.retexted, &rules.retext},
        {beat.moved, &rules.relocate},
        {beat.removed, &rules.vanish},
        {beat.restyled, &rules.otherwise},
    }};
    const auto most = std::ranges::max_element(kinds, std::ranges::less{}, [](const auto& kind) { return kind.first; });
    return most->first == 0 ? rules.otherwise : *most->second;
}

std::size_t characters(std::string_view text) {
    return static_cast<std::size_t>(std::ranges::count_if(text, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
}

// Whole frames of `rate` nearest to `seconds`, at least one.
std::int64_t frames_of(double seconds, Rate rate) {
    const double frames = seconds * static_cast<double>(rate.num) / static_cast<double>(rate.den);
    return std::max<std::int64_t>(1, static_cast<std::int64_t>(std::round(frames)));
}

// A caption over [at, at + length): its words come and go in `fade`.
Clip caption(std::string words, Flicks at, Flicks length, const Direction& rules) {
    const Flicks turn = rules.fade > 0 ? std::min(rules.rate.frame_time(frames_of(rules.fade, rules.rate)), length / 2) : 0;
    return {.name = std::move(words), .source = "caption", .at = at, .length = length, .fade = {.in = turn, .out = turn}};
}

// The frames it takes to read `count` characters.
std::int64_t reading(std::size_t count, const Direction& rules) {
    return frames_of(std::max(rules.glance, static_cast<double>(count) / rules.reading), rules.rate);
}

// The camera over a film of `total` frames whose shot `at` starts on frame `starts[at]` and lasts `frames[at]`: where
// each visible shot is, kept where it is for a place close by and for a shot with nothing visible; a move starts with
// its shot and takes `move` (within the shot), eased as navigation.
Track camera_over(std::span<const Place> places, std::span<const std::int64_t> starts, std::span<const std::int64_t> frames, std::int64_t total,
                  double width, double height, const Direction& rules) {
    Track track{.name = "camera", .kind = Kind::animation};
    if (total <= 0) return track;
    Property x{.name = "x"}, y{.name = "y"}, zoom{.name = "zoom"};
    const double shorter = std::min(width, height);
    Camera now{width / 2, height / 2, 1};
    bool placed = false;
    Camera first = now;  // the first place from the start (the whole frame when nothing ever shows)
    for (std::size_t at = 0; at < places.size(); ++at) {
        if (!places[at].visible) continue;
        const Camera next = camera_for(places[at], width, height, rules);
        if (!placed) {
            now = first = next, placed = true;
            continue;
        }
        if (stays(now, next, shorter, rules)) continue;
        const hanim::seconds start = rules.rate.time_of(starts[at]);
        const hanim::seconds arrive = rules.rate.time_of(starts[at] + std::min(frames[at], frames_of(rules.move, rules.rate)));
        x.keys.key(start, now.x, hanim::ease::standard).key(arrive, next.x);
        y.keys.key(start, now.y, hanim::ease::standard).key(arrive, next.y);
        zoom.keys.key(start, now.zoom, hanim::ease::standard).key(arrive, next.zoom);
        now = next;
    }
    x.keys.key(hanim::seconds{0}, first.x);
    y.keys.key(hanim::seconds{0}, first.y);
    zoom.keys.key(hanim::seconds{0}, first.zoom);
    track.clips.push_back({.name = "camera",
                           .source = "camera",
                           .at = 0,
                           .length = rules.rate.frame_time(total),
                           .properties = {std::move(x), std::move(y), std::move(zoom)}});
    return track;
}

// Its sound, when the rules give one: the score under the whole, a cue on each visible shot's first frame.
void sound(Timeline& show, std::span<const Place> places, std::span<const std::int64_t> starts, std::int64_t total, const Direction& rules) {
    if (!rules.score.empty() && total > 0)
        show.tracks.push_back({.name = "music",
                               .kind = Kind::audio,
                               .clips = {{.name = "score", .source = rules.score, .at = 0, .length = rules.rate.frame_time(total)}}});
    if (rules.cue.empty()) return;
    Track sfx{.name = "sfx", .kind = Kind::events};
    for (std::size_t at = 0; at < places.size(); ++at)
        if (places[at].visible)
            sfx.clips.push_back({.name = std::format("beat {}", at + 1), .source = std::format("sound:{}", rules.cue), .at = rules.rate.frame_time(starts[at]),
                                 .length = rules.rate.frame_time(1)});
    if (!sfx.clips.empty()) show.tracks.push_back(std::move(sfx));
}

}  // namespace

bool Direction::operator==(const Direction& other) const {
    return rate == other.rate && shortest == other.shortest && longest == other.longest && full == other.full && still == other.still &&
           reading == other.reading && glance == other.glance && near == other.near && fill == other.fill && deepest == other.deepest &&
           stay == other.stay && move == other.move && idle == other.idle && pause == other.pause && fade == other.fade && appear == other.appear &&
           vanish == other.vanish && retext == other.retext && relocate == other.relocate && otherwise == other.otherwise && score == other.score &&
           cue == other.cue;
}

Timeline direct(std::span<const Beat> beats, std::int32_t width, std::int32_t height, const Direction& rules) {
    Timeline show;
    show.name = "show";
    show.rate = rules.rate;
    show.width = width;
    show.height = height;
    Track states{.name = "states", .kind = Kind::video};
    Track captions{.name = "captions", .kind = Kind::events};
    const double frame_width = std::max(1, width), frame_height = std::max(1, height);

    std::vector<Place> places;
    places.reserve(beats.size());
    for (const Beat& beat : beats) places.push_back(place_of(beat.regions, frame_width, frame_height));

    // Each beat's length by what it changed: a visible change between the shortest and the longest by its share of
    // the frame; nothing visible, `still`.
    std::vector<std::int64_t> frames(beats.size());
    for (std::size_t at = 0; at < beats.size(); ++at) {
        const Place& place = places[at];
        const double seconds = place.visible ? rules.shortest + (rules.longest - rules.shortest) * std::min(1.0, place.share / rules.full) : rules.still;
        frames[at] = frames_of(seconds, rules.rate);
    }

    // Groups of words: a run of beats with nothing visible and the visible beat after it; a run at the end joins the
    // group before it. A group lasts long enough to read its words, lengthening its visible beat (never a still one).
    struct Group {
        std::size_t first = 0, last = 0, anchor = 0;  // its beats, and the one lengthened to read it
    };
    std::vector<Group> groups;
    std::size_t run = 0;  // the first beat of the run not yet in a group
    for (std::size_t at = 0; at < beats.size(); ++at)
        if (places[at].visible) groups.push_back({run, at, at}), run = at + 1;
    if (run < beats.size()) {
        if (groups.empty()) groups.push_back({run, beats.size() - 1, beats.size() - 1});
        else groups.back().last = beats.size() - 1;
    }
    std::vector<std::string> words(groups.size());
    for (std::size_t index = 0; index < groups.size(); ++index) {
        Group& group = groups[index];
        std::size_t count = 0;
        for (std::size_t at = group.first; at <= group.last; ++at) {
            if (beats[at].caption.empty()) continue;
            if (!words[index].empty()) words[index] += '\n';
            words[index] += beats[at].caption;
            count += characters(beats[at].caption);
        }
        if (count == 0) continue;
        const std::int64_t needed = reading(count, rules);
        std::int64_t has = 0;
        for (std::size_t at = group.first; at <= group.last; ++at) has += frames[at];
        if (has < needed) frames[group.anchor] += needed - has;
    }

    // The beats in order, each starting on a frame; a marker at each start.
    std::vector<std::int64_t> starts(beats.size() + 1, 0);
    for (std::size_t at = 0; at < beats.size(); ++at) starts[at + 1] = starts[at] + frames[at];
    for (std::size_t at = 0; at < beats.size(); ++at) {
        states.clips.push_back({.name = transition_of(beats[at], rules),
                                .source = beats[at].source,
                                .at = rules.rate.frame_time(starts[at]),
                                .length = rules.rate.frame_time(frames[at])});
        // How long its change is seen to move at its own pace, when measured (to the millisecond): the player's.
        if (beats[at].moving > 0) {
            Property moving{.name = "moving"};
            moving.keys.key(hanim::seconds{0}, std::round(beats[at].moving * 1000) / 1000);
            states.clips.back().properties.push_back(std::move(moving));
        }
        show.markers.push_back({rules.rate.frame_time(starts[at]), std::format("beat {}", at + 1)});
    }
    for (std::size_t index = 0; index < groups.size(); ++index) {
        if (words[index].empty()) continue;
        const std::int64_t from = starts[groups[index].first], to = starts[groups[index].last + 1];
        captions.clips.push_back(caption(words[index], rules.rate.frame_time(from), rules.rate.frame_time(to - from), rules));
    }

    show.tracks.push_back(std::move(states));
    show.tracks.push_back(camera_over(places, starts, frames, starts.back(), frame_width, frame_height, rules));
    show.tracks.push_back(std::move(captions));
    sound(show, places, starts, starts.back(), rules);
    return show;
}

namespace {

// A happening in whole flicks.
struct Done {
    Flicks           at = 0, end = 0;
    const Happening* what = nullptr;
};

// Happenings on top of one another: a shot, and what it shows.
struct Shot {
    std::vector<Done>   done;
    Flicks              end = 0;    // the last moment anything of it goes on
    std::vector<Region> regions;    // all of it
    std::string         words;      // a line a new thing said
    std::string_view    said;       // the last said
    std::string         who;        // each once, in the order they came
    Place               last;       // where the latest was
};

bool overlap(const Place& one, const Place& other) {
    return one.visible && other.visible && one.left < other.right && other.left < one.right && one.top < other.bottom && other.top < one.bottom;
}

std::vector<Shot> shots_of(std::span<const Done> done, double width, double height, const Direction& rules) {
    std::vector<Shot> shots;
    std::vector<std::string_view> named;  // the last shot's participants
    for (const Done& one : done) {
        const Happening& what = *one.what;
        const Place place = place_of(what.regions, width, height);
        // On top of the shot before: while it still goes on, or the same place again before it was seen, nothing new said.
        const bool joins = !shots.empty() &&
                           (one.at <= shots.back().end || (one.at - shots.back().done.back().at < from_seconds(rules.shortest) &&
                                                           overlap(shots.back().last, place) && (what.words.empty() || what.words == shots.back().said)));
        if (!joins) shots.emplace_back(), named.clear();
        Shot& shot = shots.back();
        shot.done.push_back(one);
        shot.end = std::max(shot.end, one.end);
        shot.regions.insert(shot.regions.end(), what.regions.begin(), what.regions.end());
        shot.last = place;
        if (!what.words.empty() && what.words != shot.said) {
            if (!shot.words.empty()) shot.words += '\n';
            shot.words += what.words;
            shot.said = what.words;
        }
        if (what.times > 1 && to_seconds(one.end - one.at) > rules.idle) {
            if (!shot.words.empty()) shot.words += '\n';
            shot.words += std::format("×{}", what.times);
        }
        if (!what.who.empty() && std::ranges::find(named, what.who) == named.end()) {
            named.push_back(what.who);
            if (!shot.who.empty()) shot.who += ", ";
            shot.who += what.who;
        }
    }
    return shots;
}

// The `work` track as it is filled: clips of the record one after another in the film.
struct Work {
    const Direction& rules;
    Track            track{.name = "work", .kind = Kind::video};
    std::int64_t     frames = 0;  // of the film so far

    // `record` flicks of the record from `in`, shown for `film` frames.
    void show(std::string_view name, Flicks in, Flicks record, std::int64_t film) {
        const Flicks length = rules.rate.frame_time(film);
        const double speed = static_cast<double>(record) / static_cast<double>(length);
        // One clip while the film goes at the record's own pace.
        if (Clip* before = track.clips.empty() ? nullptr : &track.clips.back();
            before && speed == 1 && before->speed == 1 && before->name == name && before->in + before->length == in)
            before->length += length;
        else
            track.clips.push_back(
                {.name = std::string(name), .source = "record", .at = rules.rate.frame_time(frames), .length = length, .in = in, .speed = speed});
        frames += film;
    }
    // A stretch in which nothing happens: at the record's pace, or pressed when it is long.
    void pass(std::string_view name, Flicks from, Flicks to) {
        if (to <= from) return;
        const double seconds = to_seconds(to - from);
        show(name, from, to - from, frames_of(seconds > rules.idle ? std::min(seconds, rules.pause) : seconds, rules.rate));
    }
};

// ── a cut at a chosen pace ──
// How long a shot's words are read: their characters, the breaks between them aside.
std::size_t read_of(std::string_view words) { return characters(words) - static_cast<std::size_t>(std::ranges::count(words, '\n')); }

// The film as long as the record, a frame showing the record's own moment: parted only where who acts changes. Says
// each shot's first frame.
std::vector<std::int64_t> as_made(Work& work, std::span<const Shot> shots, Flicks record_end) {
    const Rate rate = work.rules.rate;
    const double a_second = static_cast<double>(rate.num) / static_cast<double>(rate.den);
    const auto to = [&](std::string_view who, std::int64_t frame) {
        if (frame > work.frames) work.show(who, rate.frame_time(work.frames), rate.frame_time(frame - work.frames), frame - work.frames);
    };
    std::vector<std::int64_t> starts;
    std::string_view who = "idle";
    for (const Shot& shot : shots) {
        std::int64_t start = static_cast<std::int64_t>(std::floor(to_seconds(shot.done.front().at) * a_second));
        if (!starts.empty()) start = std::max(start, starts.back() + 1);
        to(who, start);
        starts.push_back(start), who = shot.who;
    }
    std::int64_t end = static_cast<std::int64_t>(std::ceil(to_seconds(record_end) * a_second));
    if (!starts.empty()) end = std::max(end, starts.back() + 1);
    to(who, end);
    return starts;
}

// As the window showed them: the record reaches each change when the window began to show it (one not shown, when it was
// made), never before the change before it, as the record is played in its order.
std::vector<std::int64_t> as_shown(Work& work, std::span<const Shot> shots, Flicks record_end) {
    const Rate rate = work.rules.rate;
    const double a_second = static_cast<double>(rate.num) / static_cast<double>(rate.den);
    Flicks record = 0;
    std::string_view who = "idle";
    // To the film's second `film` with the record at `at`: a frame at the least where the record moves on.
    const auto reach = [&](double film, Flicks at) {
        std::int64_t frame = std::max(work.frames, static_cast<std::int64_t>(std::llround(film * a_second)));
        if (at > record) frame = std::max(frame, work.frames + 1);
        if (frame > work.frames) work.show(who, record, std::max<Flicks>(1, at - record), frame - work.frames);
        record = std::max(record, at);
    };
    std::vector<std::int64_t> starts;
    double film = 0, window_end = 0;
    for (const Shot& shot : shots)
        for (const Done& one : shot.done) {
            const std::optional<Showing>& shown = one.what->shown;
            film = std::max(film, shown ? shown->began : to_seconds(one.at));
            window_end = std::max(window_end, shown ? shown->ended : film);
            reach(film, one.at);
            if (&one == &shot.done.front()) starts.push_back(work.frames), who = shot.who;
        }
    // To the record's end, and as long as the window went on showing.
    reach(std::max(film + to_seconds(std::max<Flicks>(0, record_end - record)), window_end), std::max(record_end, record));
    if (!starts.empty() && work.frames <= starts.back()) work.show(who, record, 1, 1);
    return starts;
}

// Every beat as long as the next, nothing between them: as long as the one that needs the most to be seen and read.
// In a beat the shot's changes unfold, at the record's pace where there is room, and then it is held.
std::vector<std::int64_t> evenly(Work& work, std::span<const Shot> shots) {
    const Direction& rules = work.rules;
    const std::int64_t shortest = frames_of(rules.shortest, rules.rate);
    std::int64_t beat = shortest;
    for (const Shot& shot : shots) {
        for (const Done& one : shot.done)
            if (one.what->seen > 0) beat = std::max(beat, frames_of(one.what->seen, rules.rate));
        if (!shot.words.empty()) beat = std::max(beat, reading(read_of(shot.words), rules));
    }
    beat = std::max<std::int64_t>(beat, 2);
    std::vector<std::int64_t> starts;
    for (const Shot& shot : shots) {
        starts.push_back(work.frames);
        const Flicks from = shot.done.front().at, lasts = shot.end - from;
        const std::int64_t unfold = lasts > 0 ? std::clamp(std::min(frames_of(to_seconds(lasts), rules.rate), beat - shortest), std::int64_t{1}, beat - 1) : 0;
        if (unfold > 0) work.show(shot.who, from, lasts, unfold);
        work.show(shot.who, shot.end, 1, beat - unfold);
    }
    return starts;
}

// The tracks of a cut: its work, the camera over its shots, their words and its sound.
void assemble(Timeline& cut, Work& work, Track captions, std::span<const Place> places, std::span<const std::int64_t> starts, std::span<const std::int64_t> frames) {
    const Direction& rules = work.rules;
    cut.tracks.push_back(std::move(work.track));
    cut.tracks.push_back(camera_over(places, starts, frames, work.frames, std::max(1, cut.width), std::max(1, cut.height), rules));
    cut.tracks.push_back(std::move(captions));
    sound(cut, places, starts, work.frames, rules);
}

}  // namespace

std::optional<Pace> parse_pace(std::string_view word) {
    if (word == "real") return Pace::real;
    if (word == "shown") return Pace::shown;
    if (word == "even") return Pace::even;
    return std::nullopt;
}

Timeline first_cut(std::span<const Happening> happenings, double length, std::int32_t width, std::int32_t height, const Direction& rules, Pace pace) {
    Timeline cut;
    cut.name = "cut";
    cut.rate = rules.rate;
    cut.width = width;
    cut.height = height;
    const double frame_width = std::max(1, width), frame_height = std::max(1, height);

    std::vector<Done> done;
    done.reserve(happenings.size());
    for (const Happening& what : happenings) {
        const Flicks at = from_seconds(std::max(0.0, what.at));
        done.push_back({at, at + from_seconds(std::max(0.0, what.lasts)), &what});
    }
    std::ranges::stable_sort(done, std::ranges::less{}, &Done::at);
    const std::vector<Shot> shots = shots_of(done, frame_width, frame_height, rules);
    const Flicks record_end = from_seconds(std::max(0.0, length));

    Work work{rules};
    Track captions{.name = "captions", .kind = Kind::events};
    std::vector<Place> places;
    std::vector<std::int64_t> starts, frames;
    if (pace != Pace::directed) {
        starts = pace == Pace::real ? as_made(work, shots, record_end) : pace == Pace::shown ? as_shown(work, shots, record_end) : evenly(work, shots);
        // Each shot lasts to the next; its words no longer than it takes to read them, but where every beat is one length.
        for (std::size_t index = 0; index < shots.size(); ++index) {
            const Shot& shot = shots[index];
            const std::int64_t lasts = (index + 1 < shots.size() ? starts[index + 1] : work.frames) - starts[index];
            places.push_back(place_of(shot.regions, frame_width, frame_height));
            frames.push_back(lasts);
            if (!shot.words.empty()) {
                const std::int64_t read = std::max(frames_of(rules.shortest, rules.rate), reading(read_of(shot.words), rules));
                const std::int64_t stays = pace == Pace::even ? lasts : std::min(lasts, read);
                captions.clips.push_back(caption(shot.words, rules.rate.frame_time(starts[index]), rules.rate.frame_time(stays), rules));
            }
            cut.markers.push_back({rules.rate.frame_time(starts[index]), std::format("beat {}", index + 1)});
        }
        assemble(cut, work, std::move(captions), places, starts, frames);
        return cut;
    }
    Flicks reached = 0;  // the record shown so far
    std::vector<Flicks> moments;
    for (std::size_t index = 0; index < shots.size(); ++index) {
        const Shot& shot = shots[index];
        work.pass("idle", reached, shot.done.front().at);
        const std::int64_t first = work.frames;
        // Its changes unfold at the record's pace, from one of its moments to the next.
        moments.clear();
        for (const Done& one : shot.done) moments.push_back(one.at), moments.push_back(one.end);
        std::ranges::sort(moments);
        for (std::size_t at = 1; at < moments.size(); ++at) {
            const Flicks from = moments[at - 1], to = moments[at];
            const double seconds = to_seconds(to - from);
            // Many changes, one after another, go on through it: pressed, it is still watched.
            const bool busy = seconds > rules.idle && std::ranges::any_of(shot.done, [&](const Done& one) { return one.what->times > 1 && one.at <= from && one.end >= to; });
            if (busy) work.show(shot.who, from, to - from, frames_of(std::min(seconds, rules.longest), rules.rate));
            else work.pass(shot.who, from, to);
        }
        // Then the film holds: long enough to see the last change, and, with what came before, to read the words.
        const Place place = place_of(shot.regions, frame_width, frame_height);
        std::int64_t held = frames_of(place.visible ? rules.shortest : rules.still, rules.rate);
        for (const Done& one : shot.done)
            if (one.what->seen > 0) held = std::max(held, frames_of(one.what->seen, rules.rate));
        if (!shot.words.empty()) {
            const auto lines = static_cast<std::size_t>(std::ranges::count(shot.words, '\n'));
            held = std::max(held, reading(characters(shot.words) - lines, rules) - (work.frames - first));
        }
        // Over the record up to the next shot, slower than it where that comes sooner; after the last change of all the
        // record is held past its end if it must be.
        const Flicks hold = rules.rate.frame_time(held);
        const Flicks covered = index + 1 < shots.size() ? std::min(hold, shots[index + 1].done.front().at - shot.end) : hold;
        work.show(shot.who, shot.end, covered, held);
        reached = shot.end + covered;

        places.push_back(place);
        starts.push_back(first), frames.push_back(work.frames - first);
        if (!shot.words.empty())
            captions.clips.push_back(caption(shot.words, rules.rate.frame_time(first), rules.rate.frame_time(work.frames - first), rules));
        cut.markers.push_back({rules.rate.frame_time(first), std::format("beat {}", index + 1)});
    }
    work.pass("idle", reached, record_end);
    assemble(cut, work, std::move(captions), places, starts, frames);
    return cut;
}

Timeline framed_on(Timeline cut, std::span<const Happening> happenings, const Direction& rules) {
    Direction by = rules;
    by.rate = cut.rate;
    const auto frame_of = [&](Flicks film) { return static_cast<std::int64_t>(std::llround(to_seconds(film) * static_cast<double>(cut.rate.num) / static_cast<double>(cut.rate.den))); };
    const double width = std::max(1, cut.width), height = std::max(1, cut.height);
    std::vector<std::int64_t> beats;
    for (const Marker& marker : cut.markers) beats.push_back(frame_of(marker.at));
    std::ranges::sort(beats);
    std::map<std::int64_t, std::vector<Region>> shown;  // what happens in each beat, by the frame it starts on
    for (const Happening& what : happenings) {
        const auto film = film_time(cut, from_seconds(std::max(0.0, what.at)));
        if (!film) continue;
        std::int64_t start = frame_of(*film);
        if (const auto after = std::ranges::upper_bound(beats, start); after != beats.begin()) start = *std::prev(after);
        shown[start].append_range(what.regions);
    }
    const std::int64_t total = frame_of(cut.duration());
    std::vector<Place> places;
    std::vector<std::int64_t> starts, frames;
    for (auto beat = shown.begin(); beat != shown.end(); ++beat) {
        const auto next = std::next(beat);
        places.push_back(place_of(beat->second, width, height));
        starts.push_back(beat->first);
        frames.push_back(std::max<std::int64_t>(1, (next != shown.end() ? next->first : total) - beat->first));
    }
    Track camera = camera_over(places, starts, frames, total, width, height, by);
    const auto found = std::ranges::find(cut.tracks, camera.name, &Track::name);
    if (found == cut.tracks.end()) cut.tracks.push_back(std::move(camera));
    else *found = std::move(camera);
    return cut;
}

namespace {

const Track* work_of(const Timeline& cut) {
    const auto found = std::ranges::find(cut.tracks, "work", &Track::name);
    return found == cut.tracks.end() ? nullptr : &*found;
}

// The record a clip of the work shows: [in, in + this).
Flicks covered_by(const Clip& clip) { return std::max<Flicks>(1, clip.source_at(clip.end()) - clip.in); }
// Whether the record only goes on under a clip (not backwards).
bool forwards(const Clip& clip) { return !clip.speed_keys.empty() || clip.speed > 0; }

// Where in the record it is at `film`: a slow clip's last flicks do not round past its stretch.
Flicks shown_at(const Clip& clip, Flicks film) { return std::min(clip.source_at(film), clip.in + covered_by(clip) - 1); }

// The clip of the track so named that covers `film` (a track's clips are by `at`, none overlapping).
const Clip* clip_at(const Timeline& cut, std::string_view track, Flicks film) {
    const auto found = std::ranges::find(cut.tracks, track, &Track::name);
    if (found == cut.tracks.end()) return nullptr;
    const auto after = std::ranges::upper_bound(found->clips, film, std::ranges::less{}, &Clip::at);
    if (after == found->clips.begin() || !std::prev(after)->covers(film)) return nullptr;
    return &*std::prev(after);
}

}  // namespace

std::optional<Flicks> record_time(const Timeline& cut, Flicks film) {
    const Clip* const clip = clip_at(cut, "work", film);
    if (!clip || !forwards(*clip)) return std::nullopt;
    return shown_at(*clip, film);
}

std::optional<Flicks> film_time(const Timeline& cut, Flicks record) {
    const Track* work = work_of(cut);
    if (!work) return std::nullopt;
    for (const Clip& clip : work->clips) {
        if (!forwards(clip) || clip.length <= 0 || record < clip.in || record >= clip.in + covered_by(clip)) continue;
        // The first flick of the clip at which it has reached `record`: where it is only grows.
        Flicks low = clip.at, high = clip.end() - 1;
        while (low < high) {
            const Flicks middle = low + (high - low) / 2;
            if (shown_at(clip, middle) < record) low = middle + 1;
            else high = middle;
        }
        return low;
    }
    return std::nullopt;
}

Moment moment_at(const Timeline& cut, Flicks film) {
    Moment moment{.record = record_time(cut, film), .x = cut.width / 2.0, .y = cut.height / 2.0};
    if (const Clip* const work = clip_at(cut, "work", film)) {
        moment.speed = work->speed_at(film);
        if (work->name != "idle") moment.who = work->name;
    }
    if (const Clip* const camera = clip_at(cut, "camera", film)) {
        moment.x = camera->value("x", film, moment.x);
        moment.y = camera->value("y", film, moment.y);
        moment.zoom = camera->value("zoom", film, moment.zoom);
    }
    if (const Clip* const words = clip_at(cut, "captions", film)) {
        moment.words = words->name;
        moment.words_level = words->level_at(film);
    }
    if (const Clip* const state = clip_at(cut, "states", film)) moment.source = state->source;
    return moment;
}

Region framed(const Moment& moment, double width, double height) {
    const double zoom = std::max(1.0, moment.zoom);
    const double across = width / zoom, down = height / zoom;
    return {std::clamp(moment.x - across / 2, 0.0, width - across), std::clamp(moment.y - down / 2, 0.0, height - down), across, down, 1};
}

namespace {

using mlibs::json::Node;

constexpr std::array<std::string_view, 23> direction_keys{"rate",  "shortest", "longest", "full",   "still",  "reading",  "glance",   "near",      "fill",
                                                          "deepest", "stay",   "move",    "appear", "vanish", "retext",   "relocate", "otherwise", "score",
                                                          "cue",     "idle",     "pause",  "fade",   "doc"};

}  // namespace

std::expected<Direction, std::vector<mlibs::json::Problem>> read_direction(std::string_view text, std::string_view file) {
    auto doc = mlibs::json::Document::parse(text, std::string(file));
    if (!doc) return std::unexpected(std::vector<mlibs::json::Problem>{doc.error()});
    mlibs::json::Reader read(*doc);
    constexpr std::string_view shape = "{ \"$format\": \"direction@1\", \"direction\": { shortest, longest, still, reading, … } }";
    if (const auto wrong = mlibs::xdef::format_problem(doc->root()["$format"].text(), "direction", 1)) {
        read.say(doc->root()["$format"] ? doc->root()["$format"] : doc->root(), *wrong, std::string(shape));
        return std::unexpected(std::move(read.problems));
    }
    for (const auto& [key, value] : doc->root().members())
        if (key != "direction" && key != "$format") read.say(value, std::format("a direction file has no key `{}`", key), std::string(shape));
    const Node rules_node = doc->root()["direction"];
    if (!rules_node.is_object()) {
        read.say(rules_node ? rules_node : doc->root(), "a direction file's `direction` is an object of rules", std::string(shape));
        return std::unexpected(std::move(read.problems));
    }
    for (const auto& [key, value] : rules_node.members())
        if (std::ranges::find(direction_keys, key) == direction_keys.end())
            read.say(value, std::format("a direction has no rule `{}`", key), mlibs::names::nearest(key, direction_keys));

    Direction rules;
    if (const Node rate = rules_node["rate"]) {
        if (const auto frames = rate.integer(); frames && *frames > 0) rules.rate = {*frames, 1};
        else read.say(rate, "a rate is whole frames a second", "rate: 60");
        if (!rules.rate.exact()) read.say(rate, std::format("a frame at {} a second is not a whole number of flicks", rules.rate.num), "24, 25, 30, 48, 50, 60, 120");
    }
    // A number of a range, called by its key and what it is.
    constexpr double more = std::numeric_limits<double>::infinity();
    const auto number = [&](std::string_view key, double& into, mlibs::json::Range range, std::string_view what) {
        if (const auto value = read.number(rules_node[key], std::format("`{}` ({})", key, what), range)) into = *value;
    };
    number("shortest", rules.shortest, {1.0 / 120, more}, "seconds a beat with a visible change lasts at the least");
    number("longest", rules.longest, {1.0 / 120, more}, "seconds it lasts at the most");
    number("full", rules.full, {1e-6, 1.0}, "the share of the frame changed that lasts the longest");
    number("still", rules.still, {1.0 / 120, more}, "seconds a beat with no visible change lasts");
    number("reading", rules.reading, {1e-6, more}, "characters read a second");
    number("glance", rules.glance, {0.0, more}, "seconds to read any caption at the least");
    number("near", rules.near, {0.0, 1.0}, "the share of the frame below which a change is pushed in on");
    number("fill", rules.fill, {1e-6, 1.0}, "the share of the frame's shorter side a pushed-in change fills");
    number("deepest", rules.deepest, {1.0, more}, "how far the camera pushes in at the most");
    number("stay", rules.stay, {0.0, 1.0}, "the share of the shorter side within which the camera stays");
    number("move", rules.move, {0.0, more}, "seconds the camera takes to a new place");
    number("idle", rules.idle, {0.0, more}, "seconds of a record with nothing happening above which a stretch is pressed");
    number("pause", rules.pause, {1.0 / 120, more}, "seconds a pressed stretch takes");
    number("fade", rules.fade, {0.0, more}, "seconds a caption's words take to come and to go");
    if (rules.longest < rules.shortest)
        read.say(rules_node["longest"] ? rules_node["longest"] : rules_node, std::format("`longest` ({}) is shorter than `shortest` ({})", rules.longest, rules.shortest));
    for (const auto& [key, into] : {std::pair<std::string_view, std::string*>{"appear", &rules.appear},
                                    {"vanish", &rules.vanish},
                                    {"retext", &rules.retext},
                                    {"relocate", &rules.relocate},
                                    {"otherwise", &rules.otherwise}}) {
        const Node node = rules_node[key];
        if (!node) continue;
        const auto name = node.text();
        if (!name || name->empty()) read.say(node, std::format("`{}` is a recipe's registered name", key), "settle_in, fade_out, morph …");
        else *into = *name;
    }
    for (const auto& [key, into, what] : {std::tuple<std::string_view, std::string*, std::string_view>{"score", &rules.score, "a music file (\"score.ts\")"},
                                          {"cue", &rules.cue, "a sound's name in the bank (\"step\")"}}) {
        const Node node = rules_node[key];
        if (!node) continue;
        const auto name = node.text();
        if (!name) read.say(node, std::format("`{}` is {}", key, what), "");
        else *into = *name;
    }
    if (!read.problems.empty()) return std::unexpected(std::move(read.problems));
    return rules;
}

}  // namespace hanim::timeline
