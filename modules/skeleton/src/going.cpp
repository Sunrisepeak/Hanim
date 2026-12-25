module hanim.skeleton;

import std;
import mlibs.math;
import hanim.core;
import :impl;

namespace hanim::skeleton {

namespace {

namespace det = mlibs::math::det;

constexpr double rate = 240;                          // samples of the way a second
constexpr double longest = 600;                       // seconds a way is planned for at most
constexpr float never = std::numeric_limits<float>::infinity();
constexpr Vec3 upward{0, 1, 0};

float eased(float share) noexcept {
    share = std::clamp(share, 0.0f, 1.0f);
    return share * share * (3 - 2 * share);
}
Quat about_up(float angle) noexcept { return Quat::about(upward, angle); }
float wrapped(float angle) noexcept {
    constexpr float turn = 2 * std::numbers::pi_v<float>;
    return angle - turn * std::floor(angle / turn + 0.5f);
}
double fraction(double value) noexcept { return value - std::floor(value); }
Vec3 foot_of(const Skeleton& skeleton, std::span<const Transform> pose, std::uint32_t ankle) noexcept {
    return at(skeleton, pose, static_cast<std::int32_t>(ankle)).place();
}

}  // namespace

std::expected<Way, Error> Way::plan(const Rig& rig, Going going) {
    const Skeleton& skeleton = rig.skeleton;
    const auto refused = [](std::string text) { return std::unexpected(Error{std::move(text)}); };
    if (going.gaits.empty()) return refused("no gait to go on: give a clip that walks");
    if (going.standing && *going.standing >= rig.clips.size()) return refused("the clip it stands as is not the rig's");
    if (going.hips >= skeleton.size()) return refused("its hips are no joint of the skeleton");
    for (const Limb& leg : going.legs)
        if (leg.end >= skeleton.size() || !below(skeleton, leg.middle, leg.root) || !below(skeleton, leg.end, leg.middle) || !(leg.root == going.hips || below(skeleton, leg.root, going.hips)))
            return refused("a leg is a thigh under the hips, a shin under it and an ankle under that");
    for (std::size_t each = 0; each < going.goes.size(); ++each) {
        const Going::Go& go = going.goes[each];
        if (go.gait >= going.gaits.size()) return refused(std::format("go {}: there is no gait {}", each, go.gait));
        if (!std::isfinite(go.start) || go.start < 0 || (each && go.start < going.goes[each - 1].start)) return refused(std::format("go {}: starts are 0 or later, and rise", each));
        if (!std::isfinite(go.to.x) || !std::isfinite(go.to.z) || mlibs::math::length(go.to) > 1e5f) return refused(std::format("go {}: a place to go to", each));
    }
    if (!(going.gaining > 0) || !(going.turning > 0)) return refused("it gains speed and turns by numbers above 0");

    Way out;
    for (std::size_t side = 0; side < 2; ++side) {
        out.toes_[side] = going.legs[side].end;
        for (std::uint32_t joint = 0; joint < skeleton.size(); ++joint)
            if (skeleton.parents()[joint] == static_cast<std::int32_t>(going.legs[side].end)) {
                out.toes_[side] = joint;
                break;
            }
    }
    // Each gait from its own feet: when each is down, and how fast the ground goes by under one that is.
    constexpr int fine = 120;
    Pose pose(skeleton.size());
    for (const std::uint32_t clip_at : going.gaits) {
        if (clip_at >= rig.clips.size()) return refused("a gait's clip is not the rig's");
        const Clip& clip = rig.clips[clip_at];
        if (!(clip.duration > 0.05f)) return refused(std::format("`{}` is no gait: it lasts no time", clip.name));
        std::array<std::array<Vec3, fine>, 2> feet, toes;
        for (int step = 0; step < fine; ++step) {
            hanim::skeleton::sample(clip, skeleton, clip.duration * static_cast<float>(step) / fine, pose);
            for (std::size_t side = 0; side < 2; ++side) {
                feet[side][static_cast<std::size_t>(step)] = foot_of(skeleton, pose, going.legs[side].end);
                toes[side][static_cast<std::size_t>(step)] = foot_of(skeleton, pose, out.toes_[side]);
            }
        }
        std::array<float, 2> strikes{}, shares{}, touches{};
        float gone = 0, spent = 0;
        for (std::size_t side = 0; side < 2; ++side) {
            float low = never, under = never;
            for (const Vec3& place : feet[side]) low = std::min(low, place.y);
            for (const Vec3& place : toes[side]) under = std::min(under, place.y);
            const auto heel = [&](int step) { return feet[side][static_cast<std::size_t>(step % fine)].y < low + 0.035f; };
            const auto toe = [&](int step) { return toes[side][static_cast<std::size_t>(step % fine)].y < under + 0.02f; };
            const auto down = [&](int step) { return heel(step) || toe(step); };
            // The longest run round the cycle it is down for.
            int best = 0, begins = 0;
            for (int from = 0; from < fine; ++from) {
                if (!down(from) || down(from + fine - 1)) continue;
                int length = 1;
                while (length < fine && down(from + length)) ++length;
                if (length > best) best = length, begins = from;
            }
            if (best == 0) return refused(std::format("`{}` is no gait: a foot of it is never lifted, or never put down", clip.name));
            int touched = 0;
            while (touched < best && !toe(begins + touched)) ++touched;
            if (touched == best) touched = 0;
            strikes[side] = static_cast<float>(begins) / fine, shares[side] = static_cast<float>(best) / fine, touches[side] = static_cast<float>(touched) / fine;
            // How the ground goes by under what is down: the toe once it is, else the ankle.
            for (int step = begins + touched; step + 1 < begins + best - best / 10; ++step) {
                const auto& points = toe(step) ? toes[side] : feet[side];
                gone -= points[static_cast<std::size_t>((step + 1) % fine)].z - points[static_cast<std::size_t>(step % fine)].z;
                spent += clip.duration / fine;
            }
        }
        // A clip with root motion says how fast it goes itself; one in place, by how the ground goes under its feet.
        const float speed = clip.root_motion ? motion(clip, skeleton, 0, clip.duration).moved.z / clip.duration : spent > 0 ? gone / spent : 0;
        if (!(speed > 0.05f)) return refused(std::format("`{}` is no gait: with a foot down it does not go forward (+z is the way it faces)", clip.name));
        out.cycles_.push_back({.clip = clip_at, .duration = clip.duration, .speed = speed, .stride = speed * clip.duration, .offset = strikes[0], .stance = (shares[0] + shares[1]) / 2,
                               .touch = (touches[0] + touches[1]) / 2,
                               .other = static_cast<float>(fraction(strikes[1] - strikes[0]))});
        if (out.cycles_.size() > 1 && !(speed > out.cycles_[out.cycles_.size() - 2].speed * 1.05f))
            return refused(std::format("gaits are given from slow to fast: `{}` goes {:.2f} m/s, the one before {:.2f}", clip.name, speed, out.cycles_[out.cycles_.size() - 2].speed));
        out.speeds_.push_back(speed);
    }
    out.stood_.resize(skeleton.size());
    if (going.standing) hanim::skeleton::sample(rig.clips[*going.standing], skeleton, 0, out.stood_);
    else std::ranges::copy(skeleton.rest(), out.stood_.begin());
    const std::array<Vec3, 2> stood{foot_of(skeleton, out.stood_, going.legs[0].end), foot_of(skeleton, out.stood_, going.legs[1].end)};
    const std::array<Vec3, 2> stood_toes{foot_of(skeleton, out.stood_, out.toes_[0]) - stood[0], foot_of(skeleton, out.stood_, out.toes_[1]) - stood[1]};
    out.going_ = std::move(going);

    // ── the way, a sample at a time ──
    const std::vector<Going::Go>& goes = out.going_.goes;
    const float slowest = out.cycles_.front().speed, gaining = out.going_.gaining;
    const auto stance_at = [&](Vec3 at, float facing, std::size_t side) { return at + rotate(about_up(facing), stood[side]); };
    // A foot set down to stand, its toe with it.
    const auto standing_at = [&](double strike, Vec3 place, float facing, std::size_t side) {
        return Stand{.strike = strike, .lift = never, .at = place, .facing = facing, .touch = strike, .ball = place + rotate(about_up(facing), stood_toes[side]), .lifted = place, .begun = place};
    };
    // (A foot that stands still stays on its toe too: it is what the first step rolls over.)
    for (std::size_t side = 0; side < 2; ++side)
        out.stands_[side] = {{.strike = -never, .lift = never, .at = stood[side], .facing = 0, .touch = -never, .ball = stood[side] + stood_toes[side], .lifted = stood[side], .begun = stood[side], .ending = stood[side]}};
    Pose cycle(skeleton.size()), room(skeleton.size()), stepped(skeleton.size());
    std::vector<float> weights(out.cycles_.size());
    Vec3 at{};
    float facing = 0, speed = 0;
    double phase = 0;
    bool walking = false, there = true;
    std::size_t next = 0, goal = 0;
    bool any = false;
    double rest_from = 0;  // when the last steps are done
    float shown = 0, showing = 0;  // the gait's share, and how fast that changes
    const double dt = 1 / rate;
    for (std::size_t tick = 0;; ++tick) {
        const double time = static_cast<double>(tick) * dt;
        while (next < goes.size() && goes[next].start <= time) goal = next++, any = true, there = false;
        float wanted = 0;
        if (any && !there) {
            const Going::Go& go = goes[goal];
            const Vec3 way{go.to.x - at.x, 0, go.to.z - at.z};
            const float far = mlibs::math::length(way);
            if (far < 0.015f) {
                there = true, at = {go.to.x, 0, go.to.z}, speed = 0;
            } else if (time >= rest_from) {
                const float toward = static_cast<float>(det::atan2(way.x, way.z)), off = wrapped(toward - facing);
                facing = wrapped(facing + std::clamp(off, -out.going_.turning * static_cast<float>(dt), out.going_.turning * static_cast<float>(dt)));
                wanted = std::min(out.cycles_[go.gait].speed, std::sqrt(2 * gaining * far));
                if (std::abs(off) > 1.2f) wanted = std::min(wanted, 0.3f * slowest);
                speed += std::clamp(wanted - speed, -2 * gaining * static_cast<float>(dt), gaining * static_cast<float>(dt));
                speed = std::max(speed, std::min(0.08f, wanted));
                // Near its goal it goes straight to it: it cannot circle it.
                const Vec3 ahead = far < 0.25f ? way * (1 / far) : rotate(about_up(facing), {0, 0, 1});
                at = at + ahead * std::min(speed * static_cast<float>(dt), far);
            }
        }
        // The cadence and each foot's stands.
        const auto mixed = [&](float how_fast) {
            out.mix_at(how_fast, weights);
            Cycle result{.stride = 0, .stance = 0, .touch = 0, .other = 0};
            for (std::size_t each = 0; each < out.cycles_.size(); ++each)
                result.stride += weights[each] * out.cycles_[each].stride, result.stance += weights[each] * out.cycles_[each].stance, result.other += weights[each] * out.cycles_[each].other,
                    result.touch += weights[each] * out.cycles_[each].touch;
            if (how_fast < slowest) result.stride *= std::max(0.6f, how_fast / slowest);
            return result;
        };
        const Cycle now = mixed(speed);
        double before = phase;
        if (speed > 0 && !walking) {
            walking = true;
            // The right foot is lifted first, at once.
            before = fraction(static_cast<double>(now.other) + now.stance) - 1e-4;
        }
        if (walking) phase = before + static_cast<double>(speed / std::max(now.stride, 1e-3f)) * dt;
        // How much of the gait shows, gone over to smoothly: a stop or a start turns no corner.
        float away = shown - eased(speed / (0.3f * slowest));
        Decay(14, dt).step(away, showing);
        shown = eased(speed / (0.3f * slowest)) + away;
        const float moving = std::clamp(shown, 0.0f, 1.0f);
        // The feet as the gaits have them, here.
        std::array<Vec3, 2> feet{}, reach_toe{}, thighs{};
        out.cycled(rig, phase, speed, cycle, room);
        blend(out.stood_, cycle, moving, stepped);
        for (std::size_t side = 0; side < 2; ++side) {
            const Vec3 ankle = foot_of(skeleton, stepped, out.going_.legs[side].end);
            feet[side] = at + rotate(about_up(facing), ankle);
            reach_toe[side] = foot_of(skeleton, stepped, out.toes_[side]) - ankle;
            thighs[side] = at + rotate(about_up(facing), foot_of(skeleton, stepped, out.going_.legs[side].root));
        }
        out.samples_.push_back({.at = at, .facing = facing, .speed = speed, .moving = moving, .phase = phase, .feet = feet, .toes = reach_toe, .thighs = thighs});
        if (walking && speed > 0) {
            for (std::size_t side = 0; side < 2; ++side) {
                std::vector<Stand>& stands = out.stands_[side];
                const double strikes = side == 0 ? 0.0 : static_cast<double>(now.other), lifts = strikes + now.stance;
                const bool planted = time >= stands.back().strike && stands.back().lift == never;
                // The toe down: it stays where it is now, and the ankle rolls about it.
                if (planted && stands.back().touch == std::numeric_limits<double>::infinity() && phase - stands.back().down_at >= now.touch) {
                    Stand& stand = stands.back();
                    const Vec3 offset = rotate(about_up(stand.facing), reach_toe[side]);
                    stand.touch = time, stand.ball = Vec3{stand.at.x + offset.x, stand.at.y + offset.y, stand.at.z + offset.z};
                }
                if (planted && std::floor(phase - lifts) > std::floor(before - lifts)) {
                    Stand& stand = stands.back();
                    stand.lift = time, stand.ending = feet[side];
                    // (Where the ankle leaves from: on the toe's roll, where the toe holds it.)
                    stand.lifted = time >= stand.touch ? stand.ball - rotate(about_up(stand.facing), reach_toe[side]) : stand.at;
                    if (out.stepping_.empty() || out.stepping_.back().second < time) out.stepping_.push_back({time, never});
                } else if (!planted && time > stands.back().lift + 0.08 && std::floor(phase - strikes) > std::floor(before - strikes)) {
                    stands.push_back({.strike = time, .lift = never, .at = feet[side], .facing = facing, .begun = feet[side], .down_at = std::floor(phase - strikes) + strikes});
                }
            }
        }
        if (walking && there) {
            walking = false, speed = 0;
            // The last steps: each foot brought to where it stands here, one after the other.
            double free = time;
            std::array<std::size_t, 2> order{0, 1};
            if (out.stands_[1].back().lift != never) order = {1, 0};
            for (const std::size_t side : order) {
                std::vector<Stand>& stands = out.stands_[side];
                const Vec3 place = stance_at(at, facing, side);
                if (stands.back().lift != never) {
                    const double strike = std::max(time + 0.18, stands.back().lift + 0.3);
                    stands.push_back(standing_at(strike, place, facing, side));
                    free = std::max(free, strike);
                } else if (mlibs::math::length(level(stands.back().at - place)) > 0.03f || std::abs(wrapped(stands.back().facing - facing)) > 0.2f) {
                    const double lift = free + 0.04;
                    Stand& stand = stands.back();
                    stand.lift = lift, stand.ending = place;
                    stand.lifted = lift >= stand.touch ? stand.ball - rotate(about_up(stand.facing), reach_toe[side]) : stand.at;
                    stands.push_back(standing_at(lift + 0.32, place, facing, side));
                    free = lift + 0.32;
                    if (out.stepping_.empty()) out.stepping_.push_back({lift, never});
                }
            }
            if (!out.stepping_.empty() && out.stepping_.back().second == never) out.stepping_.back().second = free;
            rest_from = free;
            out.arrived_ = time;
        }
        if (next >= goes.size() && (there || !any) && !walking && time > rest_from + 0.5) break;
        if (time > longest) return refused(std::format("it has not come to where it goes within {} s", longest));
    }
    // How far the hips come down at each moment, all the way planned: enough for both legs to reach a little bent, the
    // most of it for a moment either side, then smoothed, so that they never jerk down or up.
    std::array<float, 2> length{};
    for (std::size_t side = 0; side < 2; ++side) {
        const Limb& leg = out.going_.legs[side];
        const Vec3 thigh = foot_of(skeleton, out.stood_, leg.root), knee = foot_of(skeleton, out.stood_, leg.middle), ankle = foot_of(skeleton, out.stood_, leg.end);
        length[side] = mlibs::math::length(knee - thigh) + mlibs::math::length(ankle - knee);
    }
    std::vector<float> need(out.samples_.size(), 0.0f);
    for (std::size_t tick = 0; tick < out.samples_.size(); ++tick) {
        const Sample& now = out.samples_[tick];
        for (std::size_t side = 0; side < 2; ++side) {
            const Vec3 target = out.aimed(side, static_cast<double>(tick) * dt, now.feet[side], now.toes[side], now.moving).first;
            const Vec3 way = now.thighs[side] - target;
            const float reach = length[side] * 0.97f, aside = std::min(std::sqrt(way.x * way.x + way.z * way.z), reach * 0.98f);
            need[tick] = std::max(need[tick], way.y - std::sqrt(reach * reach - aside * aside));
        }
    }
    const auto around = static_cast<std::ptrdiff_t>(0.09 * rate), count = static_cast<std::ptrdiff_t>(need.size());
    std::vector<float> most(need.size()), smooth(need.size());
    for (std::ptrdiff_t tick = 0; tick < count; ++tick) {
        float found = 0;
        for (std::ptrdiff_t near = std::max<std::ptrdiff_t>(0, tick - around); near <= std::min(count - 1, tick + around); ++near) found = std::max(found, need[static_cast<std::size_t>(near)]);
        most[static_cast<std::size_t>(tick)] = found;
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (std::ptrdiff_t tick = 0; tick < count; ++tick) {
            float sum = 0;
            for (std::ptrdiff_t near = tick - around / 2; near <= tick + around / 2; ++near) sum += most[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(near, 0, count - 1))];
            smooth[static_cast<std::size_t>(tick)] = sum / static_cast<float>(2 * (around / 2) + 1);
        }
        most = smooth;
    }
    for (std::size_t tick = 0; tick < out.samples_.size(); ++tick) out.samples_[tick].drop = most[tick];
    return out;
}

void Way::mix_at(float how_fast, std::span<float> weights) const noexcept {
    std::ranges::fill(weights, 0.0f);
    if (how_fast <= speeds_.front()) {
        weights.front() = 1;
        return;
    }
    for (std::size_t each = 0; each + 1 < speeds_.size(); ++each)
        if (how_fast < speeds_[each + 1]) {
            // (Eased, so that passing a gait's own speed turns no corner.)
            const float share = eased((how_fast - speeds_[each]) / (speeds_[each + 1] - speeds_[each]));
            weights[each] = 1 - share, weights[each + 1] = share;
            return;
        }
    weights.back() = 1;
}

void Way::cycled(const Rig& rig, double phase, float how_fast, std::span<Transform> out, std::span<Transform> room) const noexcept {
    std::array<float, 8> weights{};
    mix_at(how_fast, std::span(weights).first(std::min(cycles_.size(), weights.size())));
    float had = 0;
    for (std::size_t each = 0; each < cycles_.size() && each < weights.size(); ++each) {
        if (!(weights[each] > 0)) continue;
        const Cycle& cycle = cycles_[each];
        const float time = static_cast<float>(fraction(phase + cycle.offset)) * cycle.duration;
        if (had == 0) {
            hanim::skeleton::sample(rig.clips[cycle.clip], rig.skeleton, time, out);
        } else {
            hanim::skeleton::sample(rig.clips[cycle.clip], rig.skeleton, time, room);
            blend(out, room, weights[each] / (had + weights[each]), out);
        }
        had += weights[each];
    }
}

Way::Sample Way::sampled(double time) const noexcept {
    const double where = std::clamp(time * rate, 0.0, static_cast<double>(samples_.size() - 1));
    const auto before = static_cast<std::size_t>(where);
    const std::size_t after = std::min(before + 1, samples_.size() - 1);
    const float share = static_cast<float>(where - static_cast<double>(before));
    const Sample &one = samples_[before], &other = samples_[after];
    Sample out{.at = one.at + (other.at - one.at) * share,
               .facing = one.facing + wrapped(other.facing - one.facing) * share,
               .speed = one.speed + (other.speed - one.speed) * share,
               .moving = one.moving + (other.moving - one.moving) * share,
               // (A new walk starts its cycle anew: nothing is between.)
               .phase = std::abs(other.phase - one.phase) < 0.5 ? one.phase + (other.phase - one.phase) * share : other.phase};
    for (std::size_t side = 0; side < 2; ++side) out.feet[side] = one.feet[side] + (other.feet[side] - one.feet[side]) * share;
    out.drop = one.drop + (other.drop - one.drop) * share;
    return out;
}

Motion Way::placed(double time) const noexcept {
    const Sample now = sampled(time);
    return {.moved = now.at, .turned = about_up(now.facing)};
}
float Way::moving(double time) const noexcept { return sampled(time).moving; }
float Way::speed(double time) const noexcept { return sampled(time).speed; }

void Way::sample(const Rig& rig, double time, std::span<Transform> out, std::span<Transform> room) const noexcept {
    const Sample now = sampled(time);
    cycled(rig, now.phase, now.speed, out, room);
}

std::optional<Way::Down> Way::down(std::size_t foot, double time) const noexcept {
    if (foot >= 2) return std::nullopt;
    const std::vector<Stand>& stands = stands_[foot];
    const auto next = std::ranges::upper_bound(stands, time, {}, &Stand::strike);
    if (next == stands.begin()) return std::nullopt;
    const Stand& stand = *(next - 1);
    if (time > stand.lift) return std::nullopt;
    return time >= stand.touch ? Down{stand.ball, true} : Down{stand.at, false};
}

std::pair<Vec3, float> Way::aimed(std::size_t side, double time, Vec3 free, Vec3 offset, float moving) const noexcept {
    const std::vector<Stand>& stands = stands_[side];
    const auto next = std::ranges::upper_bound(stands, time, {}, &Stand::strike);
    const Stand& stand = *(next == stands.begin() ? next : next - 1);
    // Where a stand holds the ankle: where its heel struck, or as far from its toe as the foot has it, turned as set down.
    const auto held = [&](const Stand& one) {
        if (time < one.touch && !(one.touch <= one.strike)) return one.at;
        return one.ball - rotate(about_up(one.facing), offset);
    };
    Vec3 target = free;
    if (time <= stand.lift || next == stands.end()) {
        const Vec3 place = held(stand);
        target.x = place.x, target.z = place.z;
        return {target, stand.facing};
    }
    const Stand& comes = *next;
    const float share = static_cast<float>((time - stand.lift) / std::max(comes.strike - stand.lift, 1e-3)), along = eased(share);
    const Vec3 left = stand.lifted - stand.ending, coming = comes.at - comes.begun;
    const Vec3 off = left + (coming - left) * along;
    target.x += off.x, target.z += off.z;
    // Over its first and last sixth it leaves what holds it and comes to rest where the next does: no jump in either.
    const float leaving = 1 - eased(share / 0.16f), nearing = eased((share - 0.84f) / 0.16f);
    if (leaving > 0) {
        const Vec3 place = held(stand);
        target.x += (place.x - target.x) * leaving, target.z += (place.z - target.z) * leaving;
    }
    if (nearing > 0) {
        const Vec3 place = comes.touch <= comes.strike ? held(comes) : comes.at;
        target.x += (place.x - target.x) * nearing, target.z += (place.z - target.z) * nearing;
    }
    // A step taken while it hardly walks lifts the foot itself.
    target.y += 0.07f * static_cast<float>(det::sin(std::numbers::pi * std::clamp(share, 0.0f, 1.0f))) * (1 - moving);
    return {target, stand.facing + wrapped(comes.facing - stand.facing) * along};
}

void Way::plant(const Skeleton& skeleton, double time, std::span<Transform> pose) const noexcept {
    // How much the legs are put: all of it from just before the first step to just after the last.
    float weight = 0;
    for (const auto& [from, to] : stepping_) weight = std::max(weight, std::min(eased(static_cast<float>(time - from + 0.25) / 0.25f), eased(static_cast<float>(to + 0.3 - time) / 0.3f)));
    if (!(weight > 0)) return;
    const Sample now = sampled(time);
    const Quat back = conjugate(about_up(now.facing));
    std::array<Vec3, 2> targets{};
    std::array<Quat, 2> turned{};
    for (std::size_t side = 0; side < 2; ++side) {
        const At ankle = at(skeleton, pose, static_cast<std::int32_t>(going_.legs[side].end));
        const Vec3 offset = at(skeleton, pose, static_cast<std::int32_t>(toes_[side])).place() - ankle.place();
        const auto [target, facing] = aimed(side, time, now.feet[side], offset, now.moving);
        targets[side] = rotate(back, target - now.at);
        turned[side] = mlibs::math::normalized(about_up(wrapped(facing - now.facing)) * ankle.turned);
    }
    // The hips come down as planned.
    if (now.drop > 0) {
        const At above = at(skeleton, pose, parent_of(skeleton, going_.hips));
        const Vec3 column{above.matrix.at(0, 0), above.matrix.at(0, 1), above.matrix.at(0, 2)};
        const float size = mlibs::math::length(column);
        pose[going_.hips].translation = pose[going_.hips].translation + rotate(conjugate(above.turned), Vec3{0, -now.drop * weight, 0}) * (size > 0 ? 1 / size : 1.0f);
    }
    for (std::size_t side = 0; side < 2; ++side) {
        const Limb& leg = going_.legs[side];
        // A foot in the air that the leg cannot quite reach comes short of it gently, the knee never snapping straight.
        const Vec3 thigh = at(skeleton, pose, static_cast<std::int32_t>(leg.root)).place(), knee = at(skeleton, pose, static_cast<std::int32_t>(leg.middle)).place(),
                   ankle = at(skeleton, pose, static_cast<std::int32_t>(leg.end)).place();
        const float length = mlibs::math::length(knee - thigh) + mlibs::math::length(ankle - knee);
        const Vec3 way = targets[side] - thigh;
        const float far = mlibs::math::length(way), soft = 0.975f * length, most = 0.999f * length;
        Vec3 target = targets[side];
        if (far > soft) {
            const float eased_to = soft + (most - soft) * (1 - static_cast<float>(det::exp(static_cast<double>(-(far - soft) / (most - soft)))));
            target = thigh + way * (eased_to / far);
        }
        static_cast<void>(reach(skeleton, pose, leg, target, weight, turned[side]));
    }
}

}  // namespace hanim::skeleton
