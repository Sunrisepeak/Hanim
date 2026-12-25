// hanim.core:repeater — copies of a drawing, each one step further along (After Effects' Repeater, Lottie's `rp`):
// the copy k is the original moved by k times a step — a shift, a turn, a growth, each about an anchor — and faded
// from the first copy's opacity to the last's. The steps compound the way After Effects' do: the shift and the turn
// by their multiples, the growth by powers (a copy at scale 0.9 is followed by one at 0.81).
//
// `copies` may be a fraction: the last copy is drawn at that fraction of its opacity, so a count that animates grows
// by copies fading in rather than appearing; `offset` moves every copy along the steps (copy k is at step k + offset),
// so an offset that animates carries the whole row along. A function of its numbers: any time, any order, the same
// bits (the powers are mlibs.math's det). `most_copies` at most are made: a count comes from a file or a key.
export module hanim.core:repeater;

import std;
import :math;
import :value;

export namespace hanim {

inline constexpr double most_copies = 10'000;

struct Repeater {
    double copies = 3;
    double offset = 0;
    Vec2   shift{};      // each step's translation
    double turn = 0;     // each step's rotation, radians (clockwise in a y-down space, as Transform2D)
    Vec2   growth{1, 1};  // each step's scale: copy k is scaled by growth^k
    Vec2   anchor{};     // what the turn and the growth are about
    double first_opacity = 1;  // the first copy's, and the last's: copies between are mixed evenly
    double last_opacity = 1;
    bool   later_above = true;  // draw order: the later copy over the earlier (false: under)
};

struct RepeatedCopy {
    std::size_t index = 0;   // among the copies, in the order they were made (0 is the original)
    double      step = 0;    // index + offset
    Transform2D transform;   // about `anchor`
    Vec2        anchor{};
    double      opacity = 1;
};

// The copies, in the order they are drawn (the first drawn first), those with nothing of them left out.
[[nodiscard]] inline std::vector<RepeatedCopy> repeat(const Repeater& repeater) {
    std::vector<RepeatedCopy> out;
    if (!std::isfinite(repeater.copies) || !std::isfinite(repeater.offset) || repeater.copies <= 0) return out;
    const double copies = std::min(repeater.copies, most_copies);
    const auto whole = static_cast<std::size_t>(std::ceil(copies));
    const double divisor = whole > 1 ? static_cast<double>(whole - 1) : 1.0;
    for (std::size_t i = 0; i < whole; ++i) {
        const double presence = std::clamp(copies - static_cast<double>(i), 0.0, 1.0);
        const double k = static_cast<double>(i) + repeater.offset;
        RepeatedCopy c;
        c.index = i;
        c.step = k;
        c.transform.tx = repeater.shift.x * k;
        c.transform.ty = repeater.shift.y * k;
        c.transform.sx = repeater.growth.x == 1 ? 1.0 : dm::pow(repeater.growth.x, k);
        c.transform.sy = repeater.growth.y == 1 ? 1.0 : dm::pow(repeater.growth.y, k);
        c.transform.rotate = repeater.turn * k;
        c.anchor = repeater.anchor;
        const double along = static_cast<double>(i) / divisor;
        c.opacity = (repeater.first_opacity + (repeater.last_opacity - repeater.first_opacity) * along) * presence;
        out.push_back(c);
    }
    if (!repeater.later_above) std::ranges::reverse(out);
    return out;
}

}  // namespace hanim
