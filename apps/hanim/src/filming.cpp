module hanim.studio;

import std;
import :filming;
import :placing;

namespace hanim::studio {

namespace {

using hanim::document::MoveKey;
using hanim::document::WorldPoint;
using hanim::document::MoveWords;
using hanim::document::StepKind;
namespace linear = ::mlibs::math;

Vec3 mix(const Vec3& from, const Vec3& to, double part) { return {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part, from.z + (to.z - from.z) * part}; }
double mix(double from, double to, double part) { return from + (to - from) * part; }
double eased(double local, double duration, const Ease& ease) { return ease(duration > 0 ? std::clamp(local / duration, 0.0, 1.0) : 1.0); }
bool follows(const std::optional<WorldPoint>& point) { return point && !point->node.empty(); }
bool follows(const MoveWords& words) {
    return follows(words.focus) || !words.subject.node.empty() ||
           std::ranges::any_of(words.keys, [](const MoveKey& key) { return follows(key.at) || follows(key.look); });
}
// How far a hand has the eye and what is looked at from where they are said to be.
std::array<Vec3, 2> wander(const MoveWords& hand, double time) {
    if (!(hand.amount > 0)) return {};
    const auto of = [&](int channel) {
        const double across = channel * 7.31 + 0.5;
        return hand.amount * (linear::gradient_noise(time * hand.rate + 0.37, across, hand.seed).value +
                              0.4 * linear::gradient_noise(time * hand.rate * 2.7 + 0.61, across + 3.17, hand.seed).value);
    };
    return {Vec3{of(0), of(1), of(2)}, Vec3{of(3), of(4), of(5)}};
}

}  // namespace

Filming::Filming(std::shared_ptr<const MoveWords> first) : first_(std::move(first)), followed_(first_ && follows(*first_)) {}

void Filming::add(double start, const hanim::document::StepSpec& step, Ease ease) {
    if (!step.moves) return;
    const double otherwise = step.kind == StepKind::camera_orbit ? 4.0 : step.kind == StepKind::camera_hand ? 0.5 : 1.5;
    Move move{.kind = step.kind, .start = start, .duration = step.duration ? step.duration->count() : otherwise, .ease = ease, .words = step.moves,
              .radius = step.radius, .from = step.from, .around = step.around, .height = step.height, .distance = step.distance,
              .keep_framing = step.keep_framing, .after_followed = followed_};
    if (step.kind == StepKind::camera_hand) {
        hands_.push_back(std::move(move));
        return;
    }
    followed_ = followed_ || follows(*step.moves);
    moves_.push_back(std::move(move));
}

Vec3 Filming::point(const WorldPoint& point, double time, const PoseOf& pose_of) const {
    if (point.node.empty()) return point.plus;
    const auto at = [&](double moment) { return from_node(point, pose_of(point.node, point.joint, moment)); };
    if (!(point.lag > 0)) return at(time);
    // Where it was a while ago, smoothed: a tent about that moment, as wide each way as the lag, looked at thirty times a
    // second on its own beat, so that the same moments are asked from every frame.
    constexpr double beat = 1.0 / 30;
    const double wide = std::max(point.lag, beat), middle = time - point.lag;
    Vec3 sum{};
    double all = 0;
    for (auto tick = static_cast<std::int64_t>(std::floor((middle - wide) / beat)) + 1; tick * beat < middle + wide; ++tick) {
        const double moment = tick * beat, weight = 1 - std::abs(moment - middle) / wide;
        if (!(weight > 0)) continue;
        const Vec3 there = at(std::max(moment, 0.0));
        sum = {sum.x + there.x * weight, sum.y + there.y * weight, sum.z + there.z * weight};
        all += weight;
    }
    return all > 0 ? Vec3{sum.x / all, sum.y / all, sum.z / all} : at(std::max(middle, 0.0));
}

Filming::State Filming::state(std::size_t count, double time, const PoseOf& pose_of) const {
    State out;
    if (count == 0) {
        if (!first_) return out;
        if (!first_->keys.empty()) {
            const MoveKey& key = first_->keys.front();
            if (key.at) out.eye = point(*key.at, time, pose_of);
            if (key.look) out.look = point(*key.look, time, pose_of);
            out.field_of_view = key.field_of_view.value_or(out.field_of_view);
            out.roll = key.roll.value_or(0);
        }
        if (first_->focus) out.focus = point(*first_->focus, time, pose_of);
        out.aperture = first_->aperture.value_or(0);
        return out;
    }
    const Move& move = moves_[count - 1];
    const double local = time - move.start;
    const State from = state(count - 1, move.after_followed ? time : move.start, pose_of);
    const double part = eased(local, move.duration, move.ease);
    const MoveWords& words = *move.words;
    out = from;
    const auto orientation = [](const State& one) { return one.kept.value_or(facing(one.eye, one.look)); };
    switch (move.kind) {
        case StepKind::camera_to: {
            const MoveKey& key = words.keys.front();
            if (key.at) out.eye = mix(from.eye, point(*key.at, time, pose_of), part);
            if (key.look) out.look = mix(from.look, point(*key.look, time, pose_of), part);
            if (key.field_of_view) out.field_of_view = mix(from.field_of_view, *key.field_of_view, part);
            if (key.roll) out.roll = mix(from.roll, *key.roll, part);
            if (key.at || key.look) out.kept.reset();
            break;
        }
        case StepKind::camera_through: {
            // Eight numbers through the keys, from where it is: a key that says nothing of one keeps the key before's.
            std::vector<double> times{0};
            std::vector<std::array<double, 8>> keys{{from.eye.x, from.eye.y, from.eye.z, from.look.x, from.look.y, from.look.z, from.field_of_view, from.roll}};
            for (const MoveKey& key : words.keys) {
                std::array<double, 8> next = keys.back();
                if (key.at) {
                    const Vec3 at = point(*key.at, time, pose_of);
                    next[0] = at.x, next[1] = at.y, next[2] = at.z;
                }
                if (key.look) {
                    const Vec3 look = point(*key.look, time, pose_of);
                    next[3] = look.x, next[4] = look.y, next[5] = look.z;
                }
                next[6] = key.field_of_view.value_or(next[6]), next[7] = key.roll.value_or(next[7]);
                times.push_back(key.time);
                keys.push_back(next);
                if (key.at || key.look) out.kept.reset();
            }
            std::array<double, 8> now{};
            std::vector<double> one(keys.size());
            for (std::size_t lane = 0; lane < now.size(); ++lane) {
                for (std::size_t index = 0; index < keys.size(); ++index) one[index] = keys[index][lane];
                now[lane] = smooth_through(times, one, local);
            }
            out.eye = {now[0], now[1], now[2]}, out.look = {now[3], now[4], now[5]}, out.field_of_view = now[6], out.roll = now[7];
            break;
        }
        case StepKind::camera_orbit: {
            const Vec3 centre = point(words.subject, time, pose_of);
            const CameraPose pose = anim::camera::orbit(centre, move.radius,
                                                        {.from = move.from, .turn = move.around, .height = move.height, .duration = seconds(move.duration),
                                                         .ease = move.ease, .field_of_view = from.field_of_view})
                                        .value(seconds(local));
            out.eye = pose.eye, out.look = centre;
            out.kept.reset();
            break;
        }
        case StepKind::camera_dolly: {
            const Vec3 subject = point(words.subject, time, pose_of);
            const CameraPose pose = anim::camera::dolly({from.eye, orientation(from), from.field_of_view}, subject, move.distance,
                                                        {.duration = seconds(move.duration), .ease = move.ease, .keep_framing = move.keep_framing})
                                        .value(seconds(local));
            out.eye = pose.eye, out.kept = pose.orientation, out.look = subject, out.field_of_view = pose.field_of_view;
            break;
        }
        case StepKind::focus_to: {
            if (words.focus) out.focus = mix(from.focus.value_or(from.look), point(*words.focus, time, pose_of), part);
            out.aperture = mix(from.aperture, words.aperture.value_or(from.aperture > 0 ? from.aperture : 0.03), part);
            break;
        }
        default: break;
    }
    return out;
}

std::array<Vec3, 2> Filming::held(std::size_t count, double time) const {
    if (count == 0) return first_ ? wander(*first_, time) : std::array<Vec3, 2>{};
    const Move& move = hands_[count - 1];
    const double part = eased(time - move.start, move.duration, move.ease);
    const std::array<Vec3, 2> to = wander(*move.words, time);
    if (part >= 1) return to;
    const std::array<Vec3, 2> from = held(count - 1, time);
    return {mix(from[0], to[0], part), mix(from[1], to[1], part)};
}

Shot Filming::at(double time, const PoseOf& pose_of) const {
    const auto begun = [time](const std::vector<Move>& moves) {
        return static_cast<std::size_t>(std::ranges::upper_bound(moves, time, {}, &Move::start) - moves.begin());
    };
    const State now = state(begun(moves_), time, pose_of);
    const std::array<Vec3, 2> hand = held(begun(hands_), time);
    const Vec3 eye{now.eye.x + hand[0].x, now.eye.y + hand[0].y, now.eye.z + hand[0].z};
    const Vec3 look{now.look.x + hand[1].x, now.look.y + hand[1].y, now.look.z + hand[1].z};
    Rotation orientation = now.kept.value_or(facing(eye, look));
    CameraPose pose{eye, orientation, now.field_of_view};
    if (now.roll != 0) {
        const Vec3 ahead = pose.forward();
        pose.orientation = linear::Quat::about({static_cast<float>(ahead.x), static_cast<float>(ahead.y), static_cast<float>(ahead.z)}, static_cast<float>(now.roll)) * orientation;
    }
    Shot out{.pose = pose, .look = look, .sharp = std::nullopt, .aperture = now.aperture};
    if (now.focus) out.sharp = std::hypot(now.focus->x - eye.x, now.focus->y - eye.y, now.focus->z - eye.z);
    return out;
}

}  // namespace hanim::studio
