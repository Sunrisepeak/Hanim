// hanim.timeline:direct — a show directed from what each step of a history changed (FE4; the presentation design's
// §4.2, D-282): the facts are measured by whoever holds the history (omui.generate measures a design's), the
// decisions are this pure function's. A show is a timeline of four conventional tracks:
//
//   states    video      a clip a beat: its source the step shown, its name the transition into it (a registered
//                        recipe's name: hanim's `settle_in`, `fade_out` …, the theme's `morph`)
//   camera    animation  one clip over the whole show: `x`, `y` (the frame's point at the picture's centre, in the
//                        frame's pixels) and `zoom` keyed — navigation, eased as navigation is
//   captions  events     a clip a group of words: its name the words (a beat with no visible change joins its words
//                        to the next beat's, and its group lasts long enough to read them all)
//   (sound)   audio      not made here: a score's beats are the markers, one at each beat's start (`beat <n>`)
//
// The same beats and rules give the same timeline, bit for bit (no clock, no randomness, no transcendental
// function; the package compiles without contraction): the CTS `timeline.direct` holds it.
//
//     std::vector<hanim::timeline::Beat> beats = …;          // measured: a step's changed rectangles, its nodes
//     auto show = hanim::timeline::direct(beats, 1280, 800);  // the rules' defaults, or read_direction(text, file)
//
// And a first cut of what was done while work was recorded (the participants' motion design's §7): the same camera,
// captions, markers and sound, under them the track `work` instead of `states` —
//
//   work      video      the record's clips, in the record's order, one after another in the film: each `in` the
//                        record's time it starts at, `length` its time in the film, `speed` record seconds a film
//                        second; its name who acted ("idle": nobody did)
//
// Happenings on top of one another are one shot (overlapping in time, or the same place changed again, with no new
// words, before the one before was seen). A shot's changes unfold at the record's pace; after them the film holds
// long enough to see the last one and to read the shot's words — slower than the record where the work went faster
// than that. Wherever nothing happens for longer than `idle`, the stretch takes `pause`. `record_time` and
// `film_time` are the two ways through the track.
//
// A cut may go at a pace chosen in place of that (`Pace`, D-487): as the work was made, as the window showed it, or
// every shot as long as the next. The record is not changed by any of them, and each draws its every frame from it.
//
// Whoever draws a cut — a design's film, a show, a film of recorded work — reads it one way: `moment_at` says what it
// shows at a moment of the film, and `framed` the part of the frame the camera has then.
export module hanim.timeline:direct;

import std;
import mlibs.json;
import :model;
import :file;

export namespace hanim::timeline {

// A region of the frame whose pixels a step changed: a rectangle in the frame's pixels, and its share of what changed.
struct Region {
    double x = 0, y = 0, width = 0, height = 0;
    double weight = 1;
};

// One step of a history as measured, in no domain's words: what it shows, its words, where its pixels changed
// (none: no visible change), its nodes by what happened to them, and how long what it changes is seen to move when
// its transition plays at its own pace (seconds; 0: not measured) — written on its `states` clip as the property
// `moving`, so a player paces the transition to fill its beat.
struct Beat {
    std::string         source;   // what the step shows (`design:<history>#<step>`): the `states` clip's source
    std::string         caption;  // its words
    std::vector<Region> regions;
    std::uint32_t       appeared = 0, removed = 0, retexted = 0, moved = 0, restyled = 0;
    double              moving = 0;
};

// When a window showed something done: from the first of it to the last, in the record's seconds.
struct Showing {
    double began = 0, ended = 0;
};

// Something done while work was recorded, in no domain's words: when (seconds in the record, and how long it took;
// 0: at once), what it says, who did it, and where in the frame it was (none: nothing of the frame shows it).
struct Happening {
    double              at = 0, lasts = 0;
    std::string         words;
    std::string         who;
    std::vector<Region> regions;
    double              seen = 0;  // seconds it takes to be seen, as whoever shows it says (0: the rules')
    // How many changes are in it, one after another (a burst). More than one is no wait: a stretch of it longer than
    // `idle` is pressed to `longest`, not to `pause`, and the words say how many.
    std::size_t         times = 1;
    std::optional<Showing> shown;  // none: not shown, or nobody measured it
};

// The director's rules, each a value with its default. The defaults are assumptions (the presentation design's
// §4.2 table) until side-by-side measurement replaces them; a show's own rules are data (`direction@1`).
struct Direction {
    Rate        rate{60, 1};          // a beat starts and ends on a frame of this rate
    double      shortest = 0.8;       // seconds a beat with a visible change lasts at the least,
    double      longest = 2.4;        // and at the most, by how much of the frame it changed:
    double      full = 0.25;          // a change of this share of the frame (or more) lasts `longest`
    double      still = 0.3;          // seconds a beat with no visible change lasts (its words join the next beat's)
    double      reading = 18;         // characters of a caption read a second;
    double      glance = 0.6;         // and never less than this to read one
    double      near = 0.25;          // a change within this share of the frame is pushed in on,
    double      fill = 1.0 / 3.0;     // its longer side made this share of the frame's shorter side,
    double      deepest = 3;          // pushed in at most this far
    double      stay = 0.15;          // a next place within this share of the shorter side keeps the camera where it is
    double      move = 0.6;           // seconds the camera takes to a new place (within its beat)
    double      idle = 1;             // of a record: a stretch longer than this with nothing happening
    double      pause = 0.3;          // takes this in the film
    double      fade = 0.16;          // seconds a caption's words take to come, and to go
    std::string appear = "settle_in";  // the transition into a beat that added nodes,
    std::string vanish = "fade_out";   // that removed some,
    std::string retext = "morph";      // that changed words,
    std::string relocate = "morph";    // that moved nodes,
    std::string otherwise = "fade_in"; // and any other
    // Its sound (none by default): a score under the whole show — a `music` track, one clip of the music file named
    // (its player's to resolve, e.g. beside the show) — and a cue on each visible beat's first frame — an `sfx` track
    // of clips `sound:<cue>`, the sound's name in the player's bank — so the music's hits land on the beats.
    std::string score;
    std::string cue;
    // Every rule the same (written out: GCC 16.1 stops with an internal error on a defaulted one here).
    [[nodiscard]] bool operator==(const Direction& other) const;
};

// The show of `beats` on a frame of `width` × `height` pixels, by `rules`. A pure function.
[[nodiscard]] Timeline direct(std::span<const Beat> beats, std::int32_t width, std::int32_t height, const Direction& rules = {});

// How fast a cut of work goes.
enum class Pace : std::uint8_t {
    directed,  // as the director paces it: long stretches pressed, the film held to see and to read
    real,      // as made: a film's second is a second of the record, the thinking with it
    shown,     // as the window showed it: a change comes when it was first shown (not shown: when it was made)
    even,      // every shot as long as the next, nothing between them
};
// "real", "shown" or "even"; none for another word.
[[nodiscard]] std::optional<Pace> parse_pace(std::string_view word);

// The first cut of a record `length` seconds long, its happenings in time order, on a frame of `width` × `height`
// pixels, by `rules` (of them `shortest` is the time to see a change, `still` the time of one nothing shows). A pure
// function; no happenings, the record as it is with its long stretches pressed.
[[nodiscard]] Timeline first_cut(std::span<const Happening> happenings, double length, std::int32_t width, std::int32_t height, const Direction& rules = {},
                                 Pace pace = Pace::directed);

// The camera over a cut already made, at what happened: as the film comes to each of the cut's beats (its markers; without
// any, to each happening) it is pushed in on the places of what happens there, as `first_cut` frames its shots; the
// track `camera` replaced, nothing else touched. For a cut made before the places were known, once they are (some of
// them or all: a happening the cut leaves out, or with no place, moves nothing). A pure function.
[[nodiscard]] Timeline framed_on(Timeline cut, std::span<const Happening> happenings, const Direction& rules = {});

// Where in the record the film is at its moment `film`, by the `work` track: the clip's own `source_at`, never at or
// past where its stretch of the record ends. None outside the film, or with no such track.
[[nodiscard]] std::optional<Flicks> record_time(const Timeline& cut, Flicks film);

// The first moment of the film at which the record has reached `record` in the clip that shows that stretch; none for
// a moment cut out. Monotone inverses of each other as far as whole flicks allow: `film_time(record_time(f)) == f`
// where the film is not slower than the record, `record_time(film_time(r)) == r` where it is not faster.
[[nodiscard]] std::optional<Flicks> film_time(const Timeline& cut, Flicks record);

// What a cut (or a show) shows at a moment of its film.
struct Moment {
    std::optional<Flicks>           record;            // of `work`; none where it shows no record
    double                          speed = 1;         // … record seconds a film second there
    double                          x = 0, y = 0;      // the camera: the frame's point at the picture's centre
    double                          zoom = 1;          // … and how near (1: the whole frame)
    std::string_view                words;             // the caption's ("": none)
    double                          words_level = 0;   // how much they are there, 0 … 1
    std::string_view                who;               // of `work`: who acted ("": nobody, or no such track)
    std::optional<std::string_view> source;            // of `states`: what a design's show shows
};

// The moment at `film`, from the tracks `work`, `states`, `camera` and `captions`, each where it has a clip then; no
// camera, the middle of the frame, whole. Pure, any moment in any order, nothing allocated; what it names is the cut's.
[[nodiscard]] Moment moment_at(const Timeline& cut, Flicks film);

// The part of a `width` × `height` frame the camera shows at a moment: that of the frame, `zoom` times smaller each
// way, about (x, y), kept inside the frame.
[[nodiscard]] Region framed(const Moment& moment, double width, double height);

// The rules a show states, as data: `{ "$format": "direction@1", "direction": { … } }` with any of Direction's keys
// (`rate` frames a second, the rest numbers of seconds, shares or recipe names); a key absent keeps its default.
// Every problem at its JSON pointer, line and column, the nearest right word with it.
[[nodiscard]] std::expected<Direction, std::vector<mlibs::json::Problem>> read_direction(std::string_view text, std::string_view file);

}  // namespace hanim::timeline
