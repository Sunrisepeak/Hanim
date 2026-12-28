// A turn through keys (anim::turn_through, hanim's RotationCourse by squad): the program's node.rotation is the
// course's value at every moment, through every key, and its angular velocity is the same on both sides of each key
// (C1), where slerp key to key changes it there (C0); the rotation channel turns at an even angular speed under a
// plain `to` (slerp).
import std;
import hanim.engine;
import mcpplibs.mtest;

using namespace hanim;
using namespace mcpplibs::mtest;

namespace {

ObjectDescription node() { return {{{.id = "box"}}}; }

struct Frames {
    std::vector<FramePart> parts;
    std::vector<ShapeCubic> cubics;
    std::vector<double> values;
    std::vector<float> effects;
    explicit Frames(const PreparedProgram& p)
        : parts(p.tracks()[0].requirements.parts), cubics(p.tracks()[0].requirements.cubics), values(p.tracks()[0].requirements.values),
          effects(p.tracks()[0].max_effect_parameters) {}
    Rotation at(const PreparedProgram& p, double t) {
        const auto s = p.sample(0, seconds(t), {parts, cubics, values}, effects);
        expect(fatal(s.has_value())) << (s ? "" : s.error().text());
        return s->geometry.value(0, ch::node_rotation).value_or(Rotation{});
    }
};

// The angle between two turns: of the turn from one to the other (conj(a)·b), by its vector part's length — exact
// for small angles, where acos of a dot product near 1 is noise in floats.
double angle(const Rotation& a, const Rotation& b) {
    const double x = double(a.w) * b.x - double(a.x) * b.w - double(a.y) * b.z + double(a.z) * b.y;
    const double y = double(a.w) * b.y + double(a.x) * b.z - double(a.y) * b.w - double(a.z) * b.x;
    const double z = double(a.w) * b.z - double(a.x) * b.y + double(a.y) * b.x - double(a.z) * b.w;
    const double w = double(a.w) * b.w + double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
    return 2 * std::atan2(std::sqrt(x * x + y * y + z * z), std::abs(w));
}

}  // namespace

static UTest cases{"hanim.turn", [] {

    "through keys by squad: the course's value everywhere, every key reached, angular velocity continuous at the keys"_test = [] {
        Engine engine = *Engine::make();
        const auto box = *engine.create_object(node());
        const std::array keys{Rotation{}, mlibs::math::Quat::about({0, 1, 0}, 1.2f), mlibs::math::Quat::about({1, 0, 0}, 0.9f) * mlibs::math::Quat::about({0, 1, 0}, 1.2f),
                              mlibs::math::Quat::about({0, 0, 1}, -0.6f)};
        const auto plan = engine.prepare(anim::turn_through(part(box, "box"), keys, seconds(3)));
        expect(fatal(plan.has_value())) << (plan ? "" : plan.error().text());
        expect(std::abs(plan->duration().count() - 3) < 1e-12);
        const RotationCourse course = RotationCourse::through(keys, seconds(3));
        Frames frames(*plan);
        double worst = 0;
        for (int step = 0; step <= 300; ++step) worst = std::max(worst, angle(frames.at(*plan, step / 100.0), course.value(seconds(step / 100.0))));
        expect(worst < 1e-5) << "the program is the course: " << worst << " rad apart at most";
        for (std::size_t key = 0; key < keys.size(); ++key) expect(angle(frames.at(*plan, key * 1.0), keys[key]) < 1e-5) << "key " << key;
        // Angular speed just before and after each inner key, by squad and by slerp key to key.
        const double h = 1e-3;
        const auto plain = engine.prepare(sequence({anim::to(part(box, "box"), ch::node_rotation = keys[1]).duration(seconds(1)).easing(ease::linear),
                                                    anim::to(part(box, "box"), ch::node_rotation = keys[2]).duration(seconds(1)).easing(ease::linear),
                                                    anim::to(part(box, "box"), ch::node_rotation = keys[3]).duration(seconds(1)).easing(ease::linear)}));
        expect(fatal(plain.has_value()));
        Frames slerped(*plain);
        for (const double at : {1.0, 2.0}) {
            const double before = angle(frames.at(*plan, at - h), frames.at(*plan, at)) / h, after = angle(frames.at(*plan, at), frames.at(*plan, at + h)) / h;
            const double turn = angle(frames.at(*plan, at - h), frames.at(*plan, at + h)) / (2 * h);
            std::println("    at {} s: squad {:.4f} | {:.4f} rad/s (through {:.4f}); slerp {:.4f} | {:.4f}", at, before, after, turn,
                         angle(slerped.at(*plain, at - h), slerped.at(*plain, at)) / h, angle(slerped.at(*plain, at), slerped.at(*plain, at + h)) / h);
            expect(std::abs(before - after) < 0.01 * std::max(before, after)) << "C1 at " << at << ": " << before << " vs " << after;
            expect(std::abs(turn - (before + after) / 2) < 0.01 * turn) << "no corner: the turn across the key is the same speed";
        }
        const double slerp_before = angle(slerped.at(*plain, 1 - h), slerped.at(*plain, 1)) / h, slerp_after = angle(slerped.at(*plain, 1), slerped.at(*plain, 1 + h)) / h;
        expect(std::abs(slerp_before - slerp_after) > 0.05 * slerp_before) << "slerp key to key changes speed at the key (the comparison)";
    };

    "a plain turn is slerp: an even angular speed over its whole course"_test = [] {
        Engine engine = *Engine::make();
        const auto box = *engine.create_object(node());
        const auto target = mlibs::math::Quat::about({1, 1, 0}, 2.0f);
        const auto plan = engine.prepare(anim::to(part(box, "box"), ch::node_rotation = target).duration(seconds(2)).easing(ease::linear));
        expect(fatal(plan.has_value()));
        Frames frames(*plan);
        double least = 1e9, most = 0;
        for (int step = 0; step < 40; ++step) {
            const double speed = angle(frames.at(*plan, step / 20.0), frames.at(*plan, (step + 1) / 20.0)) * 20;
            least = std::min(least, speed), most = std::max(most, speed);
        }
        expect(std::abs(most - 1.0) < 1e-4 && std::abs(least - 1.0) < 1e-4) << least << " … " << most << " rad/s";
    };

    "keys refused: none, or a duration that is not one"_test = [] {
        Engine engine = *Engine::make();
        const auto box = *engine.create_object(node());
        expect(!engine.prepare(anim::turn_through(part(box, "box"), {}, seconds(1))).has_value());
        const std::array one{Rotation{}};
        expect(!engine.prepare(anim::turn_through(part(box, "box"), one, seconds(-1))).has_value());
    };
}};
