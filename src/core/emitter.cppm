// hanim.core:emitter — particles that are only seen (sparks, dust, a puff; the world plan §5.6): each born, thrown,
// carried by gravity and slowed by the air, grown or shrunk and faded by its emitter's numbers and by its own draws
// from the seed (mlibs.math's mix64 of the seed and its number). The particles alive at a moment are found from that
// moment alone — no step before it is run — so a scrub, a seek, a branch and a frame at 120 fps between a world's 60
// steps cost the same, and two machines draw the same bits (the det functions). What carries matter (a drop that
// boils, an ember that lights what it lands on) is the simulation's: meng.particles.
//
//     const Emitter sparks{.seed = 7, .at = {0, 1, 0}, .cone = 0.4, .speed = 3, .rate = 120, .life = 0.6};
//     std::vector<EmittedParticle> seen;
//     sample(sparks, 2.25, seen);   // those alive 2.25 s in, oldest first: where, how fast, how big, what colour
export module hanim.core:emitter;

import std;
import :math;
import :value;

export namespace hanim {

struct Emitter {
    std::uint64_t seed = 0;
    Vec3          at{0, 0, 0};          // where they are born
    Vec3          scatter{0, 0, 0};     // ± how far from `at`, each axis (a box)
    Vec3          direction{0, 1, 0};   // the way they are thrown
    double        cone = 0.5;           // radians either side of it (0: along it; π: every way)
    double        speed = 2;            // m/s
    double        speed_spread = 0;     // ± m/s
    double        rate = 0;             // born a second; 0: all `count` at `start`
    std::uint32_t count = 32;           // how many in all (with a rate, 0: they never stop)
    double        start = 0;            // seconds
    double        life = 1;             // seconds
    double        life_spread = 0;      // ± seconds
    Vec3          gravity{0, -9.8, 0};  // m/s²
    double        drag = 0;             // of its speed lost a second: v′ = g − drag · v
    double        size_from = 0.05, size_to = 0;                     // m across, born and at the end of its life
    Rgba          color_from{1, 0.85f, 0.4f, 1}, color_to{1, 0.25f, 0, 0};  // mixed in OKLab (hanim's colour lanes)
};

struct EmittedParticle {
    std::uint32_t index = 0;  // its number: the order it was born in
    double        age = 0;    // of its life, 0 … 1
    Vec3          at, velocity;
    double        size = 0;
    Rgba          color;
};

// A particle's birth: when, where and how it is thrown, how long it lives — what `sample` moves on from, and what a
// simulation that carries matter spawns (a world's emitters spawn by it, so the rule is one).
struct Birth {
    double time = 0;
    Vec3   at, velocity;
    double life = 0;
};
[[nodiscard]] Birth birth(const Emitter& emitter, std::uint64_t index) noexcept;
// The numbers born within [from, to): [first, last).
[[nodiscard]] std::pair<std::uint64_t, std::uint64_t> born_within(const Emitter& emitter, double from, double to) noexcept;

// Those alive at `time`, oldest first, into `out` (cleared; no allocation once it has held as many).
void sample(const Emitter& emitter, double time, std::vector<EmittedParticle>& out);
[[nodiscard]] std::vector<EmittedParticle> sample(const Emitter& emitter, double time);
// The most alive at once: a buffer's size.
[[nodiscard]] std::size_t most_alive(const Emitter& emitter) noexcept;

}  // namespace hanim
