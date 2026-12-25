// hanim.timeline:markers (HA6): the marker track — markers by kind and found by time, steps aligned to them (snapped,
// following one for one, held for the beat), the kinds and strength through the timeline's file, and the same
// answers for the same markers however they were given.
import std;
import hanim.core;
import hanim.timeline;
import mlibs.time;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace tl = hanim::timeline;
using mlibs::time::Flicks;

namespace {

constexpr mlibs::time::Rate rate{60, 1};

Flicks at(std::int64_t frame) { return rate.frame_time(frame); }

tl::Timeline show() {
    tl::Timeline out;
    out.rate = rate;
    // Beats on every 30th frame (half a second), an onset between, a cue and a chapter; given out of order.
    out.markers = {{at(60), "beat 3", tl::MarkerKind::beat, 1.0f},  {at(0), "beat 1", tl::MarkerKind::beat, 0.9f},  {at(30), "beat 2", tl::MarkerKind::beat, 0.8f},
                   {at(45), "onset", tl::MarkerKind::onset, 0.5f}, {at(10), "cut", tl::MarkerKind::cue},           {at(0), "intro", tl::MarkerKind::chapter}};
    return out;
}

}  // namespace

static UTest cases{"hanim.timeline markers", [] {
    "a track is the markers of a kind in time order; none named: all of them"_test = [] {
        const tl::Timeline timeline = show();
        const auto beats = tl::track(timeline, tl::MarkerKind::beat);
        expect(eq(beats.size(), std::size_t{3}));
        expect(beats[0].name == "beat 1" && beats[1].name == "beat 2" && beats[2].name == "beat 3") << "in time order, not as given";
        expect(near(beats[1].strength, 0.8, 1e-6));
        const auto everything = tl::track(timeline);
        expect(eq(everything.size(), std::size_t{6}));
        for (std::size_t index = 1; index < everything.size(); ++index) expect(everything[index - 1].at <= everything[index].at);
        expect(tl::track(timeline, tl::MarkerKind::word).empty());
        expect(tl::seconds_of(beats) == std::vector<double>{0.0, 0.5, 1.0}) << "as seconds, for a recipe";
    };

    "found by time: the one after, the one before, the nearest (the earlier on a tie), those between"_test = [] {
        const auto beats = tl::track(show(), tl::MarkerKind::beat);
        expect(tl::after(beats, at(1))->name == "beat 2" && tl::after(beats, at(30))->name == "beat 2" && tl::after(beats, at(30), true)->name == "beat 3");
        expect(!tl::after(beats, at(61)).has_value()) << "none past the last";
        expect(tl::before(beats, at(29))->name == "beat 1" && tl::before(beats, at(30))->name == "beat 2");
        expect(!tl::before(beats, at(-1)).has_value());
        expect(tl::nearest(beats, at(14))->name == "beat 1" && tl::nearest(beats, at(16))->name == "beat 2");
        expect(tl::nearest(beats, at(15))->name == "beat 1") << "equally near: the earlier";
        expect(!tl::nearest({}, at(0)).has_value());
        const auto inside = tl::between(beats, at(0), at(60));
        expect(eq(inside.size(), std::size_t{2})) << "from included, to excluded";
    };

    "snap: each step starts at the nearest beat within the tolerance, else where it was; lengths kept"_test = [] {
        const auto beats = tl::track(show(), tl::MarkerKind::beat);
        const std::vector<tl::Placed> steps{{at(3), at(20)}, {at(27), at(10)}, {at(48), at(5)}, {at(100), at(5)}};
        const auto near_ones = tl::align(steps, beats, {.how = tl::Alignment::snap, .tolerance = at(6)});
        expect(near_ones[0].at == at(0) && near_ones[1].at == at(30)) << "within 6 frames: onto the beat";
        expect(near_ones[2].at == at(48)) << "12 frames from the nearest: stays";
        expect(near_ones[3].at == at(100)) << "far from every beat: stays";
        for (std::size_t index = 0; index < steps.size(); ++index) expect(near_ones[index].length == steps[index].length);
        const auto anywhere = tl::align(steps, beats, {.how = tl::Alignment::snap});
        expect(anywhere[2].at == at(60) && anywhere[3].at == at(60)) << "no tolerance: always the nearest";
    };

    "follow: the k-th step on the k-th beat (after `skip`), on at the last gap past the last beat"_test = [] {
        const auto beats = tl::track(show(), tl::MarkerKind::beat);
        const std::vector<tl::Placed> steps{{at(5), at(10)}, {at(15), at(10)}, {at(25), at(10)}, {at(35), at(10)}, {at(45), at(10)}};
        const auto placed = tl::align(steps, beats, {.how = tl::Alignment::follow});
        expect(placed[0].at == at(0) && placed[1].at == at(30) && placed[2].at == at(60)) << "one beat each";
        expect(placed[3].at == at(90) && placed[4].at == at(120)) << "then at the last gap (30 frames)";
        const auto skipped = tl::align(steps, beats, {.how = tl::Alignment::follow, .skip = 1});
        expect(skipped[0].at == at(30) && skipped[1].at == at(60) && skipped[2].at == at(90)) << "the first beat skipped";
        // Given in another order, the steps still follow in the order they are on the timeline.
        const std::vector<tl::Placed> shuffled{steps[2], steps[0], steps[1]};
        const auto again = tl::align(shuffled, beats, {.how = tl::Alignment::follow});
        expect(again[1].at == at(0) && again[2].at == at(30) && again[0].at == at(60));
        // One beat alone: the others keep their own distances from it.
        const std::vector<tl::Marker> lone{{at(20), "only", tl::MarkerKind::beat, 1.0f}};
        const auto from_one = tl::align(steps, lone, {.how = tl::Alignment::follow});
        expect(from_one[0].at == at(20) && from_one[1].at == at(30) && from_one[4].at == at(60));
    };

    "hold: a step waits for the next beat and never starts early"_test = [] {
        const auto beats = tl::track(show(), tl::MarkerKind::beat);
        const std::vector<tl::Placed> steps{{at(0), at(5)}, {at(1), at(5)}, {at(30), at(5)}, {at(31), at(5)}, {at(90), at(5)}};
        const auto held = tl::align(steps, beats, {.how = tl::Alignment::hold});
        expect(held[0].at == at(0) && held[1].at == at(30) && held[2].at == at(30) && held[3].at == at(60)) << "on a beat: stays; after one: waits";
        expect(held[4].at == at(90)) << "past the last beat: stays";
        for (std::size_t index = 0; index < steps.size(); ++index) expect(held[index].at >= steps[index].at);
    };

    "no markers, no steps: the steps as they are; the same answer however the markers were given"_test = [] {
        const std::vector<tl::Placed> steps{{at(3), at(5)}};
        expect(tl::align(steps, {}, {}) == steps);
        expect(tl::align({}, tl::track(show()), {}).empty());
        auto markers = tl::track(show(), tl::MarkerKind::beat);
        const auto first = tl::align(steps, markers, {});
        std::ranges::reverse(markers);
        expect(tl::align(steps, markers, {}) == first) << "snapped to the same beat from a reversed list";
    };

    "kinds and strengths go through the timeline's file, and a document with a kind that is not one is refused"_test = [] {
        // A file keeps its markers in time order (a timeline given them otherwise is refused: `check`).
        tl::Timeline timeline = show();
        timeline.markers = tl::track(timeline);
        const std::string written = tl::write_timeline(timeline);
        const auto read = tl::read_timeline(written, "show.timeline.xdef.json");
        expect(read.has_value()) << (read ? "" : read.error().front().text());
        if (!read) return;
        expect(read->markers.size() == timeline.markers.size());
        const auto beats = tl::track(*read, tl::MarkerKind::beat);
        expect(eq(beats.size(), std::size_t{3}) && near(beats[1].strength, 0.8, 1e-6)) << "the beats and what they weigh";
        expect(tl::track(*read, tl::MarkerKind::onset).size() == 1u && tl::track(*read, tl::MarkerKind::chapter).size() == 1u);
        expect(tl::write_timeline(*read) == written) << "written back as itself";
        const auto wrong = tl::read_timeline(R"({ "$format": "timeline@1", "timeline": { "rate": 60, "markers": [{ "at": 0, "name": "x", "kind": "downbeat" }] } })", "x.timeline.xdef.json");
        expect(!wrong.has_value() && wrong.error().front().at == "/timeline/markers/0/kind") << (wrong ? "" : wrong.error().front().text());
    };
}};
