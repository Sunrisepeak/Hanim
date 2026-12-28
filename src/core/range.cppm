// hanim.core:range — which of many elements an effect reaches, and how much: a text's letters under a moving window
// (After Effects' text range selector, Lottie's text animators). The window is a range of the whole, `start` to `end`
// slid by `offset`, whose profile (a square, a ramp, a triangle, a round or a smooth hump) says the weight at each
// place in it; an element's weight is the profile where the element is, and an effect applies by that weight
// (`lerp(rest, effect, weight)`).
//
// Where an element is comes from the staggered orchestration the letters already use (`stagger_slots`): its slot in
// the order — forward, from the middle out, from both ends in, random by a seed — so a window sweeping a text reads
// the letters in the order a stagger would start them. A function of its numbers: animate `offset` (or `start` and
// `end`) with any motion, seek anywhere, interrupt and the weights follow, the same bits.
export module hanim.core:range;

import std;
import :math;
import :choreography;

export namespace hanim {

enum class RangeShape : std::uint8_t { square, ramp_up, ramp_down, triangle, round, smooth };

struct RangeSelector {
    double       start = 0;   // the window's first edge, a fraction of the whole
    double       end = 1;
    double       offset = 0;  // the window slid by this much of the whole (negative: the other way)
    RangeShape   shape = RangeShape::square;
    double       softness = 0;  // a square's edges ramp over this much of the window's width (0: hard)
    StaggerOrder order = StaggerOrder::forward;
    std::uint64_t seed = 0;     // for the random order
    double       amount = 1;    // the weights' scale
};

namespace detail {
[[nodiscard]] inline double smoothstep(double t) noexcept {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
// The profile at `x` across the window (0 at its first edge, 1 at its last).
[[nodiscard]] inline double profile(RangeShape shape, double softness, double x) noexcept {
    if (x < 0 || x > 1) return 0;
    switch (shape) {
        case RangeShape::square: {
            if (softness <= 0) return 1;
            const double edge = std::min(x, 1 - x) / std::min(softness, 0.5);
            return smoothstep(edge);
        }
        case RangeShape::ramp_up: return x;
        case RangeShape::ramp_down: return 1 - x;
        case RangeShape::triangle: return 1 - std::abs(2 * x - 1);
        case RangeShape::round: {
            const double u = 2 * x - 1;
            return dm::sqrt(std::max(0.0, 1 - u * u));
        }
        case RangeShape::smooth: return smoothstep(1 - std::abs(2 * x - 1));
    }
    return 0;
}
}  // namespace detail

// Each element's weight, 0 … `amount`, by its place in the stagger order of `keys` (the elements' stable keys, in
// reading order). An element's place is its slot's middle: (slot + ½) / count.
[[nodiscard]] inline std::vector<double> select(const RangeSelector& selector, std::span<const std::uint64_t> keys) {
    std::vector<double> weight(keys.size(), 0.0);
    if (keys.empty() || !std::isfinite(selector.start) || !std::isfinite(selector.end) || !std::isfinite(selector.offset)) return weight;
    const std::vector<std::size_t> slot = stagger_slots(keys, selector.order, selector.seed);
    const double low = std::min(selector.start, selector.end) + selector.offset;
    const double width = std::abs(selector.end - selector.start);
    const double count = static_cast<double>(keys.size());
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const double place = (static_cast<double>(slot[i]) + 0.5) / count;
        if (!(width > 0)) continue;
        weight[i] = selector.amount * detail::profile(selector.shape, selector.softness, (place - low) / width);
    }
    return weight;
}

}  // namespace hanim
