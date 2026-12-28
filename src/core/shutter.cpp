// hanim.core:shutter.
module hanim.core;

import std;

namespace hanim {

namespace {

// The weight of the exposure's place `u` (0 … 1): 1 between the ramps, a smoothstep along them.
double shape(double u, double softness) noexcept {
    if (softness <= 0) return 1;
    const auto smooth = [](double x) { return x * x * (3 - 2 * x); };
    if (u < softness) return smooth(u / softness);
    if (u > 1 - softness) return smooth((1 - u) / softness);
    return 1;
}

}  // namespace

bool valid(const Shutter& shutter) noexcept {
    return std::isfinite(shutter.angle) && std::isfinite(shutter.phase) && std::isfinite(shutter.softness) && shutter.angle >= 0 && shutter.angle <= 720 && shutter.softness >= 0 &&
           shutter.softness <= 0.5 && shutter.samples >= 1 && shutter.samples <= Shutter::most;
}

std::size_t sample(const Shutter& shutter, seconds frame_start, seconds frame, std::span<Exposure> out) noexcept {
    if (!valid(shutter) || out.empty() || !std::isfinite(frame.count()) || !std::isfinite(frame_start.count())) return 0;
    const std::size_t count = std::min<std::size_t>(shutter.samples, out.size());
    if (count == 1 || shutter.angle == 0) {
        out[0] = {frame_start, 1.0};
        return 1;
    }
    const double opens = frame.count() * (shutter.phase / 360.0);
    const double open = frame.count() * (shutter.angle / 360.0);
    const double slice = open / static_cast<double>(count);
    double total = 0;
    for (std::size_t index = 0; index < count; ++index) {
        const double middle = (static_cast<double>(index) + 0.5) / static_cast<double>(count);
        const double weight = shape(middle, shutter.softness);
        out[index] = {seconds(frame_start.count() + opens + slice * (static_cast<double>(index) + 0.5)), weight};
        total += weight;
    }
    for (std::size_t index = 0; index < count; ++index) out[index].weight /= total;
    return count;
}

std::vector<Exposure> exposures(const Shutter& shutter, seconds frame_start, seconds frame) {
    std::vector<Exposure> out(valid(shutter) ? shutter.samples : 0);
    out.resize(sample(shutter, frame_start, frame, out));
    return out;
}

std::uint32_t affordable(const Shutter& shutter, seconds budget, seconds per_sample) noexcept {
    if (!valid(shutter)) return 1;
    if (!(per_sample.count() > 0) || !std::isfinite(budget.count())) return shutter.samples;
    const double fit = std::floor(budget.count() / per_sample.count());
    if (!(fit >= 1)) return 1;
    return static_cast<std::uint32_t>(std::min<double>(fit, shutter.samples));
}

}  // namespace hanim
