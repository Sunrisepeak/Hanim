// Rotations, placements and paths in space, sampled over their whole course: a rotation tweens along the
// shorter arc at an even angular speed (not lane by lane), keyframes stay on the great arcs, a spring turns by
// angular velocity about the axis toward its target and settles exactly, an interrupted or reversed motion
// keeps its value and its angular velocity across the takeover, a glide ends where it said; a placement's
// translation and scale go by lane; a path in space is walked at an even speed with a frame that does not
// twist (parallel transport).
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using hanim::seconds;
namespace linear = mlibs::math;

namespace {

constexpr double pi = 3.14159265358979323846;

bool close_to(double one, double other, double within) { return std::abs(one - other) <= within; }
bool close_to(linear::Vec3 one, linear::Vec3 other, float within) {
    return linear::length(one - other) <= within;
}
bool close_to(hanim::Vec3 one, hanim::Vec3 other, double within) {
    return close_to(one.x, other.x, within) && close_to(one.y, other.y, within) && close_to(one.z, other.z, within);
}
double turned(const hanim::Rotation& from, const hanim::Rotation& to) { return linear::angle_between(from, to); }
// The angular velocity in the rotation's own frame, from two samples `step` apart.
linear::Vec3 spin(const hanim::Rotation& here, const hanim::Rotation& next, double step) {
    return linear::log(linear::conjugate(here) * linear::aligned(next, here)) * static_cast<float>(2.0 / step);
}
linear::Vec3 as_vector(const std::array<double, 3>& lanes) {
    return {static_cast<float>(lanes[0]), static_cast<float>(lanes[1]), static_cast<float>(lanes[2])};
}
bool unit(const hanim::Rotation& rotation) { return close_to(linear::dot(rotation, rotation), 1.0, 4e-7); }

}  // namespace

static UTest cases{"hanim.space", [] {

    "a rotation tweens along the shorter arc at an even angular speed; both ends exact; its velocity the arc over the time"_test = [] {
        const hanim::Rotation from = linear::Quat::about({0, 1, 0}, 0.3f);
        const hanim::Rotation to = linear::Quat::about({1, 1, 0}, 2.9f);
        const hanim::Tween<hanim::Rotation> tween{.from = from, .to = to, .duration = seconds(2), .ease = hanim::ease::linear};
        expect(tween.value(seconds(0)) == from && tween.value(seconds(2)) == to);
        const double whole = turned(from, to);
        for (int step = 1; step < 16; ++step) {
            const double share = step / 16.0;
            const auto here = tween.value(seconds(2 * share));
            expect(unit(here));
            expect(close_to(turned(from, here), share * whole, 2e-6)) << "at " << share << ": " << turned(from, here);
            expect(close_to(turned(here, to), (1 - share) * whole, 2e-6));
        }
        // Lane by lane the same two would not be: halfway between the lanes is off the even pace.
        const auto lanes_from = hanim::lanes<hanim::Rotation>::to(from), lanes_to = hanim::lanes<hanim::Rotation>::to(to);
        hanim::lanes_of<hanim::Rotation> quarter{};
        for (std::size_t lane = 0; lane < 4; ++lane) quarter[lane] = lanes_from[lane] + (lanes_to[lane] - lanes_from[lane]) * 0.25;
        expect(std::abs(turned(from, linear::normalized(hanim::lanes<hanim::Rotation>::from(quarter))) - 0.25 * whole) > 0.02);
        // The velocity: the arc's axis in its own frame, the whole angle over the two seconds, at every middle.
        const auto velocity = as_vector(tween.velocity(seconds(0.7)));
        expect(close_to(linear::length(velocity), whole / 2, 1e-5));
        expect(close_to(spin(tween.value(seconds(0.7)), tween.value(seconds(0.7001)), 0.0001), velocity, 2e-3f));
    };

    "keyframed rotations: each key exact, each segment on its great arc, the shorter way when a key is written negated"_test = [] {
        const auto a = linear::Quat::about({0, 0, 1}, 0.0f), b = linear::Quat::about({0, 0, 1}, 1.2f), c = linear::Quat::about({1, 0, 0}, 1.0f);
        const hanim::Rotation negated_c{-c.x, -c.y, -c.z, -c.w};
        hanim::Track<hanim::Rotation> track;
        track.key(seconds(0), a).key(seconds(1), b).key(seconds(3), negated_c);
        expect(track.value(seconds(0)) == a && track.value(seconds(1)) == b && track.value(seconds(3)) == negated_c);
        expect(close_to(turned(a, track.value(seconds(0.5))), 0.6, 1e-6));
        const double arc = turned(b, c);
        for (const double time : {1.25, 1.5, 2.0, 2.75}) {
            const auto here = track.value(seconds(time));
            expect(close_to(turned(b, here) + turned(here, c), arc, 4e-6)) << "on the arc at " << time;
            expect(close_to(turned(b, here), (time - 1) / 2 * arc, 4e-6));
        }
    };

    "a spring on a rotation turns by angular velocity about the axis to its target, without overshoot when critically damped, and settles exactly"_test = [] {
        const hanim::Rotation from = linear::Quat::about({0, 0, 1}, 1.5f), to{};
        const hanim::Spring<hanim::Rotation> spring{.from = from, .to = to, .params = hanim::SpringParams::response(0.5, 0)};
        double previous = turned(from, to);
        const double settle = spring.settle_time().count();
        expect(settle > 0.2 && settle < 3);
        for (double time = 0.02; time < settle; time += settle / 23) {
            const auto here = spring.value(seconds(time));
            expect(unit(here));
            const double left = turned(here, to);
            expect(left <= previous + 1e-7) << "no overshoot at " << time;
            const auto axis = linear::log(here);
            expect(std::abs(axis.x) < 1e-6f && std::abs(axis.y) < 1e-6f) << "about z throughout";
            previous = left;
        }
        expect(spring.value(spring.settle_time()) == to && spring.value(seconds(settle + 1)) == to);
        // With a spin about another axis to begin with, it swings out about it and comes back.
        const hanim::Spring<hanim::Rotation> spun{.from = from, .to = to, .initial_velocity = {4, 0, 0}, .params = hanim::springs::standard};
        const auto early = linear::log(linear::conjugate(from) * spun.value(seconds(0.05)));  // in its own frame
        expect(early.x > 0.05f) << "the spin carried it about its own x";
        expect(spun.value(spun.settle_time()) == to);
    };

    "an interrupted rotation keeps its value and its angular velocity; reversed, the same; any order of seeking, the same bits"_test = [] {
        hanim::Motion<hanim::Rotation> motion{hanim::Rotation{}};
        const auto there = linear::Quat::about({0, 1, 0}, 2.0f), elsewhere = linear::Quat::about({1, 0, 1}, -1.3f);
        motion.spring_to(seconds(0), there, hanim::springs::gentle);
        motion.spring_to(seconds(0.3), elsewhere, hanim::springs::standard);  // interrupted mid-flight
        motion.tween_to(seconds(0.7), hanim::Rotation{}, seconds(0.4), hanim::ease::in_out_cubic);  // reversed home
        motion.spring_to(seconds(0.9), there, hanim::springs::wobbly);  // and turned back again
        constexpr double tiny = 1e-6;
        for (const double takeover : {0.3, 0.9}) {
            const auto before = motion.value(seconds(takeover - tiny)), after = motion.value(seconds(takeover));
            expect(turned(before, after) < 1e-5) << "no jump at " << takeover;
            const auto spin_before = as_vector(motion.velocity(seconds(takeover - tiny)));
            const auto spin_after = as_vector(motion.velocity(seconds(takeover)));
            expect(close_to(spin_before, spin_after, 2e-3f * std::max(1.0f, linear::length(spin_after))))
                << "the spin carried across " << takeover << ": " << linear::length(spin_before) << " → " << linear::length(spin_after);
            expect(linear::length(spin_after) > 0.5f) << "it was still turning";
            std::println("    takeover at {}: jump {:.1e} rad, spin {:.4f} → {:.4f} rad/s", takeover, turned(before, after), linear::length(spin_before), linear::length(spin_after));
        }
        // The velocity it states is the one its values show, at many middles of every segment.
        for (const double time : {0.1, 0.2, 0.45, 0.6, 0.8, 1.0, 1.3, 1.7}) {
            const auto stated = as_vector(motion.velocity(seconds(time)));
            const auto shown = spin(motion.value(seconds(time)), motion.value(seconds(time + 1e-4)), 1e-4);
            expect(close_to(stated, shown, 5e-3f * std::max(1.0f, linear::length(stated)))) << "at " << time;
            expect(unit(motion.value(seconds(time))));
        }
        const double end = motion.settle_time(seconds(1)).count();
        expect(motion.value(seconds(end)) == there && motion.settled(seconds(end)));
        // Seeking: backwards, shuffled, the same bits as forwards.
        std::vector<double> times;
        for (int step = 0; step <= 40; ++step) times.push_back(step * end / 40);
        std::vector<hanim::Rotation> forward;
        for (const double time : times) forward.push_back(motion.value(seconds(time)));
        for (std::size_t index = times.size(); index-- > 0;) expect(motion.value(seconds(times[index])) == forward[index]);
    };

    "a glide on a rotation turns about a fixed axis, slowing, and ends where it said"_test = [] {
        const hanim::Decay<hanim::Rotation> glide{.from = hanim::Rotation{}, .velocity = {0, 3, 0}, .params = {.rate = 0.995, .rest = {.delta = 1e-5, .speed = 1e-4}}};
        const auto destination = glide.destination();
        double previous = 0;
        for (const double time : {0.05, 0.1, 0.2, 0.4, 0.8}) {
            const auto here = glide.value(seconds(time));
            const double angle = turned(hanim::Rotation{}, here);
            expect(angle > previous) << "it keeps turning the same way";
            previous = angle;
        }
        expect(close_to(turned(glide.value(seconds(30)), destination), 0, 2e-5));
        expect(close_to(turned(hanim::Rotation{}, destination), 3 * (-0.001 / std::log(0.995)), 1e-5)) << "speed × τ (τ = 1 ms / −ln 0.995)";
    };

    "a placement: translation and scale by lane, rotation by slerp; ends exact; its spring settles on it"_test = [] {
        const hanim::Placement from{.translation = {0, 0, 0}, .rotation = {}, .scale = {1, 1, 1}};
        const hanim::Placement to{.translation = {4, -2, 8}, .rotation = linear::Quat::about({0, 1, 0}, 1.6f), .scale = {2, 2, 0.5f}};
        const hanim::Tween<hanim::Placement> tween{.from = from, .to = to, .duration = seconds(1), .ease = hanim::ease::linear};
        expect(tween.value(seconds(0)).matrix() == from.matrix() && tween.value(seconds(1)).matrix() == to.matrix());
        for (const double share : {0.25, 0.5, 0.75}) {
            const auto here = tween.value(seconds(share));
            expect(close_to(here.translation, to.translation * static_cast<float>(share), 1e-5f));
            expect(close_to(here.scale, linear::mix(from.scale, to.scale, static_cast<float>(share)), 1e-5f));
            expect(close_to(turned(from.rotation, here.rotation), share * 1.6, 2e-6));
        }
        hanim::Motion<hanim::Placement> motion{from};
        motion.spring_to(seconds(0), to).spring_to(seconds(0.2), from);
        expect(close_to(motion.value(seconds(0.2 - 1e-7)).translation, motion.value(seconds(0.2)).translation, 1e-5f));
        const double end = motion.settle_time(seconds(0.2)).count();
        expect(motion.value(seconds(end)).matrix() == from.matrix());
    };

    "a path in space: walked at an even speed, facing along it, its up carried without twist"_test = [] {
        // A helix: three quarters of two turns of radius 2 rising 3, as cubics.
        hanim::MotionPath3D helix;
        helix.move_to({2, 0, 0});
        constexpr int quarters = 8;
        constexpr double handle = 0.5522847498 * 2;
        for (int quarter = 0; quarter < quarters; ++quarter) {
            const double a0 = quarter * pi / 2, a1 = (quarter + 1) * pi / 2, y0 = quarter * 0.375, y1 = (quarter + 1) * 0.375;
            const hanim::Vec3 p0{2 * std::cos(a0), y0, -2 * std::sin(a0)}, p1{2 * std::cos(a1), y1, -2 * std::sin(a1)};
            const hanim::Vec3 t0{-std::sin(a0), 0, -std::cos(a0)}, t1{-std::sin(a1), 0, -std::cos(a1)};
            helix.cubic_to({p0.x + t0.x * handle, y0 + 0.125, p0.z + t0.z * handle}, {p1.x - t1.x * handle, y1 - 0.125, p1.z - t1.z * handle}, p1);
        }
        const double length = helix.length();
        expect(close_to(length, quarters * std::sqrt(std::pow(pi, 2) + 0.375 * 0.375), 0.05)) << length;
        constexpr int steps = 400;
        double least = 1e9, most = 0, twist = 0, bend = 0;
        for (int step = 0; step < steps; ++step) {
            const auto here = helix.at(step / double(steps)), next = helix.at((step + 1) / double(steps));
            const double apart = std::sqrt(std::pow(next.position.x - here.position.x, 2) + std::pow(next.position.y - here.position.y, 2) + std::pow(next.position.z - here.position.z, 2));
            least = std::min(least, apart), most = std::max(most, apart);
            expect(unit(here.orientation));
            const auto facing = linear::rotate(here.orientation, {0, 0, -1});
            expect(close_to(facing, {static_cast<float>(here.tangent.x), static_cast<float>(here.tangent.y), static_cast<float>(here.tangent.z)}, 2e-3f)) << "facing along it at " << step;
            // The frame's turn between two samples about its own axes: about −Z (the way) is twist.
            const auto turn = spin(here.orientation, next.orientation, 1.0);
            twist += std::abs(turn.z), bend += linear::length(turn);
        }
        std::println("    helix: speed spread {:.5f}, twist {:.2e} of a turn {:.4f} rad", most / least - 1, twist, bend);
        expect(most / least < 1.01) << "even speed: " << least << " … " << most;
        expect(twist < 0.01 * bend) << "twist " << twist << " of " << bend;
        // A circle in the ground plane keeps +Y up the whole way round.
        hanim::MotionPath3D ring;
        ring.move_to({1, 0, 0}).cubic_to({1, 0, -0.5523}, {0.5523, 0, -1}, {0, 0, -1}).cubic_to({-0.5523, 0, -1}, {-1, 0, -0.5523}, {-1, 0, 0});
        for (const double share : {0.0, 0.2, 0.5, 0.8, 1.0})
            expect(close_to(linear::rotate(ring.at(share).orientation, {0, 1, 0}), {0, 1, 0}, 1e-5f)) << "up at " << share;
        // A straight line down −Z is the placement at rest, moved.
        hanim::MotionPath3D line;
        line.move_to({0, 1, 0}).line_to({0, 1, -10});
        const auto middle = line.placement(0.5);
        expect(close_to(middle.translation, {0, 1, -5}, 1e-6f) && close_to(turned(middle.rotation, {}), 0, 1e-6));
    };

    "a course along a path: from its start to its end through the ease, by arc length"_test = [] {
        auto path = std::make_shared<hanim::MotionPath3D>();
        path->move_to({0, 0, 0}).line_to({0, 0, -4}).line_to({4, 0, -4});
        const hanim::PathCourse course{.path = path, .duration = seconds(2), .ease = hanim::ease::linear, .delay = seconds(0.5)};
        expect(course.value(seconds(0)).translation == linear::Vec3{0, 0, 0} && course.value(seconds(0.5)).translation == linear::Vec3{0, 0, 0});
        expect(close_to(course.value(seconds(1.5)).translation, {0, 0, -4}, 1e-5f)) << "the corner at half the length";
        expect(close_to(course.value(seconds(2.0)).translation, {2, 0, -4}, 1e-5f));
        expect(close_to(linear::rotate(course.value(seconds(2.0)).rotation, {0, 0, -1}), {1, 0, 0}, 1e-5f)) << "turned at the corner";
        expect(course.value(seconds(9)).matrix() == path->placement(1).matrix());
    };
}};
