module hanim.timeline;

import std;
import hanim.core;

namespace hanim::timeline {

namespace {

// ── speed curves ──
// Five-point Gauss–Legendre: exact for a polynomial to the ninth degree.
template <class Of>
double gauss(double from, double to, Of of) {
    constexpr std::array<double, 5> nodes{-0.906179845938664, -0.5384693101056831, 0, 0.5384693101056831, 0.906179845938664};
    constexpr std::array<double, 5> weights{0.23692688505618908, 0.47862867049936647, 0.5688888888888889, 0.47862867049936647, 0.23692688505618908};
    const double half = (to - from) / 2, middle = from + half;
    double sum = 0;
    for (std::size_t at = 0; at < nodes.size(); ++at) sum += weights[at] * of(middle + half * nodes[at]);
    return sum * half;
}

// A cubic Bezier's coordinate from 0 to 1 at its parameter, and how fast it goes there.
double bezier(double along, double one, double two) {
    const double rest = 1 - along;
    return 3 * rest * rest * along * one + 3 * rest * along * along * two + along * along * along;
}
double bezier_rate(double along, double one, double two) {
    const double rest = 1 - along;
    return 3 * rest * rest * one + 6 * rest * along * (two - one) + 3 * along * along * (1 - two);
}

// The area under a speed curve's ease from 0 to `part` of it. Each is one polynomial, or two parting halfway; a
// Bezier's is one in its own parameter.
double area_under(const hanim::Ease& ease, double part) {
    if (part <= 0) return 0;
    if (ease.kind == hanim::EaseKind::cubic_bezier) {
        const double x1 = ease.p[0], y1 = ease.p[1], x2 = ease.p[2], y2 = ease.p[3];
        double low = 0, high = 1;
        if (part < 1)
            for (int turn = 0; turn < 60; ++turn) {
                const double middle = (low + high) / 2;
                (bezier(middle, x1, x2) < part ? low : high) = middle;
            }
        return gauss(0, high, [&](double along) { return bezier(along, y1, y2) * bezier_rate(along, x1, x2); });
    }
    const auto of = [&](double at) { return ease(at); };
    return part <= 0.5 ? gauss(0, part, of) : gauss(0, 0.5, of) + gauss(0.5, part, of);
}

// The source's seconds a speed curve passes from the clip's start to `local` seconds of it.
double passed(const hanim::Track<double>& curve, double local) {
    const auto keys = curve.keys();
    const auto from_first = [&](double until) {
        const double first = keys.front().time.count(), last = keys.back().time.count();
        if (until <= first) return (until - first) * keys.front().value;
        double sum = 0;
        for (std::size_t index = 0; index + 1 < keys.size(); ++index) {
            const auto &from = keys[index], &to = keys[index + 1];
            const double begins = from.time.count(), span = to.time.count() - begins;
            if (until <= begins) break;
            const double into = std::min(until - begins, span);
            if (span <= 0) continue;
            if (from.hold) sum += from.value * into;
            else sum += span * (from.value * (into / span) + (to.value - from.value) * area_under(from.ease, into / span));
        }
        if (until > last) sum += (until - last) * keys.back().value;
        return sum;
    };
    return from_first(local) - from_first(0);
}

// The eases a speed curve takes: polynomials that stay between their two ends.
bool of_speed(const hanim::Ease& ease) {
    using enum hanim::EaseKind;
    switch (ease.kind) {
        case linear:
        case in_quad:
        case out_quad:
        case in_out_quad:
        case in_cubic:
        case out_cubic:
        case in_out_cubic:
        case in_quart:
        case out_quart:
        case in_out_quart:
        case in_quint:
        case out_quint:
        case in_out_quint:
        case smoothstep: return true;
        case cubic_bezier: return ease.p[1] >= 0 && ease.p[1] <= 1 && ease.p[3] >= 0 && ease.p[3] <= 1;
        default: return false;
    }
}

}  // namespace

std::optional<std::string> speed_fault(const Clip& clip) {
    if (clip.speed_keys.empty()) {
        if (clip.speed == 0 || !std::isfinite(clip.speed)) return "a speed of 0 (or not a number)";
        return std::nullopt;
    }
    for (const auto& key : clip.speed_keys.keys()) {
        if (!(key.value > 0) || !std::isfinite(key.value)) return "a speed curve's speeds are above 0";
        if (!key.hold && !of_speed(key.ease))
            return std::format("a speed curve eases by a polynomial between its ends (linear, quad … quint, smoothstep, a cubic-bezier with y in 0 … 1) or holds, not `{}`", hanim::to_string(key.ease));
    }
    return std::nullopt;
}

Flicks Clip::source_at(Flicks t) const noexcept {
    const Flicks local = t - at;
    if (!speed_keys.empty()) return in + static_cast<Flicks>(std::llround(passed(speed_keys, to_seconds(local)) * static_cast<double>(flicks_per_second)));
    if (speed == 1) return in + local;  // the usual case, exact in integers
    return in + static_cast<Flicks>(std::llround(static_cast<double>(local) * speed));
}

double Clip::speed_at(Flicks t) const { return speed_keys.empty() ? speed : speed_keys.value(hanim::seconds(to_seconds(t - at))); }

float Clip::level_at(Flicks t) const noexcept {
    double k = 1;
    const Flicks local = t - at, left = end() - t;
    if (fade.in > 0 && local < fade.in) k *= fade.ease(std::clamp(static_cast<double>(local) / static_cast<double>(fade.in), 0.0, 1.0));
    if (fade.out > 0 && left < fade.out) k *= fade.ease(std::clamp(static_cast<double>(left) / static_cast<double>(fade.out), 0.0, 1.0));
    return static_cast<float>(level * k);
}

double Clip::value(std::string_view property, Flicks t, double otherwise) const {
    for (const Property& p : properties)
        if (p.name == property) return p.keys.empty() ? otherwise : p.keys.value(hanim::seconds(to_seconds(t - at)));
    return otherwise;
}

Flicks Timeline::duration() const noexcept {
    Flicks d = 0;
    for (const Track& track : tracks)
        if (!track.clips.empty()) d = std::max(d, track.clips.back().end());
    for (const Marker& m : markers) d = std::max(d, m.at);
    return d;
}

std::optional<Flicks> Timeline::marker(std::string_view name) const noexcept {
    for (const Marker& m : markers)
        if (m.name == name) return m.at;
    return std::nullopt;
}

std::vector<std::string> check(const Timeline& timeline) {
    std::vector<std::string> out;
    if (!timeline.rate.exact())
        out.push_back(std::format("the rate {}/{} is not a whole number of flicks a frame", timeline.rate.num, timeline.rate.den));
    if (!exact_samples(timeline.sample_rate)) out.push_back(std::format("the sample rate {} is not a whole number of flicks a sample", timeline.sample_rate));
    for (const Track& track : timeline.tracks)
        for (std::size_t i = 0; i < track.clips.size(); ++i) {
            const Clip& c = track.clips[i];
            const std::string where = std::format("track `{}`, clip `{}`", track.name, c.name);
            if (c.length <= 0) out.push_back(where + ": no length");
            if (c.at < 0) out.push_back(where + ": starts before the timeline");
            if (c.in < 0) out.push_back(where + ": `in` is before its source's start (0 or later)");
            if (const auto fault = speed_fault(c)) out.push_back(std::format("{}: {}", where, *fault));
            if (c.fade.in < 0 || c.fade.out < 0 || c.fade.in + c.fade.out > c.length) out.push_back(where + ": fades longer than the clip");
            if (i > 0 && c.at < track.clips[i - 1].end())
                out.push_back(std::format("{}: overlaps `{}` (or comes before it)", where, track.clips[i - 1].name));
        }
    for (std::size_t i = 1; i < timeline.markers.size(); ++i)
        if (timeline.markers[i].at < timeline.markers[i - 1].at) out.push_back(std::format("marker `{}` is out of order", timeline.markers[i].name));
    for (const Marker& marker : timeline.markers)
        if (!(marker.strength >= 0 && marker.strength <= 1)) out.push_back(std::format("marker `{}`: a strength of {} (0 … 1)", marker.name, marker.strength));
    return out;
}

void playing(const Timeline& timeline, Flicks t, std::vector<Playing>& out) {
    out.clear();
    for (std::size_t k = 0; k < timeline.tracks.size(); ++k) {
        const Track& track = timeline.tracks[k];
        if (track.muted) continue;
        // The last clip starting at or before t; it covers t, or none does.
        const auto it = std::ranges::upper_bound(track.clips, t, {}, &Clip::at);
        if (it == track.clips.begin()) continue;
        const Clip& c = *(it - 1);
        if (!c.covers(t)) continue;
        out.push_back({k, static_cast<std::size_t>(it - 1 - track.clips.begin()), c.source_at(t), c.level_at(t)});
    }
}

}  // namespace hanim::timeline
