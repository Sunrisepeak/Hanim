// hanim.core:shutter — motion blur by sampling the shutter's interval (HA4, D-360): where the instants of a frame's
// exposure are and what each weighs.
//
// Pure animation is a function of time, so the blur of a frame is the frames at the instants the film is exposed to,
// each drawn exactly and added by its weight (mrender.effect's `Accumulator` adds them). Nothing here is a velocity
// buffer: where a thing turns or changes shape, a velocity's straight line is wrong and the instants are not.
//
//     hanim::Shutter shutter{.angle = 180, .samples = 16};            // open for half the frame
//     std::array<hanim::Exposure, 16> instants;
//     const auto count = hanim::sample(shutter, clock.now(), clock.frame_rate().frame_duration(), instants);
//     for (const auto& [at, weight] : std::span(instants).first(count)) { draw(at); accumulate(weight); }
//
// The same arithmetic on every machine (no libm beyond what hanim.core's math gives, a fixed order of sums): the
// same instants and weights for the same shutter and frame, bit for bit; any frame in any order.
export module hanim.core:shutter;

import std;
import :time;

export namespace hanim {

// What the film is exposed to, over a frame (the frame is 360°).
struct Shutter {
    // How long it is open, in degrees of the frame: 180 is half a frame's time, 360 the whole frame, 720 two frames.
    // 0: an instant (no blur).
    double angle = 180;
    // Where it opens, in degrees from the frame's own instant: 0 opens at it (the exposure follows it), `-angle / 2`
    // centres the exposure on it, `-angle` ends it there.
    double phase = 0;
    // How much of the exposure, at each end, the shutter takes to open and to close, as a share of it (0 … 0.5): the
    // weight rises along a smoothstep over that share and falls the same way. 0: the film is exposed alike
    // throughout (a box).
    double softness = 0;
    // The instants the exposure is sampled at: at the middles of equal slices of the open interval. One is no blur: the
    // frame's own instant. At most `most`.
    std::uint32_t samples = 8;

    static constexpr std::uint32_t most = 4096;
};

// An instant of the exposure and what it weighs (the weights of one exposure add to 1).
struct Exposure {
    seconds at{0};
    double  weight = 1;
};

// Whether a shutter can be sampled: finite numbers, an angle of 0 … 720°, a softness of 0 … 0.5, 1 … `most` samples.
[[nodiscard]] bool valid(const Shutter& shutter) noexcept;

// The frame's exposure: `out` filled with the first `shutter.samples` instants (or as many as `out` holds: the
// instants are then the ones of a shutter with that many samples) of the frame that starts at `frame_start` and lasts
// `frame`; the number written. A shutter that is not `valid`, or an empty `out`, writes none. One sample (or an
// angle of 0) is the frame's own instant with the weight 1.
[[nodiscard]] std::size_t sample(const Shutter& shutter, seconds frame_start, seconds frame, std::span<Exposure> out) noexcept;

// The same as a list.
[[nodiscard]] std::vector<Exposure> exposures(const Shutter& shutter, seconds frame_start, seconds frame);

// How many samples a frame can pay for: what the shutter asks for, or fewer when `budget` (the time left for the
// frame's sub-frames) holds fewer of `per_sample`; at least 1, which is no blur — the frame does not drop for it.
[[nodiscard]] std::uint32_t affordable(const Shutter& shutter, seconds budget, seconds per_sample) noexcept;

}  // namespace hanim
