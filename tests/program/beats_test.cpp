// on_beats (HA6): a pulse on each beat of a marker track — a cue starts exactly at its beat and peaks half a cue
// later, rests between, skips a beat that falls inside the last cue, takes every n-th beat from the m-th, and
// refuses beats that are not times.
import std;
import hanim.engine;
import mcpplibs.mtest;

using namespace hanim;
using mcpplibs::mtest::UTest, mcpplibs::mtest::expect, mcpplibs::mtest::operator""_test;

namespace {
template <class T, class E>
T take(std::expected<T, E> result) {
    if constexpr (requires { result.error().text(); })
        expect(bool(result)) << (result ? std::string() : result.error().text());
    else
        expect(bool(result));
    if (!result) std::abort();
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}
ObjectDescription square() {
    const std::array edges{ShapeSegment::line({20, -20}), ShapeSegment::line({20, 20}), ShapeSegment::line({-20, 20})};
    return {{{.id = "box", .local = {.tx = 100, .ty = 100}, .contours = {take(Contour::copy({{-20, -20}, edges, true}))}, .fill = Rgba{.2f, .5f, 1, 1}}}};
}
struct Run {
    Engine      engine = take(Engine::make());
    ObjectRef   box = take(engine.create_object(square()));
    PlaybackRef playback;
    double      length = 0;
    explicit Run(const std::function<Program(ObjectRef)>& make) {
        playback = take(engine.play(make(box)));
        take(engine.pause(playback));
        length = take(engine.inspect(playback)).duration.count();
    }
    double scale_at(double t) {
        take(engine.seek(playback, seconds(t)));
        return take(engine.frame(playback, 0)).geometry.parts[0].local.sx;
    }
};
}  // namespace

static UTest cases{"hanim.on_beats", [] {
    "a pulse on each beat: it starts at the beat, peaks half a cue on, ends at rest; between beats the object rests"_test = [] {
        const std::vector<double> beats{0.5, 1.0, 1.5};
        Run run([&](ObjectRef box) { return anim::on_beats(box, beats); });
        expect(std::abs(run.length - 1.68) < 1e-9) << run.length << ": the last beat and a cue of 0.18 s";
        for (const double beat : beats) {
            expect(std::abs(run.scale_at(beat) - 1) < 1e-9) << "at the beat: at rest, the cue starts";
            expect(std::abs(run.scale_at(beat + 0.09) - 1.08) < 1e-9) << "half a cue on: the peak, " << run.scale_at(beat + 0.09);
            expect(std::abs(run.scale_at(beat + 0.18) - 1) < 1e-9) << "the cue ends at rest";
            expect(run.scale_at(beat + 0.045) > 1.0 && run.scale_at(beat + 0.045) < 1.08) << "on its way up";
        }
        expect(std::abs(run.scale_at(0.3) - 1) < 1e-9 && std::abs(run.scale_at(0.8) - 1) < 1e-9) << "between beats: at rest";
    };

    "beats in any order and a doubled one are the same beats; one inside the last cue is not used"_test = [] {
        const std::vector<double> given{1.0, 0.5, 0.5, 0.6, 1.5};
        const std::vector<double> sorted{0.5, 0.6, 1.0, 1.5};
        Run run([&](ObjectRef box) { return anim::on_beats(box, given); });
        Run once([&](ObjectRef box) { return anim::on_beats(box, sorted); });
        expect(std::abs(run.length - once.length) < 1e-12);
        for (const double t : {0.5, 0.59, 0.6, 0.65, 0.69, 0.7, 1.09, 1.59}) expect(std::abs(run.scale_at(t) - once.scale_at(t)) < 1e-12) << t;
        expect(std::abs(run.scale_at(0.59) - 1.08) < 0.05) << "the cue of 0.5 still runs at 0.59 (peak at 0.59)";
        expect(std::abs(run.scale_at(0.69) - 1) < 1e-9) << "no second cue started at 0.6, inside the first (it would peak at 0.69)";
    };

    "every n-th beat from the m-th, a few at most; no beat used is a program of no length"_test = [] {
        const std::vector<double> beats{0.5, 1.0, 1.5, 2.0, 2.5, 3.0};
        Run run([&](ObjectRef box) { return anim::on_beats(box, beats, {.first = 1, .every = 2, .count = 2}); });
        expect(std::abs(run.scale_at(1.0 + 0.09) - 1.08) < 1e-9) << "the second beat";
        expect(std::abs(run.scale_at(2.0 + 0.09) - 1.08) < 1e-9) << "the fourth";
        expect(std::abs(run.scale_at(0.5 + 0.09) - 1) < 1e-9 && std::abs(run.scale_at(1.5 + 0.09) - 1) < 1e-9 && std::abs(run.scale_at(3.0 + 0.09) - 1) < 1e-9) << "the others not";
        expect(std::abs(run.length - 2.18) < 1e-9);
        const std::vector<double> none;
        Run empty([&](ObjectRef box) { return anim::on_beats(box, none); });
        expect(empty.length == 0);
    };

    "a beat that is not a time, a cue that is not a duration: refused"_test = [] {
        Engine engine = take(Engine::make());
        const ObjectRef box = take(engine.create_object(square()));
        const std::vector<double> negative{-0.1, 1.0}, not_a_number{std::numeric_limits<double>::quiet_NaN()};
        expect(!engine.play(anim::on_beats(box, negative)).has_value());
        expect(!engine.play(anim::on_beats(box, not_a_number)).has_value());
        const std::vector<double> fine{1.0};
        expect(!engine.play(anim::on_beats(box, fine, {.cue = {.duration = seconds(-1)}})).has_value());
    };
}};
