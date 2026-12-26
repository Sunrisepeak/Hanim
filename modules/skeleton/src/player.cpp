module hanim.skeleton;

import std;
import :impl;

namespace hanim::skeleton {

namespace {

void put_choice(Image& image, const Choice& choice) {
    image.put(choice.count);
    for (std::uint32_t index = 0; index < choice.count; ++index) image.put(choice.playing[index]);
}
bool take_choice(Reading& reading, Choice& choice) {
    if (!reading.take(choice.count) || choice.count > Choice::most) return false;
    for (std::uint32_t index = 0; index < choice.count; ++index)
        if (!reading.take(choice.playing[index])) return false;
    return true;
}

// Field by field: no padding in what is fingerprinted.
void put_pose(Image& image, std::span<const Transform> pose) {
    for (const Transform& joint : pose) image.put(joint.translation), image.put(joint.rotation), image.put(joint.scale);
}
bool take_pose(Reading& reading, std::span<Transform> pose) {
    for (Transform& joint : pose)
        if (!reading.take(joint.translation) || !reading.take(joint.rotation) || !reading.take(joint.scale)) return false;
    return true;
}

}  // namespace

// ── a pose gone over by its own inertia ──────────────────────────────────

void Inertia::start(std::span<const Transform> earlier, std::span<const Transform> shown, float gap, std::span<const Transform> next, std::span<const Transform> after, float step, float seconds) {
    apart_.resize(shown.size());
    running_ = seconds > 0;
    if (!running_) return;
    pull_ = settles / seconds;
    const bool moved = gap > 0, moves = step > 0;
    const float back = moves ? gap / step : 0.0f;  // the next pose's own step, taken back over the gap
    for (std::size_t joint = 0; joint < shown.size(); ++joint) {
        const Transform &was = earlier[joint], &here = shown[joint], &there = next[joint], &then = after[joint];
        Apart& apart = apart_[joint];
        const Quat turn = aligned(mlibs::math::normalized(here.rotation * conjugate(there.rotation)), Quat{});
        apart = {.moved = here.translation - there.translation, .turned = mlibs::math::log(turn), .scaled = here.scale - there.scale};
        if (!moved) {
            // Nothing is known of how it moved: it goes with what plays from here.
            continue;
        }
        // How far apart they were `gap` seconds ago, the next pose going as it goes now: the change since is the speed.
        const Vec3 half = moves ? mlibs::math::log(aligned(mlibs::math::normalized(then.rotation * conjugate(there.rotation)), Quat{})) * -back : Vec3{};
        const Quat before = mlibs::math::normalized(mlibs::math::exp(half) * there.rotation);
        const Vec3 moved_then = was.translation - (there.translation - (then.translation - there.translation) * back);
        const Vec3 scaled_then = was.scale - (there.scale - (then.scale - there.scale) * back);
        const Vec3 turned_then = mlibs::math::log(aligned(mlibs::math::normalized(was.rotation * conjugate(before)), turn));
        const float rate = 1 / gap;
        apart.moving = (apart.moved - moved_then) * rate, apart.turning = (apart.turned - turned_then) * rate, apart.scaling = (apart.scaled - scaled_then) * rate;
    }
}

void Inertia::advance(float seconds) noexcept {
    if (!running_ || !(seconds > 0)) return;
    const Decay decay(pull_, seconds);
    bool left = false;
    for (Apart& apart : apart_) {
        decay.step(apart.moved, apart.moving), decay.step(apart.turned, apart.turning), decay.step(apart.scaled, apart.scaling);
        left = left || !still(apart.moved) || !still(apart.turned) || !still(apart.scaled) || !still(apart.moving) || !still(apart.turning) || !still(apart.scaling);
    }
    running_ = left;
}

void Inertia::apply(std::span<Transform> pose) const noexcept {
    if (!running_) return;
    for (std::size_t joint = 0; joint < std::min(pose.size(), apart_.size()); ++joint) {
        const Apart& apart = apart_[joint];
        Transform& one = pose[joint];
        one = {.translation = one.translation + apart.moved, .rotation = mlibs::math::normalized(mlibs::math::exp(apart.turned) * one.rotation), .scale = one.scale + apart.scaled};
    }
}

void Inertia::save(Image& image) const {
    image.put(static_cast<std::uint8_t>(running_));
    if (!running_) return;
    image.put(pull_);
    for (const Apart& apart : apart_) image.put(apart);
}

bool Inertia::restore(Reading& reading, std::size_t joints) {
    std::uint8_t running = 0;
    if (!reading.take(running) || running > 1) return false;
    running_ = running == 1;
    if (!running_) return true;
    apart_.resize(joints);
    if (!reading.take(pull_)) return false;
    for (Apart& apart : apart_)
        if (!reading.take(apart)) return false;
    return true;
}

// ── the player ───────────────────────────────────────────────────────────

Player::Player(std::shared_ptr<const Rig> rig, bool inertial) : rig_(std::move(rig)), inertial_(inertial) {
    const std::size_t joints = rig_->skeleton.size();
    pose_.assign(rig_->skeleton.rest().begin(), rig_->skeleton.rest().end());
    scratch_.resize(joints), other_.resize(joints);
    weights_.resize(joints);
    model_.resize(joints), skin_.resize(joints);
    if (inertial_) shown_.resize(joints), earlier_.resize(joints);
    compose(), finish();
}

std::expected<void, Error> Player::layer(std::size_t index, const Layer& layer) {
    if (index >= layers) return std::unexpected(Error{std::format("layer {}: there are {} (0 … {})", index, layers, layers - 1)});
    if (layer.weight > 0 && layer.clip >= rig_->clips.size()) return std::unexpected(Error{std::format("no clip {}: the rig has {}", layer.clip, rig_->clips.size())});
    if (layer.mask && *layer.mask >= rig_->skeleton.size()) return std::unexpected(Error{std::format("no joint {}: the skeleton has {}", *layer.mask, rig_->skeleton.size())});
    if (!std::isfinite(layer.weight) || !std::isfinite(layer.speed) || !std::isfinite(layer.time)) return std::unexpected(Error{"a layer's weight, speed and time are numbers"});
    layers_[index] = layer;
    layers_[index].weight = std::clamp(layer.weight, 0.0f, 1.0f);
    prepare(index);
    compose(), finish();
    return {};
}

std::expected<void, Error> Player::stand(std::shared_ptr<const Standing> standing) {
    if (standing) {
        for (std::size_t index = 0; index < standing->feet.size(); ++index) {
            const Standing::Foot& foot = standing->feet[index];
            if (foot.planted.size() != rig_->clips.size() || std::max({standing->hips, foot.leg.root, foot.leg.middle, foot.leg.end}) >= rig_->skeleton.size())
                return std::unexpected(Error{std::format("foot {} was made for a rig of {} clips, this one has {} and {} joints: `Standing::make` with this rig", index, foot.planted.size(), rig_->clips.size(), rig_->skeleton.size())});
        }
        asked_.resize(rig_->skeleton.size());
    }
    standing_ = std::move(standing), stance_ = {};
    compose(), finish();
    return {};
}

void Player::place(const Motion& at) noexcept {
    placed_ = at;
    if (standing_) finish();
}

// What a layer needs that does not change while it plays: its mask, and for one that adds, its clip's first moment.
void Player::prepare(std::size_t index) {
    const Layer& layer = layers_[index];
    masks_[index] = layer.weight > 0 && layer.mask ? rig_->skeleton.mask(*layer.mask, 1.0f) : std::vector<float>{};
    references_[index].clear();
    if (layer.weight > 0 && layer.additive) {
        references_[index].resize(rig_->skeleton.size());
        sample(rig_->clips[layer.clip], rig_->skeleton, 0.0f, references_[index]);
    }
}

void Player::apply(const Choice& choice, float seconds) {
    chosen_ = choice;
    for (Layer& layer : layers_) {
        if (layer.weight <= 0) continue;
        const Clip& clip = rig_->clips[layer.clip];
        layer.time = advanced(layer.time, seconds * layer.speed, clip.duration, layer.loop).time;
    }
    // Root motion: each clip playing moves the character by what its root moved over the step, by its weight; one that
    // stays where it is (an idle) moves it by nothing, by its own.
    Motion moved;
    float total = 0;
    bool moves = false;
    for (std::uint32_t index = 0; index < choice.count; ++index) {
        const Playing& playing = choice.playing[index];
        if (playing.weight <= 0) continue;
        const Clip& clip = rig_->clips[playing.clip];
        const Motion step = motion(clip, rig_->skeleton, playing.before, playing.time, playing.laps);
        moves = moves || clip.root_motion.has_value();
        total += playing.weight;
        const float share = playing.weight / total;
        moved = {.moved = mlibs::math::mix(moved.moved, step.moved, share), .turned = mlibs::math::mix(moved.turned, step.turned, share)};
    }
    if (choice.turn != 0) moved.turned = mlibs::math::normalized(moved.turned * Quat::about({0, 1, 0}, choice.turn)), moves = true;
    if (inertial_) {
        if (choice.inertial > 0 && kept_ > 0) {
            mixed(choice, &Playing::before, other_), mixed(choice, &Playing::time, pose_);
            inertia_.start(earlier_, shown_, kept_ > 1 ? gap_ : 0.0f, other_, pose_, seconds, choice.inertial);
            // The speed it went at, over the one it goes at now, slows down to nothing as the pose goes over.
            const Speed now = seconds > 0 ? Speed{moved.moved * (1 / seconds), mlibs::math::log(aligned(moved.turned, Quat{})) * (1 / seconds)} : Speed{};
            left_ = {went_.along - now.along, went_.turning - now.turning}, slowing_ = {};
            braking_ = settles / choice.inertial;
        }
        if (braking_ > 0 && seconds > 0) moved = carried(moved, seconds), moves = true;
        if (seconds > 0) {
            went_ = {moved.moved * (1 / seconds), mlibs::math::log(aligned(moved.turned, Quat{})) * (1 / seconds)};
            inertia_.advance(seconds);
            std::swap(earlier_, shown_);  // `compose` writes what is shown now
            gap_ = seconds, kept_ = std::min(kept_ + 1, 2u);
        }
    }
    if (moves) placed_ = placed_.then(moved);
    compose();
    if (standing_) {
        // How much of what plays has each foot down.
        std::array<float, Standing::most> down{};
        const std::size_t feet = standing_->feet.size();
        for (std::uint32_t index = 0; index < choice.count; ++index) {
            const Playing& playing = choice.playing[index];
            if (playing.weight <= 0 || playing.clip >= rig_->clips.size()) continue;
            for (std::size_t foot = 0; foot < feet; ++foot)
                if (standing_->feet[foot].planted[playing.clip].at(playing.time)) down[foot] += playing.weight / total;
        }
        stance_.step(*standing_, rig_->skeleton, placed_, asked_, std::span(down).first(feet), seconds);
    }
    finish();
}

Motion Player::carried(const Motion& moved, float seconds) noexcept {
    const Decay decay(braking_, seconds);
    const Vec3 along = decay.over(left_.along, slowing_.along), turning = decay.over(left_.turning, slowing_.turning);
    decay.step(left_.along, slowing_.along), decay.step(left_.turning, slowing_.turning);
    if (still(left_.along) && still(left_.turning) && still(slowing_.along) && still(slowing_.turning)) braking_ = 0;
    return {.moved = moved.moved + along, .turned = mlibs::math::normalized(moved.turned * mlibs::math::exp(turning))};
}

// Each by its weight over the weights so far, in order.
void Player::mixed(const Choice& choice, float Playing::* at, std::span<Transform> out) {
    const Skeleton& skeleton = rig_->skeleton;
    float total = 0;
    bool any = false;
    for (std::uint32_t index = 0; index < choice.count; ++index) {
        const Playing& playing = choice.playing[index];
        if (playing.weight <= 0 || playing.clip >= rig_->clips.size()) continue;
        total += playing.weight;
        if (!any) {
            sample(rig_->clips[playing.clip], skeleton, playing.*at, out);
            any = true;
            continue;
        }
        sample(rig_->clips[playing.clip], skeleton, playing.*at, scratch_);
        blend(out, scratch_, playing.weight / total, out);
    }
    if (!any) std::ranges::copy(skeleton.rest(), out.begin());
}

void Player::compose() {
    const Skeleton& skeleton = rig_->skeleton;
    mixed(chosen_, &Playing::time, pose_);
    if (inertial_) {
        inertia_.apply(pose_);
        std::ranges::copy(pose_, shown_.begin());
    }
    for (std::size_t index = 0; index < layers; ++index) {
        const Layer& layer = layers_[index];
        if (layer.weight <= 0) continue;
        sample(rig_->clips[layer.clip], skeleton, layer.time, scratch_);
        const std::span<const float> mask = masks_[index];
        if (layer.additive) {
            difference(scratch_, references_[index], other_);
            add(pose_, other_, layer.weight, mask, pose_);
        } else if (!mask.empty()) {
            for (std::size_t joint = 0; joint < weights_.size(); ++joint) weights_[joint] = mask[joint] * layer.weight;
            blend(pose_, scratch_, weights_, pose_);
        } else {
            blend(pose_, scratch_, layer.weight, pose_);
        }
    }
    if (standing_) std::ranges::copy(pose_, asked_.begin());
}

void Player::finish() noexcept {
    const Skeleton& skeleton = rig_->skeleton;
    if (standing_) {
        std::ranges::copy(asked_, pose_.begin());
        stance_.apply(*standing_, skeleton, placed_, pose_);
    }
    hanim::skeleton::model(skeleton, pose_, model_);
    hanim::skeleton::skin(skeleton, model_, skin_);
}

Mat4 Player::world(std::uint32_t joint) const noexcept {
    const Mat4 placed = mlibs::math::translation(placed_.moved) * mlibs::math::rotation(placed_.turned);
    return joint < model_.size() ? placed * model_[joint] : placed;
}

void Player::save(Image& image) const {
    for (const Layer& layer : layers_) {
        image.put(layer.clip), image.put(layer.weight), image.put(layer.speed), image.put(layer.loop), image.put(layer.additive);
        image.put(layer.mask.value_or(any_state)), image.put(layer.time);
    }
    put_choice(image, chosen_);
    image.put(placed_);
    if (standing_) stance_.save(image, standing_->feet.size());
    if (!inertial_) return;
    image.put(kept_), image.put(gap_);
    put_pose(image, earlier_);  // the one shown is made again from what is here
    image.put(went_), image.put(left_), image.put(slowing_), image.put(braking_);
    inertia_.save(image);
}

bool Player::restore(Reading& reading) {
    for (Layer& layer : layers_) {
        std::uint32_t mask = any_state;
        if (!reading.take(layer.clip) || !reading.take(layer.weight) || !reading.take(layer.speed) || !reading.take(layer.loop) || !reading.take(layer.additive) ||
            !reading.take(mask) || !reading.take(layer.time))
            return false;
        layer.mask = mask == any_state ? std::nullopt : std::optional<std::uint32_t>(mask);
        if (layer.weight > 0 && (layer.clip >= rig_->clips.size() || (layer.mask && *layer.mask >= rig_->skeleton.size()))) return false;
    }
    if (!take_choice(reading, chosen_) || !reading.take(placed_)) return false;
    if (standing_ && !stance_.restore(reading, standing_->feet.size())) return false;
    if (inertial_ && (!reading.take(kept_) || !reading.take(gap_) || !take_pose(reading, earlier_) || !reading.take(went_) || !reading.take(left_) || !reading.take(slowing_) || !reading.take(braking_) ||
                      !inertia_.restore(reading, rig_->skeleton.size())))
        return false;
    for (std::size_t index = 0; index < layers; ++index) prepare(index);
    for (std::uint32_t index = 0; index < chosen_.count; ++index)
        if (chosen_.playing[index].clip >= rig_->clips.size()) return false;
    compose(), finish();
    return true;
}

}  // namespace hanim::skeleton
