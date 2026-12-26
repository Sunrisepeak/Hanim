// A camera's courses, each sampled over its whole course: an orbit keeps its distance and its subject in the
// middle of the view, at the pace of its ease; a dolly moves along its line of sight, and as a dolly zoom holds
// its subject's size while the field of view widens; a follow sits behind where its subject was and looks at
// where it is; a look-at turns in place to its subject, then keeps it in the middle. Every course gives the
// same bits however its times are reached.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using hanim::seconds;
namespace linear = mlibs::math;

namespace {

constexpr double pi = 3.14159265358979323846;

bool close_to(double one, double other, double within) { return std::abs(one - other) <= within; }
double distance(hanim::Vec3 one, hanim::Vec3 other) {
    return std::sqrt((one.x - other.x) * (one.x - other.x) + (one.y - other.y) * (one.y - other.y) + (one.z - other.z) * (one.z - other.z));
}
linear::Vec3 narrow(hanim::Vec3 at) { return {static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z)}; }
// Where `point` is seen by the camera: x and y on the screen (−1 … 1 across its height), and how far ahead.
struct Seen {
    double x = 0, y = 0, ahead = 0;
};
Seen seen(const hanim::CameraPose& pose, hanim::Vec3 point) {
    const auto in_camera = linear::point(pose.view(), narrow(point));
    const double half = std::tan(pose.field_of_view / 2);
    return {in_camera.x / (-in_camera.z * half), in_camera.y / (-in_camera.z * half), -in_camera.z};
}
bool same_bits(const hanim::CameraPose& one, const hanim::CameraPose& other) {
    return one.eye == other.eye && one.orientation == other.orientation && one.field_of_view == other.field_of_view;
}

}  // namespace

static UTest cases{"hanim.camera", [] {

    "a pose: its view undoes its placement; facing a point puts it straight ahead"_test = [] {
        const hanim::Vec3 eye{3, 2, 5}, target{0, 1, 0};
        const hanim::CameraPose pose{eye, hanim::facing(eye, target), 0.9};
        const auto at = seen(pose, target);
        expect(close_to(at.x, 0, 1e-6) && close_to(at.y, 0, 1e-6) && close_to(at.ahead, distance(eye, target), 1e-5));
        const auto there = linear::point(pose.view() * pose.placement().matrix(), {1, -2, 3});
        expect(linear::length(there - linear::Vec3{1, -2, 3}) < 1e-5f);
        expect(close_to(pose.forward().y, (target.y - eye.y) / distance(eye, target), 1e-6));
        expect(hanim::facing({0, 0, 0}, {0, 5, 0}) == hanim::Rotation{}) << "up along the line of sight: none";
        expect(hanim::facing({0, 0, 0}, {0, 0, -1}) == hanim::Rotation{}) << "down −Z: the identity";
    };

    "orbit: the same distance all round, its centre in the middle, the angle at the ease's pace, both ends exact"_test = [] {
        const hanim::Vec3 centre{1, 0.5, -2};
        const auto course = hanim::anim::camera::orbit(centre, 4, {.from = 0.3, .turn = pi, .height = 3, .duration = seconds(5), .ease = hanim::ease::linear});
        expect(course.duration() == seconds(5));
        for (int step = 0; step <= 20; ++step) {
            const double time = step * 0.25;
            const auto pose = course.value(seconds(time));
            expect(close_to(distance(pose.eye, centre), 5, 1e-9)) << "at " << time;
            const auto at = seen(pose, centre);
            expect(close_to(at.x, 0, 2e-6) && close_to(at.y, 0, 2e-6)) << "the centre in the middle at " << time;
            const double angle = std::atan2(pose.eye.x - centre.x, pose.eye.z - centre.z);
            expect(close_to(std::remainder(angle - (0.3 + pi * time / 5), 2 * pi), 0, 1e-9)) << "at the pace";
            expect(close_to(pose.eye.y, centre.y + 3, 1e-12));
        }
        expect(same_bits(course.value(seconds(5)), course.value(seconds(9)))) << "held at its end";
    };

    "dolly: along the line of sight, the orientation kept; as a dolly zoom the subject keeps its size and the field widens"_test = [] {
        const hanim::Vec3 subject{0, 1, 0}, eye{0, 1, 10};
        const hanim::CameraPose start{eye, hanim::facing(eye, subject), 0.5};
        const auto push = hanim::anim::camera::dolly(start, subject, 6, {.duration = seconds(2), .ease = hanim::ease::linear});
        const auto zoom = hanim::anim::camera::dolly(start, subject, 6, {.duration = seconds(2), .ease = hanim::ease::linear, .keep_framing = true});
        const hanim::Vec3 corner{1, 2, 0};  // a point beside the subject, at its distance
        const auto framed = seen(start, corner);
        double field = start.field_of_view;
        for (const double time : {0.0, 0.3, 0.8, 1.2, 1.7, 2.0}) {
            const auto pushed = push.value(seconds(time)), zoomed = zoom.value(seconds(time));
            expect(close_to(pushed.eye.z, 10 - 3 * time, 1e-12) && pushed.eye.x == 0 && pushed.eye.y == 1);
            expect(pushed.orientation == start.orientation && pushed.field_of_view == start.field_of_view);
            const auto held = seen(zoomed, corner);
            expect(close_to(held.x, framed.x, 1e-6) && close_to(held.y, framed.y, 1e-6)) << "held at " << time;
            expect(zoomed.field_of_view >= field) << "widening";
            field = zoomed.field_of_view;
        }
        expect(close_to(field, 2 * std::atan(std::tan(0.25) * 10 / 4), 1e-12));
        const auto behind = seen(zoom.value(seconds(2)), {0, 2, -10});
        expect(std::abs(behind.y) < std::abs(seen(start, {0, 2, -10}).y)) << "what is behind shrinks away";
    };

    "follow: behind where the subject was a lag ago, looking at where it is, continuous through its keys"_test = [] {
        hanim::Aim runner;
        runner.key(seconds(0), {0, 0, 0}).key(seconds(2), {10, 0, 0}, hanim::ease::linear).key(seconds(3), {10, 0, -6});
        const auto course = hanim::anim::camera::follow(runner, {.offset = {0, 2, 6}, .lag = seconds(0.5)});
        expect(course.duration() == seconds(3.5));
        hanim::CameraPose previous = course.value(seconds(0));
        for (int step = 1; step <= 70; ++step) {
            const double time = step * 0.05;
            const auto pose = course.value(seconds(time));
            const auto was = runner.value(seconds(time - 0.5)), now = runner.value(seconds(time));
            expect(close_to(distance(pose.eye, {was.x, was.y + 2, was.z + 6}), 0, 1e-12));
            const auto at = seen(pose, now);
            expect(close_to(at.x, 0, 2e-6) && close_to(at.y, 0, 2e-6) && at.ahead > 0) << "the subject in the middle at " << time;
            expect(distance(pose.eye, previous.eye) < 0.4 && linear::angle_between(pose.orientation, previous.orientation) < 0.3) << "no jump at " << time;
            previous = pose;
        }
    };

    "look at: from the pose it has, turning in place along the shorter arc, then keeping a moving subject in the middle"_test = [] {
        const hanim::CameraPose start{{0, 1, 5}, hanim::Rotation{}, 0.8};
        hanim::Aim bird;
        bird.key(seconds(0), {6, 4, 0}).key(seconds(3), {-6, 4, 0});
        const auto course = hanim::anim::camera::look_at(start, bird, {.duration = seconds(1), .ease = hanim::ease::linear});
        expect(same_bits(course.value(seconds(0)), start));
        double left = 10;
        for (const double time : {0.1, 0.25, 0.5, 0.75, 0.9}) {
            const auto pose = course.value(seconds(time));
            expect(pose.eye == start.eye);
            const auto toward = hanim::facing(start.eye, bird.value(seconds(time)));
            const double gap = linear::angle_between(pose.orientation, toward), whole = linear::angle_between(start.orientation, toward);
            expect(close_to(gap, (1 - time) * whole, 2e-6)) << "turned " << time << " of the way";
            left = gap;
        }
        expect(left < 0.2);
        for (const double time : {1.0, 1.5, 2.2, 3.0}) {
            const auto at = seen(course.value(seconds(time)), bird.value(seconds(time)));
            expect(close_to(at.x, 0, 2e-6) && close_to(at.y, 0, 2e-6)) << "in the middle at " << time;
        }
    };

    "every course: the same bits however its times are reached"_test = [] {
        const std::array courses{hanim::anim::camera::orbit({0, 0, 0}, 3), hanim::anim::camera::dolly({{0, 0, 4}}, {0, 0, 0}, 2, {.keep_framing = true}),
                                 hanim::anim::camera::follow(hanim::still({1, 2, 3})), hanim::anim::camera::look_at({{0, 0, 4}}, hanim::still({3, 0, 0}))};
        for (const auto& course : courses) {
            std::vector<hanim::CameraPose> forward;
            for (int step = 0; step <= 30; ++step) forward.push_back(course.value(seconds(step * 0.2)));
            for (int step = 30; step >= 0; --step) expect(same_bits(course.value(seconds(step * 0.2)), forward[static_cast<std::size_t>(step)]));
        }
    };
}};
