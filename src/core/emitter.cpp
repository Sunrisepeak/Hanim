// hanim.core:emitter — the particles alive at a moment, from that moment alone (see emitter.cppm).
module hanim.core;

import std;
import :math;
import :value;
import :emitter;

namespace hanim {

namespace {

[[nodiscard]] Vec3 unit(Vec3 one) noexcept {
    const double length = std::sqrt(dot(one, one));
    return length > 0 ? times(one, 1 / length) : Vec3{0, 1, 0};
}

// A particle's own draws, each in [0, 1): the seed, its number and which draw, mixed.
struct Draws {
    std::uint64_t key;
    [[nodiscard]] double operator()(std::uint64_t which) const noexcept { return mlibs::math::unit53(mlibs::math::mix64(key ^ mlibs::math::mix64(which))); }
};

[[nodiscard]] double life_of(const Emitter& emitter, const Draws& draw) noexcept {
    return std::max(1e-6, emitter.life + emitter.life_spread * (2 * draw(0) - 1));
}
[[nodiscard]] double born_at(const Emitter& emitter, std::uint64_t index) noexcept {
    return emitter.rate > 0 ? emitter.start + static_cast<double>(index) / emitter.rate : emitter.start;
}

}  // namespace

std::size_t most_alive(const Emitter& emitter) noexcept {
    if (emitter.rate <= 0) return emitter.count;
    const auto at_once = static_cast<std::size_t>(std::ceil((emitter.life + std::abs(emitter.life_spread)) * emitter.rate)) + 1;
    return emitter.count > 0 ? std::min<std::size_t>(at_once, emitter.count) : at_once;
}

Birth birth(const Emitter& emitter, std::uint64_t index) noexcept {
    const Draws draw{mlibs::math::mix64(emitter.seed) ^ index * mlibs::math::golden};
    // The frame the cone is about: its axis and two across it.
    const Vec3 axis = unit(emitter.direction);
    const Vec3 across = unit(std::abs(axis.y) < 0.9 ? cross(axis, Vec3{0, 1, 0}) : cross(axis, Vec3{1, 0, 0}));
    const Vec3 other = cross(axis, across);
    // Its way: uniform over the cone's cap of the sphere; its speed; where it is born.
    const double cosine = 1 - draw(1) * (1 - dm::cos(std::clamp(emitter.cone, 0.0, std::numbers::pi)));
    const double sine = std::sqrt(std::max(0.0, 1 - cosine * cosine));
    const double turn = 2 * std::numbers::pi * draw(2);
    const Vec3 way = add(times(axis, cosine), add(times(across, sine * dm::cos(turn)),
                                                  times(other, sine * dm::sin(turn))));
    return {.time = born_at(emitter, index),
            .at = add(emitter.at, Vec3{emitter.scatter.x * (2 * draw(4) - 1),
                                       emitter.scatter.y * (2 * draw(5) - 1),
                                       emitter.scatter.z * (2 * draw(6) - 1)}),
            .velocity = times(way, emitter.speed + emitter.speed_spread * (2 * draw(3) - 1)),
            .life = life_of(emitter, draw)};
}

std::pair<std::uint64_t, std::uint64_t> born_within(const Emitter& emitter, double from, double to) noexcept {
    if (!(to > from)) return {0, 0};
    if (emitter.rate <= 0) return emitter.start >= from && emitter.start < to ? std::pair<std::uint64_t, std::uint64_t>{0, emitter.count} : std::pair<std::uint64_t, std::uint64_t>{0, 0};
    const auto index_at = [&](double time) -> std::uint64_t {
        const double since = (time - emitter.start) * emitter.rate;
        return since <= 0 ? 0 : static_cast<std::uint64_t>(std::ceil(since));
    };
    std::uint64_t first = index_at(from), last = index_at(to);
    if (emitter.count > 0) first = std::min<std::uint64_t>(first, emitter.count), last = std::min<std::uint64_t>(last, emitter.count);
    return {first, last};
}

void sample(const Emitter& emitter, double time, std::vector<EmittedParticle>& out) {
    out.clear();
    if (!std::isfinite(time) || time < emitter.start) return;
    // The numbers that can be alive: born within the longest life before `time` (and at `time` itself).
    const double longest = emitter.life + std::abs(emitter.life_spread);
    const auto [first, last] = emitter.rate > 0 ? born_within(emitter, time - longest, std::nextafter(time, std::numeric_limits<double>::infinity()))
                                                : std::pair<std::uint64_t, std::uint64_t>{0, emitter.count};
    for (std::uint64_t index = first; index < last; ++index) {
        const Birth born = birth(emitter, index);
        const double age = time - born.time;
        if (age < 0 || age >= born.life) continue;
        // v′ = g − k·v: v = g/k + (v₀ − g/k)·e^(−k·t), x = x₀ + (g/k)·t + (v₀ − g/k)·(1 − e^(−k·t))/k; without drag, ballistic.
        EmittedParticle particle{.index = static_cast<std::uint32_t>(index), .age = age / born.life};
        if (emitter.drag > 0) {
            const double k = emitter.drag, fade = dm::exp(-k * age);
            const Vec3 terminal = times(emitter.gravity, 1 / k);
            const Vec3 beyond = add(born.velocity, times(terminal, -1));
            particle.velocity = add(terminal, times(beyond, fade));
            particle.at = add(born.at, add(times(terminal, age), times(beyond, (1 - fade) / k)));
        } else {
            particle.velocity = add(born.velocity, times(emitter.gravity, age));
            particle.at = add(born.at, add(times(born.velocity, age),
                                           times(emitter.gravity, 0.5 * age * age)));
        }
        particle.size = dm::mix(emitter.size_from, emitter.size_to, particle.age);
        particle.color = lerp(emitter.color_from, emitter.color_to, particle.age);
        out.push_back(particle);
    }
}

std::vector<EmittedParticle> sample(const Emitter& emitter, double time) {
    std::vector<EmittedParticle> out;
    sample(emitter, time, out);
    return out;
}

}  // namespace hanim
