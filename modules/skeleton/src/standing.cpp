module hanim.skeleton;

import std;
import mlibs.geom;
import :impl;

namespace hanim::skeleton {

namespace {

constexpr Vec3 upward{0, 1, 0};
float side(float value) noexcept { return value < 0 ? -1.0f : 1.0f; }

// The ground under a place of the world, looked for `climb` above and below where the character stands; level there
// where none is met.
Ground under(const Standing& standing, const Motion& placed, Vec3 place) {
    const Vec3 from{place.x, placed.moved.y + standing.climb, place.z};
    if (standing.ground)
        if (const auto met = standing.ground({from, {0, -1, 0}}, 2 * standing.climb)) return *met;
    return {{place.x, placed.moved.y, place.z}, upward};
}

float long_of(const Skeleton& skeleton, std::span<const Transform> pose, const Limb& leg) noexcept {
    const Vec3 root = at(skeleton, pose, static_cast<std::int32_t>(leg.root)).place(), middle = at(skeleton, pose, static_cast<std::int32_t>(leg.middle)).place(),
               end = at(skeleton, pose, static_cast<std::int32_t>(leg.end)).place();
    return mlibs::math::length(middle - root) + mlibs::math::length(end - middle);
}

}  // namespace

Planted planted(const Clip& clip, const Skeleton& skeleton, std::uint32_t ankle, float low) {
    Planted out;
    if (ankle >= skeleton.size() || !(clip.duration > 0)) return out;
    const auto count = static_cast<std::size_t>(std::ceil(clip.duration * std::max(120.0f, clip.key_rate)));
    std::vector<float> heights(count + 1);
    Pose pose(skeleton.size());
    out.sole = std::numeric_limits<float>::max();
    for (std::size_t index = 0; index <= count; ++index) {
        sample(clip, skeleton, clip.duration * static_cast<float>(index) / static_cast<float>(count), pose);
        heights[index] = at(skeleton, pose, static_cast<std::int32_t>(ankle)).place().y;
        out.sole = std::min(out.sole, heights[index]);
    }
    for (std::size_t index = 0; index <= count; ++index) {
        if (heights[index] > out.sole + low) continue;
        const float time = clip.duration * static_cast<float>(index) / static_cast<float>(count);
        if (index > 0 && heights[index - 1] <= out.sole + low) out.spans.back().to = time;
        else out.spans.push_back({time, time});
    }
    return out;
}

std::expected<Standing, Error> Standing::make(const Rig& rig, std::vector<Limb> legs, std::uint32_t hips, Underfoot ground, float low) {
    if (legs.empty() || legs.size() > most) return std::unexpected(Error{std::format("{} legs: a character stands on 1 to {}", legs.size(), most)});
    if (hips >= rig.skeleton.size()) return std::unexpected(Error{std::format("hips {}: the skeleton has {} joints", hips, rig.skeleton.size())});
    Standing out{.hips = hips, .ground = std::move(ground)};
    for (std::size_t index = 0; index < legs.size(); ++index) {
        const Limb& leg = legs[index];
        if (!(leg.root == hips || below(rig.skeleton, leg.root, hips)) || !below(rig.skeleton, leg.middle, leg.root) || !below(rig.skeleton, leg.end, leg.middle))
            return std::unexpected(Error{std::format("leg {} ({}, {}, {}): a thigh under the hips ({}), a shin under it and an ankle under that", index, leg.root, leg.middle, leg.end, hips)});
        Foot foot{.leg = leg, .sole = std::numeric_limits<float>::max()};
        for (const Clip& clip : rig.clips) {
            foot.planted.push_back(planted(clip, rig.skeleton, leg.end, low));
            if (!foot.planted.back().spans.empty()) foot.sole = std::min(foot.sole, foot.planted.back().sole);
        }
        if (foot.sole == std::numeric_limits<float>::max()) foot.sole = at(rig.skeleton, rig.skeleton.rest(), static_cast<std::int32_t>(leg.end)).place().y;
        out.feet.push_back(std::move(foot));
    }
    return out;
}

void Stance::step(const Standing& standing, const Skeleton& skeleton, const Motion& placed, std::span<const Transform> pose, std::span<const float> down, float seconds) {
    const Decay decay(settles / std::max(standing.settle, 1e-3f), seconds);
    float lowest = std::numeric_limits<float>::max();  // the ground under the lowest foot: what the hips are to stand over
    for (std::size_t index = 0; index < standing.feet.size(); ++index) {
        const Standing::Foot& foot = standing.feet[index];
        Step& step = steps_[index];
        const Vec3 ankle = at(skeleton, pose, static_cast<std::int32_t>(foot.leg.end)).place(), here = placed.moved + rotate(placed.turned, ankle);
        const float lift = std::max(ankle.y, foot.sole);  // as high over its ground as the pose has it over its own
        if (!begun_) {
            step.ground = under(standing, placed, here).at.y;
            step.shown = {here.x, step.ground + lift, here.z}, step.free = here;
        }
        const bool is_down = index < down.size() && down[index] >= 0.5f;
        const auto let_go = [&](Step::Hold how) {
            // From where it stood, back to the pose's: it starts still, the pose's place goes on as it goes.
            step.hold = how;
            step.moved = level(step.shown - step.free), step.moving = seconds > 0 ? level(here - step.free) * (-1 / seconds) : Vec3{};
            step.moved.y = step.shown.y - step.ground - lift;
        };
        if (step.hold == Step::Hold::held && !is_down) let_go(Step::Hold::free);
        else if (step.hold == Step::Hold::held && mlibs::math::length(level(here - step.at)) > standing.slip) let_go(Step::Hold::let_go);
        else if (step.hold == Step::Hold::let_go && !is_down) step.hold = Step::Hold::free;
        else if (step.hold == Step::Hold::free && is_down) {
            // Where it was put last, on the ground there: it does not go on along it.
            const Ground ground = under(standing, placed, step.shown);
            step.hold = Step::Hold::held, step.up = ground.up;
            step.at = {step.shown.x, ground.at.y + foot.sole, step.shown.z};
            step.ground = ground.at.y, step.climbing = 0;
            step.moved = {0, step.shown.y - step.at.y, 0}, step.moving = {};
        }
        decay.step(step.moved, step.moving);
        // Put elsewhere by its owner (a door, a new round): nothing to go over.
        if (mlibs::math::length(step.moved) > long_of(skeleton, pose, foot.leg)) step.moved = {}, step.moving = {};
        if (still(step.moved) && still(step.moving)) step.moved = {}, step.moving = {};
        step.free = here;
        if (step.hold == Step::Hold::held) {
            step.shown = step.at + step.moved;
            lowest = std::min(lowest, step.ground);
        } else {
            // Over the ground where it is; an edge it is about to cross is come up over before it does.
            const Vec3 over = level(here + step.moved);
            const Ground ground = under(standing, placed, over);
            float to = ground.at.y;
            if (seconds > 0) to = std::max(to, under(standing, placed, over + (over - level(step.shown)) * (standing.settle / seconds)).at.y);
            float above = step.ground - to;
            decay.step(above, step.climbing);
            step.ground = to + above;
            step.shown = {over.x, step.ground + lift + step.moved.y, over.z}, step.up = ground.up;
            lowest = std::min(lowest, ground.at.y);
        }
        step.clear = std::max(0.0f, step.shown.y - step.ground - foot.sole);
    }
    if (!begun_ || std::abs(floor_ - lowest) > 2 * standing.climb) floor_ = lowest, sinking_ = 0;
    float away = floor_ - lowest;
    Decay(settles / std::max(standing.sink, 1e-3f), seconds).step(away, sinking_);
    floor_ = lowest + away;
    begun_ = true;
}

void Stance::apply(const Standing& standing, const Skeleton& skeleton, const Motion& placed, std::span<Transform> pose) const {
    if (!begun_) return;
    const Quat back = conjugate(placed.turned);
    const auto in_model = [&](Vec3 world) { return rotate(back, world - placed.moved); };
    const Vec3 up = rotate(back, upward);
    const float raised = floor_ - placed.moved.y;
    // How much further down the hips are, so that a leg reaches: the thigh within the leg's length of where its foot is.
    float further = 0;
    std::array<Quat, Standing::most> turned{};
    for (std::size_t index = 0; index < standing.feet.size(); ++index) {
        const Limb& leg = standing.feet[index].leg;
        const Step& step = steps_[index];
        const Vec3 thigh = at(skeleton, pose, static_cast<std::int32_t>(leg.root)).place() + up * raised, way = thigh - in_model(step.shown);
        const float reach = long_of(skeleton, pose, leg) * 0.9995f, high = dot(way, up), aside = mlibs::math::length(way - up * high);
        if (step.hold == Step::Hold::held && aside < reach && mlibs::math::length(way) > reach) further = std::max(further, high - side(high) * std::sqrt(reach * reach - aside * aside));
        // Along the ground where it is on it, as the pose has it a hand's width above.
        const Vec3 tilt = mlibs::math::log(mlibs::math::between(up, rotate(back, step.up)));
        turned[index] = mlibs::math::normalized(mlibs::math::exp(tilt * std::clamp(1 - step.clear * 10, 0.0f, 1.0f)) * at(skeleton, pose, static_cast<std::int32_t>(leg.end)).turned);
    }
    // The hips moved, in their parent's own terms.
    const At above = at(skeleton, pose, parent_of(skeleton, standing.hips));
    const Vec3 column{above.matrix.at(0, 0), above.matrix.at(0, 1), above.matrix.at(0, 2)};
    const float size = mlibs::math::length(column);
    pose[standing.hips].translation = pose[standing.hips].translation + rotate(conjugate(above.turned), up * (raised - further)) * (size > 0 ? 1 / size : 1.0f);
    for (std::size_t index = 0; index < standing.feet.size(); ++index) reach(skeleton, pose, standing.feet[index].leg, in_model(steps_[index].shown), 1, turned[index]);
}

void Stance::save(Image& image, std::size_t feet) const {
    image.put(static_cast<std::uint8_t>(begun_)), image.put(floor_), image.put(sinking_);
    for (const Step& step : std::span(steps_).first(feet)) {
        image.put(step.hold), image.put(step.at), image.put(step.shown), image.put(step.up), image.put(step.clear);
        image.put(step.moved), image.put(step.moving), image.put(step.free), image.put(step.ground), image.put(step.climbing);
    }
}

bool Stance::restore(Reading& reading, std::size_t feet) {
    std::uint8_t begun = 0;
    if (!reading.take(begun) || begun > 1 || !reading.take(floor_) || !reading.take(sinking_)) return false;
    begun_ = begun == 1;
    for (Step& step : std::span(steps_).first(feet))
        if (!reading.take(step.hold) || step.hold > Step::Hold::let_go || !reading.take(step.at) || !reading.take(step.shown) || !reading.take(step.up) || !reading.take(step.clear) ||
            !reading.take(step.moved) || !reading.take(step.moving) || !reading.take(step.free) || !reading.take(step.ground) || !reading.take(step.climbing))
            return false;
    return true;
}

}  // namespace hanim::skeleton
