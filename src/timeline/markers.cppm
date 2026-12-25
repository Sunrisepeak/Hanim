// hanim.timeline:markers — the marker track (HA6): the named instants of a timeline by what they mark (a cue, a beat,
// an onset, a narrated word, a chapter), found by time, and steps placed against them.
//
// Markers come from a person (a cue at the cut), from the sound (mlibs.signal's beats and onsets) or from a
// narration's words; what they share is an instant, a name and a strength. A step that should land on the beat is
// `align`ed to the track: snapped to the nearest marker, made to follow the markers one for one, or held until the
// next. Every function is a pure function of the markers and the steps, in exact time (flicks).
//
//     const auto beats = hanim::timeline::track(show, hanim::timeline::MarkerKind::beat);
//     const std::vector<Placed> steps{{0, frame}, {2 * frame, frame}};
//     const auto placed = hanim::timeline::align(steps, beats, {.how = Alignment::follow});
export module hanim.timeline:markers;

import std;
import :model;

export namespace hanim::timeline {

// The markers of one kind, in time order; `kind` none: all of them. A timeline keeps its markers by time already
// (`check` says when not); this does not rely on it.
[[nodiscard]] std::vector<Marker> track(const Timeline& timeline, std::optional<MarkerKind> kind = {});

// Where in a track a time falls: the first marker at or after it (`after`; `strictly`: after it), the last at or before
// it (`before`), the nearest (`nearest`, the earlier when both are as near). None for an empty track or none there.
[[nodiscard]] std::optional<Marker> after(std::span<const Marker> markers, Flicks time, bool strictly = false);
[[nodiscard]] std::optional<Marker> before(std::span<const Marker> markers, Flicks time);
[[nodiscard]] std::optional<Marker> nearest(std::span<const Marker> markers, Flicks time);

// The markers within `from` (included) and `to` (excluded).
[[nodiscard]] std::vector<Marker> between(std::span<const Marker> markers, Flicks from, Flicks to);

// The instants of a track, as seconds (what a recipe such as `on_beats` takes).
[[nodiscard]] std::vector<double> seconds_of(std::span<const Marker> markers);

// A step on the timeline: where it starts and how long it lasts.
struct Placed {
    Flicks at = 0, length = 0;
    // Written out: GCC 16.1 crashes on a defaulted comparison here once an importer uses it.
    friend constexpr bool operator==(const Placed& one, const Placed& other) noexcept { return one.at == other.at && one.length == other.length; }
};

// How steps are placed against a track:
//   snap     each starts at the nearest marker within `tolerance` of its start (any distance when `tolerance` is 0),
//            else where it was;
//   follow   the k-th step (by start) starts at the (`skip` + k)-th marker; past the last marker the steps go on at
//            the last two markers' distance (a track of one marker: at the steps' own distances from it);
//   hold     each starts at the first marker at or after its start: a step waits for the beat, and never starts early;
//            past the last marker it stays.
// A step keeps its length. The result is in the order of the steps given.
enum class Alignment : std::uint8_t { snap, follow, hold };
struct AlignOptions {
    Alignment     how = Alignment::snap;
    Flicks        tolerance = 0;
    std::size_t   skip = 0;
};
[[nodiscard]] std::vector<Placed> align(std::span<const Placed> steps, std::span<const Marker> markers, const AlignOptions& options = {});

}  // namespace hanim::timeline
