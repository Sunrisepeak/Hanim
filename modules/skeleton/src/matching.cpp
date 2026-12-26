module hanim.skeleton;

import std;
import mlibs.geom;
import :impl;

namespace hanim::skeleton {

namespace {

constexpr Vec3 forward{0, 0, 1}, upward{0, 1, 0};

// Where a take is `ahead` seconds on from `time`, and the way there.
struct On {
    float  time = 0;
    Motion moved;
};
On on(const Clip& clip, const Skeleton& skeleton, bool loop, float time, float ahead) noexcept {
    const float to = time + ahead;
    if (!loop || to < clip.duration) return {std::min(to, clip.duration), motion(clip, skeleton, time, std::min(to, clip.duration))};
    const float laps = std::floor(to / clip.duration), rest = std::clamp(to - laps * clip.duration, 0.0f, clip.duration);
    return {rest, motion(clip, skeleton, time, rest, static_cast<std::uint32_t>(laps))};
}

// How far a level turn goes about the way up: −π … π.
float turn_of(const Quat& level) noexcept {
    const Quat side = aligned(level, Quat{});
    return static_cast<float>(2 * mlibs::math::det::atan2(side.y, side.w));
}

Vec3 place_of(const Skeleton& skeleton, std::span<const Transform> pose, std::uint32_t joint) noexcept { return at(skeleton, pose, static_cast<std::int32_t>(joint)).place(); }

// Where a part's numbers are among a moment's: the way first, which differs most between what is asked and what is
// held, so a search gives most moments up after a few numbers; then the body's from `body` on.
constexpr std::size_t body = 12;
std::pair<std::size_t, std::size_t> numbers_of(Part part, std::size_t feet) noexcept {
    switch (part) {
        case Part::way: return {0, 6};
        case Part::facing: return {6, body};
        case Part::hips: return {body, body + 3};
        case Part::stepping: return {body + 3, body + 3 + 3 * feet};
        default: return {body + 3 + 3 * feet, body + 3 + 6 * feet};
    }
}

// As the search adds it up: the same number for the same moment.
double cost_of(std::span<const double> asked, std::span<const double> held) noexcept {
    double sum = 0;
    for (std::size_t dimension = 0; dimension < asked.size(); ++dimension) sum += (held[dimension] - asked[dimension]) * (held[dimension] - asked[dimension]);
    return sum;
}

}  // namespace

std::expected<Moments, Error> Moments::make(const Rig& rig, Matching matching) {
    const Skeleton& skeleton = rig.skeleton;
    if (matching.takes.empty()) return std::unexpected(Error{"no take: a clip to search is needed"});
    if (matching.feet.empty() || matching.feet.size() > 4) return std::unexpected(Error{std::format("{} feet: 1 to 4", matching.feet.size())});
    for (const std::uint32_t joint : matching.feet)
        if (joint >= skeleton.size()) return std::unexpected(Error{std::format("foot {}: the skeleton has {} joints", joint, skeleton.size())});
    if (matching.hips >= skeleton.size()) return std::unexpected(Error{std::format("hips {}: the skeleton has {} joints", matching.hips, skeleton.size())});
    if (!(matching.rate > 0 && matching.rate <= 240)) return std::unexpected(Error{std::format("{} moments a second: above 0, at most 240", matching.rate)});
    if (!(matching.ahead[0] > 0 && matching.ahead[1] > matching.ahead[0] && matching.ahead[2] > matching.ahead[1] && std::isfinite(matching.ahead[2])))
        return std::unexpected(Error{"the times ahead are above 0 and rise"});
    const std::array weights{matching.weights.feet, matching.weights.stepping, matching.weights.hips, matching.weights.way, matching.weights.facing};
    for (const float weight : weights)
        if (!(weight >= 0) || !std::isfinite(weight)) return std::unexpected(Error{"a part's weight is a number, 0 or above"});

    Moments made;
    const std::size_t feet = matching.feet.size(), dimensions = 6 * feet + 15;
    std::vector<double> numbers;
    Pose pose(skeleton.size()), then(skeleton.size());
    for (std::size_t index = 0; index < matching.takes.size(); ++index) {
        const Matching::Take& take = matching.takes[index];
        if (take.clip >= rig.clips.size()) return std::unexpected(Error{std::format("take {}: no clip {}, the rig has {}", index, take.clip, rig.clips.size())});
        const Clip& clip = rig.clips[take.clip];
        const float until = take.loop ? clip.duration : clip.duration - matching.ahead[2];
        if (!(until > 0)) return std::unexpected(Error{std::format("take {} ({}) is {} s long: one that does not go round is longer than the way ahead ({} s)", index, clip.name, clip.duration, matching.ahead[2])});
        // Of one that goes round, a whole number to a lap; of the other, one at each end of what is known ahead.
        const auto count = static_cast<std::uint32_t>(take.loop ? std::max(1.0f, std::round(until * matching.rate)) : std::floor(until * matching.rate) + 1);
        made.takes_.push_back({.first = static_cast<std::uint32_t>(numbers.size() / dimensions), .count = count, .seconds = clip.duration, .loop = take.loop});
        for (std::uint32_t moment = 0; moment < count; ++moment) {
            const float time = take.loop ? clip.duration * static_cast<float>(moment) / static_cast<float>(count) : static_cast<float>(moment) / matching.rate;
            constexpr float step = 1.0f / 60;  // what a speed is measured over
            const On next = on(clip, skeleton, take.loop, time, step);
            sample(clip, skeleton, time, pose), sample(clip, skeleton, next.time, then);
            const auto put = [&](Vec3 value) { numbers.push_back(value.x), numbers.push_back(value.y), numbers.push_back(value.z); };
            const auto speed = [&](std::uint32_t joint) {
                const Vec3 here = place_of(skeleton, pose, joint), there = place_of(skeleton, then, joint);
                return (next.moved.moved + rotate(next.moved.turned, there) - here) * (1 / step);
            };
            std::array<Motion, 3> way;
            for (std::size_t ahead = 0; ahead < way.size(); ++ahead) way[ahead] = on(clip, skeleton, take.loop, time, matching.ahead[ahead]).moved;
            for (const Motion& to : way) numbers.push_back(to.moved.x), numbers.push_back(to.moved.z);
            for (const Motion& to : way) {
                const Vec3 facing = rotate(to.turned, forward);
                numbers.push_back(facing.x), numbers.push_back(facing.z);
            }
            put(speed(matching.hips));
            for (const std::uint32_t foot : matching.feet) put(speed(foot));
            for (const std::uint32_t foot : matching.feet) put(place_of(skeleton, pose, foot));
        }
    }
    // Each number from its mean, each part over its own spread (the mean of its numbers' deviations), by its weight.
    const std::size_t count = numbers.size() / dimensions;
    made.middle_.assign(dimensions, 0), made.scale_.assign(dimensions, 0);
    std::vector<double> spread(dimensions, 0);
    for (std::size_t number = 0; number < numbers.size(); ++number) made.middle_[number % dimensions] += numbers[number] / static_cast<double>(count);
    for (std::size_t number = 0; number < numbers.size(); ++number) {
        const double away = numbers[number] - made.middle_[number % dimensions];
        spread[number % dimensions] += away * away / static_cast<double>(count);
    }
    for (std::size_t part = 0; part < parts; ++part) {
        const auto [first, last] = numbers_of(static_cast<Part>(part), feet);
        double mean = 0;
        for (std::size_t dimension = first; dimension < last; ++dimension) mean += std::sqrt(spread[dimension]) / static_cast<double>(last - first);
        for (std::size_t dimension = first; dimension < last; ++dimension) made.scale_[dimension] = mean > 1e-9 ? weights[part] / mean : 0.0;
    }
    for (std::size_t number = 0; number < numbers.size(); ++number) numbers[number] = (numbers[number] - made.middle_[number % dimensions]) * made.scale_[number % dimensions];
    auto runs = mlibs::geom::NearestRuns::build(numbers, dimensions);
    if (!runs) return std::unexpected(Error{std::format("the clips' numbers: {}", runs.error())});
    made.runs_ = std::move(*runs);
    made.matching_ = std::move(matching);
    return made;
}

Moments::Moment Moments::at(std::uint32_t index) const noexcept {
    std::uint32_t take = 0;
    while (take + 1 < takes_.size() && index >= takes_[take + 1].first) ++take;
    const Held& held = takes_[take];
    const auto moment = static_cast<float>(index - held.first);
    return {take, held.loop ? held.seconds * moment / static_cast<float>(held.count) : moment / matching_.rate};
}

std::optional<std::uint32_t> Moments::index(const Moment& moment) const noexcept {
    if (moment.take >= takes_.size() || !(moment.time >= 0)) return std::nullopt;
    const Held& held = takes_[moment.take];
    if (held.loop) return held.first + static_cast<std::uint32_t>(std::round(moment.time / held.seconds * static_cast<float>(held.count))) % held.count;
    const auto at = static_cast<std::uint32_t>(std::round(moment.time * matching_.rate));
    return at < held.count ? std::optional(held.first + at) : std::nullopt;
}

void Moments::ask(std::optional<std::uint32_t> from, const Way& way, std::span<double> out) const noexcept {
    if (from) std::ranges::copy(numbers(*from).subspan(body), out.begin() + body);
    else std::ranges::fill(out.subspan(body), 0.0);
    std::size_t at = 0;
    const auto put = [&](float value) { out[at] = (value - middle_[at]) * scale_[at], ++at; };
    for (const Vec3 to : way.to) put(to.x), put(to.z);
    for (const Vec3 facing : way.facing) put(facing.x), put(facing.z);
}

Moments::Found Moments::nearest(std::span<const double> asked, std::uint32_t near) const {
    std::array<mlibs::geom::Neighbour, 1> found{};
    if (runs_.nearest(asked, found, near) == 0) return {};
    return {static_cast<std::uint32_t>(found[0].index), found[0].distance_squared};
}

std::array<double, parts> Moments::costs(std::span<const double> asked, std::uint32_t index) const noexcept {
    std::array<double, parts> out{};
    const std::span<const double> held = numbers(index);
    for (std::size_t part = 0; part < parts; ++part) {
        const auto [first, last] = numbers_of(static_cast<Part>(part), matching_.feet.size());
        for (std::size_t dimension = first; dimension < last; ++dimension) out[part] += (held[dimension] - asked[dimension]) * (held[dimension] - asked[dimension]);
    }
    return out;
}

std::vector<Moments::Found> Moments::best(std::span<const double> asked, std::size_t count) const {
    std::vector<Found> out;
    std::vector<double> cost;
    const auto about = static_cast<std::uint32_t>(std::max(1.0f, std::round(matching_.rate * 0.2f)));
    for (const Held& held : takes_) {
        cost.resize(held.count);
        for (std::uint32_t moment = 0; moment < held.count; ++moment) cost[moment] = cost_of(asked, numbers(held.first + moment));
        for (std::uint32_t moment = 0; moment < held.count; ++moment) {
            bool least = true;
            for (std::uint32_t by = 1; by <= about && by < held.count && least; ++by) {
                // Of two as near, the earlier.
                if (held.loop || moment >= by) least = cost[moment] < cost[(moment + held.count - by) % held.count];
                if (least && (held.loop || moment + by < held.count)) least = cost[moment] <= cost[(moment + by) % held.count];
            }
            if (least) out.push_back({held.first + moment, cost[moment]});
        }
    }
    std::ranges::sort(out, [](const Found& one, const Found& other) { return one.cost != other.cost ? one.cost < other.cost : one.index < other.index; });
    if (out.size() > count) out.resize(count);
    return out;
}

// ── the stage ────────────────────────────────────────────────────────────

MatchingStage::MatchingStage(std::shared_ptr<const Moments> moments, Following following) : moments_(std::move(moments)), following_(following) {}

void MatchingStage::go(Vec3 velocity, std::optional<Vec3> facing) noexcept {
    velocity = level(velocity);
    Vec3 face = facing ? level(*facing) : velocity;
    if (!facing && mlibs::math::length(velocity) < 0.05f) face = {};
    if (face != Vec3{}) {
        const Quat to = yaw(mlibs::math::between(forward, face));
        // The heading it means to have now stays where it is; what is left to go is measured from the new one.
        const Quat now = mlibs::math::normalized(Quat::about(upward, apart_) * facing_);
        apart_ = turn_of(mlibs::math::normalized(now * conjugate(to)));
        facing_ = to;
    }
    changed_ = changed_ || mlibs::math::length(velocity - wanted_) > 0.25f || std::abs(apart_) > 0.35f;
    wanted_ = velocity;
}

Moments::Way MatchingStage::way() const noexcept {
    Moments::Way out;
    const Quat back = conjugate(turned_);
    const float pull = settles / std::max(following_.settle, 1e-3f);
    for (std::size_t index = 0; index < out.to.size(); ++index) {
        const float ahead = moments_->matching().ahead[index];
        const Decay decay(pull, ahead);
        out.to[index] = rotate(back, wanted_ * ahead + decay.over(going_ - wanted_, gaining_));
        float apart = apart_, turning = turning_;
        decay.step(apart, turning);
        out.facing[index] = rotate(back, rotate(Quat::about(upward, apart), rotate(facing_, forward)));
    }
    return out;
}

void MatchingStage::look(bool over) {
    const std::size_t dimensions = moments_->dimensions();
    const std::optional<std::uint32_t> from = started_ ? moments_->index(playing_) : std::nullopt;
    // A take at its end is left, its pose gone on from as it is at the last moment held.
    const std::uint32_t pose = from.value_or(last_.found);
    const std::span<double> asked = std::span(asked_).first(dimensions);
    moments_->ask(pose != nowhere ? std::optional(pose) : std::nullopt, way(), asked);
    const Moments::Found found = moments_->nearest(asked, pose != nowhere ? pose : 0);
    const bool stays = from && !over;
    const double kept_for = stays ? cost_of(asked, moments_->numbers(*from)) : 0;
    last_ = {.step = steps_, .from = stays ? *from : nowhere, .found = found.index, .kept_for = kept_for, .cost = found.cost};
    last_.taken = !stays || (found.index != *from && found.cost < kept_for * (1 - static_cast<double>(following_.better)));
    if (last_.taken) playing_ = moments_->at(found.index);
    since_ = 0, changed_ = false;
}

float MatchingStage::pace(const Rig& rig) const noexcept {
    const Matching::Take& take = moments_->matching().takes[playing_.take];
    const Clip& clip = rig.clips[take.clip];
    const float ahead = take.loop ? moments_->matching().ahead[0] : std::min(moments_->matching().ahead[0], clip.duration - playing_.time);
    if (!(following_.pace > 0) || ahead < 0.05f) return 1;
    // The way of the take over the next moment, and the one meant.
    const float made = mlibs::math::length(level(on(clip, rig.skeleton, take.loop, playing_.time, ahead).moved.moved));
    const float meant = mlibs::math::length(wanted_ * ahead + Decay(settles / std::max(following_.settle, 1e-3f), ahead).over(going_ - wanted_, gaining_));
    return made > 0.3f * ahead ? std::clamp(meant / made, 1 - following_.pace, 1 + following_.pace) : 1;
}

void MatchingStage::advance(const Rig& rig, float seconds, Choice& choice) {
    ++steps_;
    if (moments_->size() == 0) return;
    const auto clip_of = [&]() -> const Clip& { return rig.clips[moments_->matching().takes[playing_.take].clip]; };
    const auto loops = [&] { return moments_->matching().takes[playing_.take].loop; };
    const bool over = !started_ || (!loops() && playing_.time + seconds * (1 + following_.pace) > clip_of().duration);
    since_ += seconds;
    if (over || changed_ || since_ >= following_.every - 1e-4f) {
        look(over);
        if (last_.taken && started_) choice.inertial = following_.inertial;
        started_ = true;
    }
    const float before = playing_.time, duration = clip_of().duration;
    const Advanced next = advanced(before, seconds * pace(rig), duration, loops());
    playing_.time = next.time;
    choice.push({.clip = moments_->matching().takes[playing_.take].clip, .time = next.time, .before = before, .laps = next.laps, .weight = 1});

    // The speed and the heading it means to have come to the ones asked.
    const Decay decay(settles / std::max(following_.settle, 1e-3f), seconds);
    Vec3 short_of = going_ - wanted_;
    decay.step(short_of, gaining_);
    going_ = wanted_ + short_of;
    decay.step(apart_, turning_);
    // What the take does not turn it by, while it goes.
    const Quat heading = mlibs::math::normalized(Quat::about(upward, apart_) * facing_);
    const float left = turn_of(mlibs::math::normalized(heading * conjugate(turned_))) - turn_of(motion(clip_of(), rig.skeleton, before, next.time, next.laps).turned);
    const float most = following_.steer * seconds * std::min(1.0f, mlibs::math::length(going_));
    choice.turn = std::clamp(left, -most, most);
}

std::vector<Considered> MatchingStage::considered(std::size_t count) const {
    std::vector<Considered> out;
    if (last_.found == nowhere) return out;
    const std::span<const double> asked = std::span(asked_).first(moments_->dimensions());
    const auto one = [&](std::uint32_t index, double cost) {
        out.push_back({.moment = moments_->at(index), .cost = cost, .by_part = moments_->costs(asked, index), .played = index == last_.from, .taken = last_.taken && index == last_.found});
    };
    if (last_.from != nowhere) one(last_.from, last_.kept_for);
    for (const Moments::Found& found : moments_->best(asked, count))
        if (found.index != last_.from) one(found.index, found.cost);
    return out;
}

void MatchingStage::save(Image& image) const {
    image.put(playing_), image.put(static_cast<std::uint8_t>(started_)), image.put(static_cast<std::uint8_t>(changed_));
    image.put(wanted_), image.put(going_), image.put(gaining_), image.put(facing_), image.put(turned_), image.put(apart_), image.put(turning_), image.put(since_), image.put(steps_);
    image.put(last_.step), image.put(last_.from), image.put(last_.found), image.put(last_.kept_for), image.put(last_.cost), image.put(static_cast<std::uint8_t>(last_.taken));
    for (const double number : std::span(asked_).first(moments_->dimensions())) image.put(number);
}

bool MatchingStage::restore(Reading& reading) {
    std::uint8_t started = 0, changed = 0, taken = 0;
    if (!reading.take(playing_) || !reading.take(started) || !reading.take(changed) || !reading.take(wanted_) || !reading.take(going_) || !reading.take(gaining_) || !reading.take(facing_) ||
        !reading.take(turned_) || !reading.take(apart_) || !reading.take(turning_) || !reading.take(since_) || !reading.take(steps_) || !reading.take(last_.step) || !reading.take(last_.from) ||
        !reading.take(last_.found) || !reading.take(last_.kept_for) || !reading.take(last_.cost) || !reading.take(taken))
        return false;
    for (double& number : std::span(asked_).first(moments_->dimensions()))
        if (!reading.take(number)) return false;
    started_ = started != 0, changed_ = changed != 0, last_.taken = taken != 0;
    const auto held = [&](std::uint32_t index) { return index == nowhere || index < moments_->size(); };
    return playing_.take < moments_->matching().takes.size() && std::isfinite(playing_.time) && held(last_.from) && held(last_.found);
}

}  // namespace hanim::skeleton
