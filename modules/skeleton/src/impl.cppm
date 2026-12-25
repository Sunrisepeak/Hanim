// hanim.skeleton:impl — what the module's units share and its importers do not see: a joint in the model by the way up
// to the root, a turn given in the model put into a joint's own terms, and a critically damped spring's exact step.
module hanim.skeleton:impl;

import std;
import mlibs.math;
import :clip;

namespace hanim::skeleton {

// A joint in the model: where it is, by the matrices a renderer draws with, and how it is turned.
struct At {
    Mat4 matrix;
    Quat turned;
    [[nodiscard]] Vec3 place() const noexcept { return {matrix.at(3, 0), matrix.at(3, 1), matrix.at(3, 2)}; }
};
// −1: the space above the roots.
inline At at(const Skeleton& skeleton, std::span<const Transform> pose, std::int32_t joint) noexcept {
    if (joint < 0) {
        const auto base = mlibs::math::decompose(skeleton.base());
        return {skeleton.base(), base ? base->rotation : Quat{}};
    }
    const At above = at(skeleton, pose, skeleton.parents()[static_cast<std::size_t>(joint)]);
    const Transform& own = pose[static_cast<std::size_t>(joint)];
    return {above.matrix * matrix(own), mlibs::math::normalized(above.turned * own.rotation)};
}
inline Vec3 level(Vec3 what) noexcept { return {what.x, 0, what.z}; }
inline std::int32_t parent_of(const Skeleton& skeleton, std::uint32_t joint) noexcept { return skeleton.parents()[joint]; }

// Whether `joint` is somewhere under `above`.
inline bool below(const Skeleton& skeleton, std::uint32_t joint, std::uint32_t above) noexcept {
    if (joint >= skeleton.size() || above >= skeleton.size()) return false;
    std::int32_t up = parent_of(skeleton, joint);
    while (up > static_cast<std::int32_t>(above)) up = parent_of(skeleton, static_cast<std::uint32_t>(up));
    return up == static_cast<std::int32_t>(above);
}

// Where a clip is `seconds` on from `time`: round again from the start when it loops (the laps through its end
// counted), held at its end when it does not.
struct Advanced {
    float         time = 0;
    std::uint32_t laps = 0;
};
inline Advanced advanced(float time, float seconds, float duration, bool loop) noexcept {
    if (!(duration > 0)) return {0, 0};
    float next = time + seconds;
    if (!loop) return {std::clamp(next, 0.0f, duration), 0};
    std::uint32_t laps = 0;
    if (next >= duration) {
        const float whole = std::floor(next / duration);
        laps = static_cast<std::uint32_t>(whole);
        next = std::fmod(next, duration);
    }
    if (next < 0) next = std::fmod(next, duration) + duration;
    return {next, laps};
}

// ── a critically damped spring ───────────────────────────────────────────

// What started at rest is within 1 % of where it goes after so many of the spring's own times.
inline constexpr float settles = 6.64f;

// Its exact step from any distance and speed: d(t) = (d + (v + d·y)·t)·e^(−y·t). One exponential for however many
// values go home by it (hanim.core's Oscillator is one value's, asked at any time).
struct Decay {
    double pull, seconds, left;
    Decay(double pull_, double seconds_) noexcept : pull(pull_), seconds(seconds_), left(mlibs::math::det::exp(-pull_ * seconds_)) {}
    template <typename Value>
    void step(Value& distance, Value& speed) const noexcept {
        const auto rate = static_cast<float>(pull), time = static_cast<float>(seconds), by = static_cast<float>(left);
        const Value both = speed + distance * rate;
        distance = (distance + both * time) * by;
        speed = (speed - both * (rate * time)) * by;
    }
    // What the distance adds up to over the step (a speed left over: how far it takes).
    template <typename Value>
    [[nodiscard]] Value over(const Value& distance, const Value& speed) const noexcept {
        const Value both = speed + distance * static_cast<float>(pull);
        return distance * static_cast<float>((1 - left) / pull) + both * static_cast<float>((1 - left * (1 + pull * seconds)) / (pull * pull));
    }
};
// Too little to see: a hundredth of a millimetre, of a milliradian.
inline constexpr float nothing = 1e-5f;
inline bool still(Vec3 what) noexcept { return std::abs(what.x) < nothing && std::abs(what.y) < nothing && std::abs(what.z) < nothing; }

}  // namespace hanim::skeleton
