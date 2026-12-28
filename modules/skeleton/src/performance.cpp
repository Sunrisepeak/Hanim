module hanim.skeleton;

import std;
import mlibs.math;
import hanim.core;
import :impl;

namespace hanim::skeleton {

std::size_t Performance::places() const noexcept {
    std::size_t count = 0;
    for (const Reach& reach : reaches) count = std::max<std::size_t>(count, reach.place + 1u);
    for (const Look& look : looks) count = std::max<std::size_t>(count, look.place + 1u);
    return count;
}

Quat turned(const Performance::Turn& turn, double time) noexcept {
    if (turn.keys.empty()) return {};
    const auto next = std::ranges::upper_bound(turn.keys, time, {}, &Performance::Key::time);
    if (next == turn.keys.begin()) return turn.keys.front().turn;
    const Performance::Key& from = *(next - 1);
    if (next == turn.keys.end()) return from.turn;
    return mlibs::math::slerp(from.turn, next->turn, static_cast<float>(from.ease((time - from.time) / (next->time - from.time))));
}

namespace {

// The joints that turn so that `joint` goes somewhere: it and `above` of the ones over it, from the topmost.
std::expected<std::vector<std::uint32_t>, Error> line_to(const Skeleton& skeleton, std::uint32_t joint, std::uint32_t above, std::string_view who) {
    std::vector<std::uint32_t> out{joint};
    for (std::int32_t at = skeleton.parents()[joint]; at >= 0 && out.size() <= above; at = skeleton.parents()[static_cast<std::size_t>(at)]) out.push_back(static_cast<std::uint32_t>(at));
    if (out.size() <= above) return std::unexpected(Error{std::format("{}: {} joints above `{}` asked to turn, and it has {}", who, above, skeleton.names()[joint], out.size() - 1)});
    std::ranges::reverse(out);
    return out;
}

}  // namespace

std::expected<Performer, Error> Performer::make(std::shared_ptr<const Rig> rig, Performance performance) {
    if (!rig) return std::unexpected(Error{"no rig"});
    const Skeleton& skeleton = rig->skeleton;
    const auto refused = [](std::string text) { return std::unexpected(Error{std::move(text)}); };
    double before = -std::numeric_limits<double>::infinity();
    for (std::size_t index = 0; index < performance.plays.size(); ++index) {
        const Performance::Play& play = performance.plays[index];
        if (play.clip >= rig->clips.size()) return refused(std::format("play {}: clip {}: the rig has {}", index, play.clip, rig->clips.size()));
        if (!std::isfinite(play.start) || play.start < before) return refused(std::format("play {}: starts rise", index));
        if (!std::isfinite(play.speed)) return refused(std::format("play {}: its speed is not a number", index));
        if (!(play.fade >= 0) || !std::isfinite(play.fade)) return refused(std::format("play {}: a fade is 0 seconds or more", index));
        if (play.on && *play.on >= skeleton.size()) return refused(std::format("play {}: joint {}: the skeleton has {}", index, *play.on, skeleton.size()));
        if (!(play.mix >= 0 && play.mix <= 1) || !(play.until > play.start)) return refused(std::format("play {}: its mix is 0 to 1, and it is left after it starts", index));
        before = play.start;
    }
    for (std::size_t index = 0; index < performance.turns.size(); ++index) {
        const Performance::Turn& turn = performance.turns[index];
        if (turn.joint >= skeleton.size()) return refused(std::format("turn {}: joint {}: the skeleton has {}", index, turn.joint, skeleton.size()));
        if (turn.keys.empty()) return refused(std::format("turn {}: a joint is turned by one key at least", index));
        double last = -std::numeric_limits<double>::infinity();
        for (const Performance::Key& key : turn.keys) {
            if (!std::isfinite(key.time) || key.time <= last) return refused(std::format("turn {}: keys rise in time", index));
            last = key.time;
        }
    }
    const auto share = [](float value) { return value >= 0 && value <= 1; };
    const auto timed = [](const Performance::When& when) { return when.until > when.start && std::isfinite(when.fade) && when.fade >= 0; };
    std::vector<Chain> chains;
    for (std::size_t index = 0; index < performance.reaches.size(); ++index) {
        const Performance::Reach& reach = performance.reaches[index];
        const std::string who = std::format("reach {}", index);
        if (reach.joint >= skeleton.size()) return refused(std::format("{}: joint {}: the skeleton has {}", who, reach.joint, skeleton.size()));
        if (reach.bends < 1 || reach.bends >= Chain::most) return refused(std::format("{}: 1 to {} joints turn", who, Chain::most - 1));
        if (!share(reach.mix)) return refused(std::format("{}: its mix is 0 to 1", who));
        if (!timed(reach.when)) return refused(std::format("{}: it ends after it starts, its fade 0 s or longer", who));
        auto joints = line_to(skeleton, reach.joint, reach.bends, who);
        if (!joints) return std::unexpected(std::move(joints.error()));
        chains.push_back({.joints = std::move(*joints)});
    }
    // What it holds itself is where its hand is: neither the reach to it nor a later one may move what holds it.
    const auto moves = [&](std::size_t from, std::uint32_t holder) {
        for (std::size_t index = from; index < chains.size(); ++index) {
            const std::uint32_t top = chains[index].joints.front();
            if (holder == top || below(skeleton, holder, top)) return true;
        }
        return false;
    };
    for (std::size_t index = 0; index < performance.reaches.size(); ++index) {
        const Performance::Reach& reach = performance.reaches[index];
        if (!reach.own) continue;
        for (const std::uint32_t by : reach.own->by) {
            if (by >= skeleton.size()) return refused(std::format("reach {}: it holds by no joint of the skeleton", index));
            if (moves(index, by))
                return refused(std::format("reach {}: it reaches for what `{}` holds and moves `{}` doing it (or a reach after it does): reach with the other hand, or write it after the reaches that move the holding one",
                                           index, skeleton.names()[by], skeleton.names()[by]));
        }
    }
    std::vector<skeleton::Look> eyes;
    for (std::size_t index = 0; index < performance.looks.size(); ++index) {
        const Performance::Look& look = performance.looks[index];
        const std::string who = std::format("look {}", index);
        if (look.joint >= skeleton.size()) return refused(std::format("{}: joint {}: the skeleton has {}", who, look.joint, skeleton.size()));
        if (look.shared < 1 || !share(look.mix) || !(look.most >= 0)) return refused(std::format("{}: 1 joint or more turns, its mix is 0 to 1, and it turns 0 radians or more", who));
        if (!timed(look.when)) return refused(std::format("{}: it ends after it starts, its fade 0 s or longer", who));
        if (mlibs::math::length(look.facing) < 1e-6f) return refused(std::format("{}: it faces some way", who));
        auto joints = line_to(skeleton, look.joint, look.shared - 1, who);
        if (!joints) return std::unexpected(std::move(joints.error()));
        // The way it looks at rest, in its own space.
        const Quat rest = at(skeleton, skeleton.rest(), static_cast<std::int32_t>(look.joint)).turned;
        eyes.push_back({.joints = std::move(*joints), .facing = rotate(conjugate(rest), mlibs::math::normalized(look.facing)), .most = look.most});
    }
    std::optional<Way> way;
    if (performance.going) {
        auto planned = Way::plan(*rig, *performance.going);
        if (!planned) return std::unexpected(std::move(planned.error()));
        way = std::move(*planned);
    }
    Performer made(std::move(rig), std::move(performance));
    made.way_ = std::move(way);
    for (std::uint32_t index = 0; index < made.performance_.plays.size(); ++index) {
        const Performance::Play& play = made.performance_.plays[index];
        if (!play.on) {
            made.base_.push_back(index);
        } else {
            made.over_.push_back(index);
            made.masks_.push_back(made.rig_->skeleton.mask(*play.on));
        }
    }
    // Each cut from one play on the whole to the next, found once: from what shows then, as it moves.
    {
        constexpr double gap = 1.0 / 240;
        const std::size_t joints = made.rig_->skeleton.size();
        made.cuts_.resize(made.base_.size());
        Pose earlier(joints), shown(joints), next(joints), after(joints);
        for (std::size_t index = 1; index < made.base_.size(); ++index) {
            const Performance::Play& play = made.performance_.plays[made.base_[index]];
            if (!(play.fade > 0)) continue;
            made.whole(play.start, index - 1, shown);
            made.whole(play.start - gap, index - 1, earlier);
            made.sample(play, play.start, next);
            made.sample(play, play.start + gap, after);
            made.cuts_[index].start(earlier, shown, static_cast<float>(gap), next, after, static_cast<float>(gap), static_cast<float>(play.fade));
        }
        for (const Inertia& cut : made.cuts_) made.going_over_ = cut;  // (room for one, made once)
    }
    made.chains_ = std::move(chains);
    made.eyes_ = std::move(eyes);
    made.pose(0);
    return made;
}

Performer::Performer(std::shared_ptr<const Rig> rig, Performance performance) : rig_(std::move(rig)), performance_(std::move(performance)) {
    const std::size_t joints = rig_->skeleton.size();
    pose_.resize(joints), other_.resize(joints), room_.resize(joints), weights_.resize(joints), model_.resize(joints), skin_.resize(joints);
    apart_.resize(performance_.reaches.size()), unseen_.resize(performance_.looks.size()), held_.resize(performance_.looks.size());
}

void Performer::sample(const Performance::Play& play, double time, std::span<Transform> out) const noexcept {
    const Clip& clip = rig_->clips[play.clip];
    double at = std::max(0.0, time - play.start) * play.speed;
    const double length = clip.duration;
    if (play.loop && length > 0) {
        at = std::fmod(at, length);
        if (at < 0) at += length;
    } else {
        at = play.speed < 0 ? std::max(0.0, length + at) : std::min(at, length);
    }
    hanim::skeleton::sample(clip, rig_->skeleton, static_cast<float>(at), out);
}

void Performer::breathe(double time, float share, std::span<Transform> pose) {
    const Skeleton& skeleton = rig_->skeleton;
    const Performance::Still& still = *performance_.still;
    // Its own phases, from its seed: two figures breathe apart.
    const auto phase = [&](std::uint64_t which) {
        std::uint64_t mixed = (still.seed + which) * 0x9E3779B97F4A7C15ull;
        mixed ^= mixed >> 31;
        return static_cast<double>(mixed % 4096) / 4096 * mlibs::math::det::two_pi;
    };
    const auto wave = [&](double seconds, std::uint64_t which) {
        return static_cast<float>(mlibs::math::det::sin(mlibs::math::det::two_pi * time / seconds + phase(which)));
    };
    if (still.chest) {
        const At chest = at(skeleton, pose, static_cast<std::int32_t>(*still.chest));
        const Vec3 across = mlibs::math::rotate(mlibs::math::conjugate(chest.turned), Vec3{1, 0, 0});
        pose[*still.chest].rotation = mlibs::math::normalized(pose[*still.chest].rotation * Quat::about(across, -0.022f * share * wave(4.3, 1)));
    }
    if (still.hips) {
        std::array<std::pair<Vec3, Quat>, Standing::most> feet{};
        const std::size_t legs = std::min(still.legs.size(), feet.size());
        for (std::size_t each = 0; each < legs; ++each) {
            const At ankle = at(skeleton, pose, static_cast<std::int32_t>(still.legs[each].end));
            feet[each] = {ankle.place(), ankle.turned};
        }
        const At above = at(skeleton, pose, parent_of(skeleton, *still.hips));
        const Vec3 column{above.matrix.at(0, 0), above.matrix.at(0, 1), above.matrix.at(0, 2)};
        const float size = mlibs::math::length(column);
        const Vec3 moved{share * (0.011f * wave(7.9, 2) + 0.006f * wave(12.7, 3)), share * -0.004f * std::abs(wave(7.9, 2)), 0};
        pose[*still.hips].translation = pose[*still.hips].translation + mlibs::math::rotate(mlibs::math::conjugate(above.turned), moved) * (size > 0 ? 1 / size : 1.0f);
        for (std::size_t each = 0; each < legs; ++each) static_cast<void>(hanim::skeleton::reach(skeleton, pose, still.legs[each], feet[each].first, 1, feet[each].second));
    }
}

void Performer::whole(double time, std::size_t last, std::span<Transform> out) {
    const std::vector<Performance::Play>& plays = performance_.plays;
    if (base_.empty()) {
        std::ranges::copy(rig_->skeleton.rest(), out.begin());
        return;
    }
    std::size_t now = 0;
    while (now < last && plays[base_[now + 1]].start <= time) ++now;
    const Performance::Play& play = plays[base_[now]];
    sample(play, time, out);
    if (now < cuts_.size() && cuts_[now].running()) {
        going_over_ = cuts_[now];
        going_over_.advance(static_cast<float>(std::max(0.0, time - play.start)));
        going_over_.apply(out);
    }
}

void Performer::pose(double time, std::span<const Vec3> places, const Found& found) {
    const Skeleton& skeleton = rig_->skeleton;
    const std::vector<Performance::Play>& plays = performance_.plays;
    whole(time, base_.empty() ? 0 : base_.size() - 1, pose_);
    // Where it goes, its gaits take the place of how it stands.
    if (way_) {
        if (const float going = way_->moving(time); going > 0) {
            way_->sample(*rig_, time, other_, room_);
            hanim::skeleton::blend(pose_, other_, going, pose_);
        }
    }
    if (performance_.still) {
        const float share = performance_.still->amount * (1 - (way_ ? way_->moving(time) : 0.0f));
        if (share > 0) breathe(time, share, pose_);
    }
    // Then what plays on a part of it.
    for (std::size_t index = 0; index < over_.size(); ++index) {
        const Performance::Play& play = plays[over_[index]];
        const auto along = [&](double since) { return play.fade > 0 ? std::clamp(since / play.fade, 0.0, 1.0) : since >= 0 ? 1.0 : 0.0; };
        const float share = play.mix * static_cast<float>(play.ease(along(time - play.start)) * (1 - (std::isfinite(play.until) ? play.ease(along(time - play.until)) : 0.0)));
        if (!(share > 0)) continue;
        sample(play, time, other_);
        for (std::size_t joint = 0; joint < weights_.size(); ++joint) weights_[joint] = masks_[index][joint] * share;
        hanim::skeleton::blend(pose_, other_, std::span<const float>(weights_), pose_);
    }
    // And its feet where the way has them, then its fingers.
    if (way_) way_->plant(skeleton, time, pose_);
    for (const Performance::Grip& grip : performance_.grips) {
        const float share = grip.when.share(time);
        if (!(share > 0)) continue;
        for (const Posed& each : grip.posed) pose_[each.joint].rotation = mlibs::math::slerp(pose_[each.joint].rotation, each.rotation, share);
    }
    for (const Performance::Turn& turn : performance_.turns) pose_[turn.joint].rotation = mlibs::math::normalized(pose_[turn.joint].rotation * turned(turn, time));
    // What it holds and looks at is where the reaches leave it: made once on a copy before anything looks.
    if (std::ranges::any_of(performance_.looks, [](const Performance::Look& look) { return look.own.has_value(); })) {
        std::ranges::copy(pose_, room_.begin());
        reaching(time, places, found, room_);
        hanim::skeleton::model(skeleton, room_, model_);
        for (std::size_t index = 0; index < eyes_.size(); ++index)
            if (performance_.looks[index].own && found) held_[index] = found(performance_.looks[index].place, model_);
    }
    for (std::size_t index = 0; index < eyes_.size(); ++index) {
        const Performance::Look& look = performance_.looks[index];
        const bool seen = look.own ? bool(found) : look.place < places.size();
        unseen_[index] = seen ? hanim::skeleton::look(skeleton, pose_, eyes_[index], look.own ? held_[index] : places[look.place], look.mix * look.when.share(time)) : 0.0f;
    }
    reaching(time, places, found, pose_);
    hanim::skeleton::model(skeleton, pose_, model_);
    hanim::skeleton::skin(skeleton, model_, skin_);
    // How far each ended from where it was asked to be: said of the pose as it is, all of them made.
    for (std::size_t index = 0; index < chains_.size(); ++index) {
        const Performance::Reach& reach = performance_.reaches[index];
        if (reach.own ? !found : reach.place >= places.size()) continue;
        const Vec3 asked = reach.own ? found(reach.place, model_) : places[reach.place];
        apart_[index] = mlibs::math::length(asked - Vec3{model_[reach.joint].at(3, 0), model_[reach.joint].at(3, 1), model_[reach.joint].at(3, 2)});
    }
}

void Performer::reaching(double time, std::span<const Vec3> places, const Found& found, std::span<Transform> pose) {
    const Skeleton& skeleton = rig_->skeleton;
    for (std::size_t index = 0; index < chains_.size(); ++index) {
        const Performance::Reach& reach = performance_.reaches[index];
        const std::vector<std::uint32_t>& joints = chains_[index].joints;
        if (reach.own ? !found : reach.place >= places.size()) {
            apart_[index] = 0;
            continue;
        }
        if (reach.own) hanim::skeleton::model(skeleton, pose, model_);
        const Vec3 target = reach.own ? found(reach.place, model_) : places[reach.place];
        if (reach.bends == 2) {
            // A limb: exact, by the law of cosines.
            static_cast<void>(hanim::skeleton::reach(skeleton, pose, Limb{.root = joints[0], .middle = joints[1], .end = joints[2], .pole = reach.pole}, target, reach.mix * reach.when.share(time)));
        } else {
            static_cast<void>(hanim::skeleton::reach(skeleton, pose, chains_[index], target, reach.mix * reach.when.share(time)));
        }
    }
}

}  // namespace hanim::skeleton
