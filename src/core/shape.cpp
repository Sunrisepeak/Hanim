module hanim.core;

import std;
import mlibs.geom;

namespace hanim {
namespace {

Vec2 shape_mix(Vec2 a, Vec2 b, double t) noexcept {
    if (t == 0) return a;
    if (t == 1) return b;
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}
std::pair<ShapeCubic, ShapeCubic> split_shape(const ShapeCubic& c, double t) noexcept {
    const auto a = shape_mix(c.start, c.control1, t), b = shape_mix(c.control1, c.control2, t);
    const auto d = shape_mix(c.control2, c.end, t);
    const auto e = shape_mix(a, b, t), f = shape_mix(b, d, t), p = shape_mix(e, f, t);
    return {{c.start, a, e, p}, {p, f, d, c.end}};
}
ShapeCubic portion(const ShapeCubic& c, double begin, double end) noexcept {
    if (begin == 0 && end == 1) return c;
    auto left = end == 1 ? c : split_shape(c, end).first;
    return begin == 0 ? left : split_shape(left, begin / end).second;
}
bool finite(Vec2 p) noexcept { return std::isfinite(p.x) && std::isfinite(p.y); }
bool in_range(Vec2 p) noexcept { return std::abs(p.x) <= 1e100 && std::abs(p.y) <= 1e100; }
std::expected<std::vector<ShapeCubic>, ShapeMorphError> cubics(ShapeContour contour, std::size_t budget) {
    if (contour.segments.empty()) return std::unexpected(ShapeMorphError::empty_contour);
    if (contour.segments.size() > budget) return std::unexpected(ShapeMorphError::segment_budget);
    auto valid = [](Vec2 p) -> std::expected<void, ShapeMorphError> {
        if (!finite(p)) return std::unexpected(ShapeMorphError::nonfinite_coordinate);
        if (!in_range(p)) return std::unexpected(ShapeMorphError::numerical_range);
        return {};
    };
    if (auto ok = valid(contour.start); !ok) return std::unexpected(ok.error());
    std::vector<ShapeCubic> result;
    result.reserve(std::min(budget, contour.segments.size() + 1));
    Vec2 cursor = contour.start;
    auto append_line = [&](Vec2 end) {
        result.push_back({cursor, shape_mix(cursor, end, 1.0 / 3), shape_mix(cursor, end, 2.0 / 3), end});
        cursor = end;
    };
    for (const auto& segment : contour.segments) {
        if (auto ok = valid(segment.end); !ok) return std::unexpected(ok.error());
        if (segment.verb == ShapeVerb::line) append_line(segment.end);
        else if (segment.verb == ShapeVerb::quadratic || segment.verb == ShapeVerb::cubic) {
            if (auto ok = valid(segment.control1); !ok) return std::unexpected(ok.error());
            if (segment.verb == ShapeVerb::quadratic) {
                result.push_back({cursor, shape_mix(cursor, segment.control1, 2.0 / 3),
                                  shape_mix(segment.end, segment.control1, 2.0 / 3), segment.end});
            } else {
                if (auto ok = valid(segment.control2); !ok) return std::unexpected(ok.error());
                result.push_back({cursor, segment.control1, segment.control2, segment.end});
            }
            cursor = segment.end;
        } else return std::unexpected(ShapeMorphError::invalid_verb);
    }
    if (contour.closed && cursor != contour.start) {
        if (result.size() == budget) return std::unexpected(ShapeMorphError::segment_budget);
        append_line(contour.start);
    }
    return result;
}

// Orientation and relative size: mlibs.geom's exact integral over the
// control bounds' larger side squared, no flattening (D-131).
double area(std::span<const ShapeCubic> curves) noexcept { return mlibs::geom::normalized_signed_area(curves); }
void reverse(std::vector<ShapeCubic>& curves) {
    std::ranges::reverse(curves);
    for (auto& c : curves) { std::swap(c.start, c.end); std::swap(c.control1, c.control2); }
}
struct Metric {
    double start = 0, end = 0, length = 0;
    std::array<double, 257> lengths{};
};
struct Measured {
    std::span<const ShapeCubic> curves;
    std::vector<Metric> metrics;
    unsigned samples;
    double length = 0;
    Vec2 center{};
    double scale = 0;

    Measured(std::span<const ShapeCubic> input, unsigned count) : curves(input), samples(count) {
        metrics.reserve(input.size());
        Vec2 lo = input.front().start, hi = lo;
        for (const auto& c : input) {
            for (auto p : {c.start, c.control1, c.control2, c.end}) {
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
            }
            Metric m;
            m.start = length;
            Vec2 previous = c.start;
            for (unsigned i = 1; i <= samples; ++i) {
                const auto point = c.point(static_cast<double>(i) / samples);
                const double dx = point.x - previous.x, dy = point.y - previous.y;
                const double large = std::max(std::abs(dx), std::abs(dy));
                const double small = std::min(std::abs(dx), std::abs(dy));
                const double ratio = large > 0 ? small / large : 0;
                m.length += large * dm::sqrt(1 + ratio * ratio);
                m.lengths[i] = m.length;
                previous = point;
            }
            length += m.length;
            m.end = length;
            metrics.push_back(m);
        }
        center = shape_mix(lo, hi, 0.5);
        scale = std::max(hi.x - lo.x, hi.y - lo.y);
        if (length > 0) for (auto& m : metrics) { m.start /= length; m.end /= length; }
        metrics.front().start = 0;
        metrics.back().end = 1;
    }
    std::size_t index(double u) const noexcept {
        auto it = std::ranges::upper_bound(metrics, u, {}, &Metric::end);
        return it == metrics.end() ? metrics.size() - 1 : static_cast<std::size_t>(it - metrics.begin());
    }
    double parameter(std::size_t index, double u) const noexcept {
        const auto& m = metrics[index];
        if (u <= m.start) return 0;
        if (u >= m.end) return 1;
        const double distance = (u - m.start) / (m.end - m.start) * m.length;
        auto first = m.lengths.begin(), last = first + static_cast<std::ptrdiff_t>(samples + 1);
        auto it = std::upper_bound(first, last, distance);
        const auto i = std::clamp(static_cast<unsigned>(it - first), 1u, samples);
        const double low = m.lengths[i - 1], high = m.lengths[i];
        const double f = high > low ? (distance - low) / (high - low) : 0;
        return (static_cast<double>(i - 1) + f) / samples;
    }
    Vec2 point(double u) const noexcept {
        const auto i = index(u);
        return curves[i].point(parameter(i, u));
    }
    // `u`, or the corner it lies a hair from (a billionth of the perimeter): a contour started there is not cut,
    // where cutting would leave an edge too short to have a length.
    double at_corner(double u) const noexcept {
        constexpr double hair = 1e-9;
        const auto i = index(u);
        if (u - metrics[i].start <= hair) return metrics[i].start;
        if (metrics[i].end - u <= hair) return i + 1 < metrics.size() ? metrics[i + 1].start : 0;
        return u;
    }
    Vec2 placed(Vec2 p) const noexcept { return {(p.x - center.x) / scale, (p.y - center.y) / scale}; }
    Vec2 normalized(double u) const noexcept { return placed(point(u)); }
};
// Drop constant segments only; an end==start cubic with nonconstant controls
// can be an entire valid contour and is never silently erased.
void remove_constants(std::vector<ShapeCubic>& curves) {
    std::erase_if(curves, [](const auto& c) { return c.start == c.control1 && c.start == c.control2 && c.start == c.end; });
}
// How far apart two contours are point by point where each segment of one is the same segment of the other: over each
// segment's points, by the share of the perimeters it is. Measured as `phase_for`'s cost is, so that the two compare.
double segments_apart(const Measured& a, const Measured& b, unsigned count) noexcept {
    double result = 0;
    const unsigned each = std::max(2u, static_cast<unsigned>((count + a.curves.size() - 1) / a.curves.size()));
    for (std::size_t index = 0; index < a.curves.size(); ++index) {
        const double share = (a.metrics[index].end - a.metrics[index].start + b.metrics[index].end - b.metrics[index].start) / 2;
        double sum = 0;
        for (unsigned i = 0; i < each; ++i) {
            const double t = (i + 0.5) / each;
            const auto p = a.placed(a.curves[index].point(t)), q = b.placed(b.curves[index].point(t));
            sum += (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y);
        }
        result += share * sum / each;
    }
    return result * count;
}
struct Phase { double start = 0, cost = 0; };
Phase phase_for(const Measured& a, const Measured& b, unsigned count) noexcept {
    auto cost = [&](double phase) {
        double result = 0;
        for (unsigned i = 0; i < count; ++i) {
            const double u = static_cast<double>(i) / count;
            double v = u + phase;
            if (v >= 1) v -= 1;
            const auto p = a.normalized(u), q = b.normalized(v);
            const double dx = p.x - q.x, dy = p.y - q.y;
            result += dx * dx + dy * dy;
        }
        return result;
    };
    double best = 0, score = cost(0);
    auto consider = [&](double phase) {
        const double candidate = cost(phase);
        if (candidate < score) { score = candidate; best = phase; }
    };
    for (const auto& m : b.metrics) consider(m.start);
    for (unsigned i = 1; i < count; ++i) consider(static_cast<double>(i) / count);
    return {best, score};
}
// A contour as looked at to find its match: where it is and which way it goes at even shares of its length, and its
// features — each segment's start, and long segments' even parts — with how sharply it turns at each.
struct Traced {
    static constexpr std::size_t fine = 360;
    struct Feature {
        double at = 0, turn = 0;  // its share of the length; 0 straight on … 1 back on itself
    };
    std::vector<Vec2>    places, ways;
    std::vector<Feature> features;
    explicit Traced(const Measured& m) {
        places.reserve(fine + 1), ways.reserve(fine);
        for (std::size_t i = 0; i <= fine; ++i) places.push_back(m.normalized(std::min(static_cast<double>(i) / fine, 1.0)));
        for (std::size_t i = 0; i < fine; ++i) {
            const Vec2   by{places[i + 1].x - places[i].x, places[i + 1].y - places[i].y};
            const double size = dm::sqrt(by.x * by.x + by.y * by.y);
            ways.push_back(size > 0 ? Vec2{by.x / size, by.y / size} : ways.empty() ? Vec2{1, 0} : ways.back());
        }
        for (const Metric& metric : m.metrics) {
            const int parts = std::max(1, static_cast<int>(std::ceil((metric.end - metric.start) * 12)));
            for (int part = 0; part < parts; ++part) {
                const double at = metric.start + (metric.end - metric.start) * part / parts;
                features.push_back({at, part == 0 ? turn_at(at) : 0});
            }
        }
    }
    [[nodiscard]] double turn_at(double at) const noexcept {
        const auto   here = static_cast<std::size_t>(std::clamp(at * fine, 0.0, static_cast<double>(fine - 1)));
        const Vec2   before = ways[(here + fine - 2) % fine], after = ways[(here + 1) % fine];
        return (1 - before.x * after.x - before.y * after.y) / 2;
    }
    // At a share of the length, which may have gone round once.
    [[nodiscard]] std::pair<Vec2, Vec2> at(double share) const noexcept {
        const double within = share >= 1 ? share - 1 : share, place = within * fine;
        const auto   here = std::min(static_cast<std::size_t>(place), fine - 1);
        return {shape_mix(places[here], places[here + 1], place - static_cast<double>(here)), ways[here]};
    }
};

// Which share of one contour becomes which of the other: a few places of the one at places of the other, in order, and
// evenly between. Found as the least of what the contours would have to do — how far their points go, how much they
// turn, how unevenly they are stretched — over every way to pair their features in order, a feature passed over where the
// other has none; corners cost most to lose, so corners go to corners (dynamic programming, after Sederberg and Greenwood's
// least work). `starts` are the places of `b` the start of `a` may go to.
struct Paired {
    std::vector<std::pair<double, double>> knots;  // from (0, start) to (1, start + 1)
    double                                 cost = std::numeric_limits<double>::infinity();
};
Paired paired(const Traced& a, const Traced& b, std::span<const std::size_t> starts) {
    constexpr std::size_t passed = 3;  // features gone over at once
    const std::size_t     rows = a.features.size(), columns = b.features.size();
    const auto a_at = [&](std::size_t i) { return i == rows ? 1.0 : a.features[i].at; };
    const auto work = [&](double u0, double u1, double v0, double v1) {
        const double from = u1 - u0, into = v1 - v0;
        if (!(from > 0) || !(into > 0) || from > 8 * into || into > 8 * from) return std::numeric_limits<double>::infinity();
        double sum = 0;
        for (int k = 0; k < 4; ++k) {
            const double t = (k + 0.5) / 4;
            const auto [p, along] = a.at(u0 + from * t);
            const auto [q, towards] = b.at(v0 + into * t);
            sum += (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + 0.12 * (1 - along.x * towards.x - along.y * towards.y);
        }
        const double stretch = dm::log(from / into);
        return (from + into) / 2 * (sum / 4 + 0.03 * stretch * stretch);
    };
    constexpr double corner = 0.012, drift = 0.25;  // no place goes to one more than a quarter of the way round from its share
    Paired           out;
    std::vector<double>        best((rows + 1) * (columns + 1));
    std::vector<std::uint16_t> came(best.size());
    for (const std::size_t start : starts) {
        const auto b_of = [&](std::size_t j) -> const Traced::Feature& { return b.features[(start + j) % columns]; };
        const auto b_at = [&](std::size_t j) { return b.features[(start + j) % columns].at + (start + j >= columns ? 1.0 : 0.0); };
        std::ranges::fill(best, std::numeric_limits<double>::infinity());
        best[0] = corner * std::abs(a.features[0].turn - b_of(0).turn);
        for (std::size_t i = 1; i <= rows; ++i)
            for (std::size_t j = 1; j <= columns; ++j) {
                double&      here = best[i * (columns + 1) + j];
                const double meet = i == rows || j == columns ? 0 : corner * std::abs(a.features[i].turn - b_of(j).turn);
                if ((i == rows) != (j == columns)) continue;  // round together
                if (std::abs(a_at(i) - (b_at(j) - b_at(0))) > drift) continue;
                double lost_a = 0;
                for (std::size_t back = 1; back <= std::min(i, passed); lost_a += corner * a.features[i - back].turn, ++back) {
                    double lost_b = 0;
                    for (std::size_t aside = 1; aside <= std::min(j, passed); lost_b += corner * b_of(j - aside).turn, ++aside) {
                        const double before = best[(i - back) * (columns + 1) + j - aside];
                        if (!(before < here)) continue;
                        const double now = before + lost_a + lost_b + meet + work(a_at(i - back), a_at(i), b_at(j - aside), b_at(j));
                        if (now < here) here = now, came[i * (columns + 1) + j] = static_cast<std::uint16_t>(back * 8 + aside);
                    }
                }
            }
        const double whole = best.back();
        if (!(whole < out.cost)) continue;
        out.cost = whole, out.knots.clear();
        for (std::size_t i = rows, j = columns;;) {
            out.knots.emplace_back(a_at(i), b_at(j));
            if (i == 0) break;
            const std::uint16_t way = came[i * (columns + 1) + j];
            i -= way / 8, j -= way % 8;
        }
        std::ranges::reverse(out.knots);
    }
    return out;
}

std::vector<ShapeCubic> rotate_start(const Measured& measured, double phase) {
    const auto index = measured.index(phase);
    const double t = measured.parameter(index, phase);
    std::vector<ShapeCubic> result;
    result.reserve(measured.curves.size() + 1);
    if (t > 0 && t < 1) result.push_back(split_shape(measured.curves[index], t).second);
    else if (t == 0) result.push_back(measured.curves[index]);
    for (std::size_t i = index + 1; i < measured.curves.size(); ++i) result.push_back(measured.curves[i]);
    for (std::size_t i = 0; i < index; ++i) result.push_back(measured.curves[i]);
    if (t > 0 && t < 1) result.push_back(split_shape(measured.curves[index], t).first);
    else if (t == 1) result.push_back(measured.curves[index]);
    return result;
}

} // namespace

Vec2 ShapeCubic::point(double parameter) const noexcept {
    const auto a = shape_mix(start, control1, parameter), b = shape_mix(control1, control2, parameter);
    const auto c = shape_mix(control2, end, parameter);
    return shape_mix(shape_mix(a, b, parameter), shape_mix(b, c, parameter), parameter);
}

std::expected<PreparedShapeMorph, ShapeMorphError>
PreparedShapeMorph::prepare(ShapeContour from, ShapeContour to, ShapeMorphOptions options) {
    if (options.max_input_segments < 1 || options.max_input_segments > 4096 ||
        options.max_output_segments < 1 || options.max_output_segments > 16384 ||
        options.arc_samples < 4 || options.arc_samples > 256 ||
        options.alignment_samples < 4 || options.alignment_samples > 128 || !options.point_path.valid())
        return std::unexpected(ShapeMorphError::invalid_options);
    // A stroke morphs into a stroke, an outline into an outline.
    if (from.closed != to.closed) return std::unexpected(ShapeMorphError::open_contour);
    const bool open = !from.closed;
    auto a = cubics(from, options.max_input_segments), b = cubics(to, options.max_input_segments);
    if (!a) return std::unexpected(a.error());
    if (!b) return std::unexpected(b.error());
    remove_constants(*a); remove_constants(*b);
    if (a->empty() || b->empty()) return std::unexpected(ShapeMorphError::degenerate_contour);
    const double aa = area(*a), ab = area(*b);
    Measured ma(*a, options.arc_samples), mb(*b, options.arc_samples);
    auto valid = [open](const Measured& m, double signed_area) -> std::expected<void, ShapeMorphError> {
        if (!std::isfinite(m.length) || !std::isfinite(signed_area))
            return std::unexpected(ShapeMorphError::numerical_range);
        // A stroke has a length, not an area (a straight one has none).
        if (!(m.length > 0) || !(m.scale > 0) || (!open && std::abs(signed_area) <= 1e-12))
            return std::unexpected(ShapeMorphError::degenerate_contour);
        for (const auto& metric : m.metrics)
            if (!(metric.length > 0) || !(metric.end > metric.start))
                return std::unexpected(ShapeMorphError::numerical_range);
        return {};
    };
    if (auto ok = valid(ma, aa); !ok) return std::unexpected(ok.error());
    if (auto ok = valid(mb, ab); !ok) return std::unexpected(ok.error());
    PreparedShapeMorph result;
    result.point_path_ = options.point_path;
    result.closed_ = !open;
    const auto apart = [](Vec2 left, Vec2 right) { return dm::sqrt((left.x - right.x) * (left.x - right.x) + (left.y - right.y) * (left.y - right.y)); };
    // Open: end to end — the target turned round when its ends lie the other way.
    // Closed: the same winding, then the start that fits best.
    const bool turn = open ? apart(a->front().start, b->back().end) + apart(a->back().end, b->front().start) <
                                 apart(a->front().start, b->front().start) + apart(a->back().end, b->back().end)
                           : (aa < 0) != (ab < 0);
    if (options.align_direction && turn) {
        reverse(*b);
        result.reversed_ = true;
        mb = Measured(*b, options.arc_samples);
    }
    if (auto ok = valid(mb, ab); !ok) return std::unexpected(ok.error());
    // The same contour at both ends (a part whose properties alone move): the search could only answer 0, since
    // the cost at 0 is exactly 0 and a candidate replaces it only when strictly less.
    const bool same = from.start == to.start && from.closed == to.closed && from.segments.size() == to.segments.size() &&
                      std::ranges::equal(from.segments, to.segments, [](const ShapeSegment& left, const ShapeSegment& right) {
                          return left.verb == right.verb && left.end == right.end && left.control1 == right.control1 && left.control2 == right.control2;
                      });
    const Phase best = !(same && !result.reversed_) && options.align_start && !open ? phase_for(ma, mb, options.alignment_samples) : Phase{};
    // Two contours of one make (a letter at two weights of its font, a rectangle and a wider one): segment for segment
    // where that lies closer than sharing their lengths out does. Corners go to corners, nothing is cut, and halfway
    // between two weights is the weight halfway.
    const auto made_alike = [&] {
        return from.segments.size() == to.segments.size() && a->size() == b->size() && !result.reversed_ &&
               std::ranges::equal(from.segments, to.segments, {}, &ShapeSegment::verb, &ShapeSegment::verb);
    };
    if (!same && !open && options.align_start && made_alike() && segments_apart(ma, mb, options.alignment_samples) <= best.cost) {
        result.from_ = std::move(*a), result.to_ = std::move(*b);
        return result;
    }
    // Unlike shapes: their features paired. Alike ones — a shape and the same one moved, turned, stretched evenly — and
    // those of more features than are worth pairing keep even shares of their lengths.
    constexpr double     close = 4e-4;  // of the size squared, a point: a fiftieth of the size apart
    constexpr std::size_t most_features = 96;
    std::vector<std::pair<double, double>> knots{{0, 0}, {1, 1}};
    double start = best.start;
    if (options.align_start && options.pair_features && !same && best.cost > close * options.alignment_samples) {
        const Traced traced_a(ma), traced_b(mb);
        if (traced_a.features.size() <= most_features && traced_b.features.size() <= most_features) {
            // The few starts from which even shares lie closest.
            std::vector<std::pair<double, std::size_t>> likely;
            for (std::size_t j = 0; j < (open ? 1 : traced_b.features.size()); ++j) {
                double sum = 0;
                for (unsigned i = 0; i < options.alignment_samples; ++i) {
                    const double u = static_cast<double>(i) / options.alignment_samples;
                    const Vec2   p = traced_a.at(u).first, q = traced_b.at(u + traced_b.features[j].at).first;
                    sum += (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y);
                }
                likely.emplace_back(sum, j);
            }
            std::ranges::sort(likely);
            likely.resize(std::min<std::size_t>(likely.size(), 3));
            std::vector<std::size_t> starts;
            for (const auto& [_, j] : likely) starts.push_back(j);
            if (auto found = paired(traced_a, traced_b, starts); !found.knots.empty()) {
                start = found.knots.front().second;
                for (auto& [u, v] : found.knots) v -= start;
                found.knots.back() = {1, 1};
                knots = std::move(found.knots);
            }
        }
    }
    result.phase_ = mb.at_corner(start);
    if (result.phase_ != 0) {
        *b = rotate_start(mb, result.phase_);
        mb = Measured(*b, options.arc_samples);
    }
    if (auto ok = valid(mb, ab); !ok) return std::unexpected(ok.error());
    // Both cut where either has an end, and where one share of the lengths gives way to another.
    std::vector<std::pair<double, double>> boundaries = knots;
    boundaries.reserve(knots.size() + ma.metrics.size() + mb.metrics.size());
    const auto through = [&](double at, auto from, auto into) {
        auto next = std::ranges::upper_bound(knots, at, {}, from);
        if (next == knots.end()) --next;
        if (next == knots.begin()) ++next;
        const auto   last = std::prev(next);
        const double share = (at - std::invoke(from, *last)) / (std::invoke(from, *next) - std::invoke(from, *last));
        return std::invoke(into, *last) + (std::invoke(into, *next) - std::invoke(into, *last)) * share;
    };
    using Knot = std::pair<double, double>;
    if (knots.size() == 2) {
        for (const auto& m : ma.metrics) boundaries.emplace_back(m.end, m.end);
        for (const auto& m : mb.metrics) boundaries.emplace_back(m.end, m.end);
    } else {
        for (const auto& m : ma.metrics) boundaries.emplace_back(m.end, through(m.end, &Knot::first, &Knot::second));
        for (const auto& m : mb.metrics) boundaries.emplace_back(through(m.end, &Knot::second, &Knot::first), m.end);
    }
    std::ranges::sort(boundaries);
    // Two ends a hair apart are one: a corner of each that met there.
    constexpr double hair = 1e-9;
    const double     near = knots.size() == 2 ? 0 : hair;
    std::vector<Knot> kept{boundaries.front()};
    for (const Knot& one : boundaries)
        if (one.first - kept.back().first > near && one.second - kept.back().second > near) kept.push_back(one);
    if (kept.back() != Knot{1, 1}) kept.back() = {1, 1};
    boundaries = std::move(kept);
    if (boundaries.size() - 1 > options.max_output_segments)
        return std::unexpected(ShapeMorphError::segment_budget);
    result.from_.reserve(boundaries.size() - 1); result.to_.reserve(boundaries.size() - 1);
    auto append = [](std::vector<ShapeCubic>& output, const Measured& m, double lo, double hi) {
        const auto index = m.index((lo + hi) / 2);
        output.push_back(portion(m.curves[index], m.parameter(index, lo), m.parameter(index, hi)));
    };
    for (std::size_t i = 1; i < boundaries.size(); ++i) {
        append(result.from_, ma, boundaries[i - 1].first, boundaries[i].first);
        append(result.to_, mb, boundaries[i - 1].second, boundaries[i].second);
    }
    // Shared vertices make closure bit-exact, including rounding at split seams
    // (an open stroke keeps its own two ends).
    for (auto* curves : {&result.from_, &result.to_}) {
        for (std::size_t i = 1; i < curves->size(); ++i) (*curves)[i].start = (*curves)[i - 1].end;
        if (!open) curves->back().end = curves->front().start;
    }
    return result;
}

std::expected<ShapeMeasure, ShapeMorphError> measure(ShapeContour contour, std::size_t max_segments) {
    auto curves = cubics(contour, max_segments);
    if (!curves) return std::unexpected(curves.error());
    const auto measured = mlibs::geom::measure(std::span<const ShapeCubic>(*curves));
    return ShapeMeasure{measured.area, {measured.centroid_x, measured.centroid_y}};
}

bool is_point(ShapeContour contour) noexcept {
    const double near = 1e-9 * (1 + std::max(std::abs(contour.start.x), std::abs(contour.start.y)));
    const auto here = [&](Vec2 at) { return std::abs(at.x - contour.start.x) <= near && std::abs(at.y - contour.start.y) <= near; };
    return std::ranges::all_of(contour.segments, [&](const ShapeSegment& segment) {
        return here(segment.end) && (segment.verb == ShapeVerb::line || here(segment.control1)) && (segment.verb != ShapeVerb::cubic || here(segment.control2));
    });
}

namespace {
// How wide and how tall a closed contour is (its curves looked at by quarters).
Vec2 size_of(const ShapeContour& contour) {
    const auto curves = cubics(contour, 4096);
    if (!curves || curves->empty()) return {};
    Vec2 low = contour.start, high = contour.start;
    for (const ShapeCubic& curve : *curves)
        for (const double at : {0.25, 0.5, 0.75, 1.0}) {
            const double back = 1 - at;
            const auto along = [&](double Vec2::*axis) {
                return back * back * back * curve.start.*axis + 3 * back * back * at * curve.control1.*axis + 3 * back * at * at * curve.control2.*axis + at * at * at * curve.end.*axis;
            };
            const Vec2 point{along(&Vec2::x), along(&Vec2::y)};
            low = {std::min(low.x, point.x), std::min(low.y, point.y)};
            high = {std::max(high.x, point.x), std::max(high.y, point.y)};
        }
    return {high.x - low.x, high.y - low.y};
}
}  // namespace

std::expected<std::vector<ContourPair>, ContourPairFailure>
pair_contours(std::span<const ShapeContour> from, std::span<const ShapeContour> to, const ContourRules& rules) {
    constexpr auto none = ContourPair::none;
    struct Measured { std::size_t index; ShapeMeasure measure; bool outline; bool open = false; Vec2 size{}; };
    const auto measure_all = [](std::span<const ShapeContour> contours, bool from_end) -> std::expected<std::vector<Measured>, ContourPairFailure> {
        std::vector<Measured> measured;
        for (std::size_t index = 0; index < contours.size(); ++index) {
            const auto& view = contours[index];
            if (!view.closed) {
                // A stroke: no area; where it lies, the mean of its points. It pairs only with a stroke.
                if (view.segments.empty()) return std::unexpected(ContourPairFailure{ContourPairError::open_contour, from_end, index});
                Vec2 sum = view.start;
                for (const auto& segment : view.segments) sum = {sum.x + segment.end.x, sum.y + segment.end.y};
                const double count = static_cast<double>(view.segments.size() + 1);
                measured.push_back({index, ShapeMeasure{0, {sum.x / count, sum.y / count}}, false, true});
                continue;
            }
            // A contour that is one point (a grown contour's first frame) is no contour.
            if (is_point(view)) continue;
            const auto value = measure(view);
            if (!value) return std::unexpected(ContourPairFailure{ContourPairError::measure, from_end, index, value.error()});
            measured.push_back({index, *value, true, false, size_of(view)});
        }
        double largest = 0, sign = 1;
        for (const auto& item : measured)
            if (!item.open && std::abs(item.measure.area) > largest) { largest = std::abs(item.measure.area); sign = item.measure.area < 0 ? -1 : 1; }
        for (auto& item : measured) item.outline = item.open || item.measure.area * sign >= 0;
        return measured;
    };
    const auto sources = measure_all(from, true);
    if (!sources) return std::unexpected(sources.error());
    const auto targets = measure_all(to, false);
    if (!targets) return std::unexpected(targets.error());
    double extent = 0;
    for (const auto* side : {&*sources, &*targets})
        for (const auto& item : *side) extent = std::max(extent, item.size.x * item.size.y);
    extent = extent > 0 ? std::sqrt(extent) : 1;
    // How much wider and taller one is than the other, not how much more ink it has: a letter's thin limb and the same
    // one heavy are one limb, whose area is many times the other's.
    const auto apart = [&](double left, double right) {
        const double least = 1e-3 * extent;
        return std::abs(dm::log(std::max(left, least) / std::max(right, least)));
    };
    const auto distance = [](Vec2 left, Vec2 right) { return std::sqrt((left.x - right.x) * (left.x - right.x) + (left.y - right.y) * (left.y - right.y)); };
    struct Candidate { double cost; std::size_t from, to; };
    std::vector<Candidate> candidates;
    for (std::size_t from_index = 0; from_index < sources->size(); ++from_index)
        for (std::size_t to_index = 0; to_index < targets->size(); ++to_index) {
            const auto& left = (*sources)[from_index];
            const auto& right = (*targets)[to_index];
            if (left.open != right.open || left.outline != right.outline) continue;
            const double sizes = left.open ? 0.0 : apart(left.size.x, right.size.x) + apart(left.size.y, right.size.y);
            candidates.push_back({rules.distance * distance(left.measure.centroid, right.measure.centroid) / extent + rules.size * sizes, from_index, to_index});
        }
    std::ranges::sort(candidates, [](const Candidate& left, const Candidate& right) {
        return std::tie(left.cost, left.from, left.to) < std::tie(right.cost, right.from, right.to);
    });
    std::vector<std::size_t> paired_to(sources->size(), none), paired_from(targets->size(), none);
    for (const auto& pin : rules.pins) {
        const auto found_from = std::ranges::find(*sources, pin.from, &Measured::index);
        const auto found_to = std::ranges::find(*targets, pin.to, &Measured::index);
        if (found_from == sources->end() || found_to == targets->end() || found_from->outline != found_to->outline || found_from->open != found_to->open)
            return std::unexpected(ContourPairFailure{ContourPairError::invalid_pin, true, pin.from});
        const auto from_index = static_cast<std::size_t>(found_from - sources->begin());
        const auto to_index = static_cast<std::size_t>(found_to - targets->begin());
        if (paired_to[from_index] != none || paired_from[to_index] != none)
            return std::unexpected(ContourPairFailure{ContourPairError::invalid_pin, true, pin.from});
        paired_to[from_index] = to_index;
        paired_from[to_index] = from_index;
    }
    for (const auto& candidate : candidates)
        if (paired_to[candidate.from] == none && paired_from[candidate.to] == none) {
            paired_to[candidate.from] = candidate.to;
            paired_from[candidate.to] = candidate.from;
        }
    // Where a contour alone begins or ends: an outline at the nearest outline
    // of the other end (it splits off or merges in), a hole at its own centre.
    const auto meeting = [&](const Measured& alone, const std::vector<Measured>& other) {
        if (!alone.outline || alone.open) return alone.measure.centroid;
        std::optional<Vec2> nearest;
        for (const auto& item : other)
            if (item.outline && !item.open && (!nearest || distance(item.measure.centroid, alone.measure.centroid) < distance(*nearest, alone.measure.centroid)))
                nearest = item.measure.centroid;
        return nearest.value_or(alone.measure.centroid);
    };
    std::vector<ContourPair> pairs;
    for (std::size_t from_index = 0; from_index < sources->size(); ++from_index)
        if (paired_to[from_index] != none) pairs.push_back({(*sources)[from_index].index, (*targets)[paired_to[from_index]].index});
    for (std::size_t from_index = 0; from_index < sources->size(); ++from_index)
        if (paired_to[from_index] == none) pairs.push_back({(*sources)[from_index].index, none, meeting((*sources)[from_index], *targets)});
    for (std::size_t to_index = 0; to_index < targets->size(); ++to_index)
        if (paired_from[to_index] == none) pairs.push_back({none, (*targets)[to_index].index, meeting((*targets)[to_index], *sources)});
    return pairs;
}

std::expected<PreparedShapeMorph, ShapeMorphError>
PreparedShapeMorph::grow(Vec2 point, ShapeContour to, ShapeMorphOptions options, bool reverse) {
    auto grown = shrink(to, point, options);
    if (!grown) return grown;
    std::swap(grown->from_, grown->to_);
    if (reverse) {
        hanim::reverse(grown->to_);
        grown->reversed_ = true;
    }
    return grown;
}

std::expected<PreparedShapeMorph, ShapeMorphError>
PreparedShapeMorph::shrink(ShapeContour from, Vec2 point, ShapeMorphOptions options) {
    if (options.max_input_segments < 1 || options.max_input_segments > 4096 || options.max_output_segments < 1 ||
        options.max_output_segments > 16384 || !options.point_path.valid())
        return std::unexpected(ShapeMorphError::invalid_options);
    if (!finite(point)) return std::unexpected(ShapeMorphError::nonfinite_coordinate);
    if (!in_range(point)) return std::unexpected(ShapeMorphError::numerical_range);
    auto curves = cubics(from, options.max_input_segments);
    if (!curves) return std::unexpected(curves.error());
    remove_constants(*curves);
    if (curves->empty() || (from.closed && std::abs(area(*curves)) <= 1e-12)) return std::unexpected(ShapeMorphError::degenerate_contour);
    if (curves->size() > options.max_output_segments) return std::unexpected(ShapeMorphError::segment_budget);
    PreparedShapeMorph result;
    result.point_path_ = options.point_path;
    result.closed_ = from.closed;
    result.from_ = std::move(*curves);
    result.to_.assign(result.from_.size(), ShapeCubic{point, point, point, point});
    return result;
}

std::expected<std::size_t, ShapeMorphError>
PreparedShapeMorph::sample(double progress, std::span<ShapeCubic> output) const noexcept {
    if (from_.empty()) return std::unexpected(ShapeMorphError::unprepared);
    if (!std::isfinite(progress)) return std::unexpected(ShapeMorphError::invalid_progress);
    if (output.size() < from_.size()) return std::unexpected(ShapeMorphError::output_too_small);
    const double t = std::clamp(progress, 0.0, 1.0);
    if (point_path_.linear()) {
        // Ordinary morphs keep the original direct loop; a process modifier
        // must not add a dispatch/call to every point of the default path.
        for (std::size_t i = 0; i < from_.size(); ++i) {
            const auto& a = from_[i]; const auto& b = to_[i];
            output[i] = {shape_mix(a.start, b.start, t), shape_mix(a.control1, b.control1, t),
                         shape_mix(a.control2, b.control2, t), shape_mix(a.end, b.end, t)};
        }
        return from_.size();
    }
    for (std::size_t i = 0; i < from_.size(); ++i) {
        const auto& a = from_[i]; const auto& b = to_[i];
        output[i] = {point_path_.interpolate(a.start, b.start, t), point_path_.interpolate(a.control1, b.control1, t),
                     point_path_.interpolate(a.control2, b.control2, t), point_path_.interpolate(a.end, b.end, t)};
    }
    return from_.size();
}

std::expected<ShapeCubic, ShapeMorphError>
PreparedShapeMorph::sample_segment(double progress, std::size_t segment) const noexcept {
    if (from_.empty()) return std::unexpected(ShapeMorphError::unprepared);
    if (!std::isfinite(progress)) return std::unexpected(ShapeMorphError::invalid_progress);
    if (segment >= from_.size()) return std::unexpected(ShapeMorphError::invalid_segment);
    const double t = std::clamp(progress, 0.0, 1.0);
    const auto& a = from_[segment]; const auto& b = to_[segment];
    if (point_path_.linear())
        return ShapeCubic{shape_mix(a.start, b.start, t), shape_mix(a.control1, b.control1, t),
                          shape_mix(a.control2, b.control2, t), shape_mix(a.end, b.end, t)};
    return ShapeCubic{point_path_.interpolate(a.start, b.start, t), point_path_.interpolate(a.control1, b.control1, t),
                      point_path_.interpolate(a.control2, b.control2, t), point_path_.interpolate(a.end, b.end, t)};
}

std::expected<std::size_t, ShapeMorphError>
PreparedShapeMorph::sample(const Turn::Frame& turn, std::span<ShapeCubic> output) const noexcept {
    if (from_.empty()) return std::unexpected(ShapeMorphError::unprepared);
    if (!std::isfinite(turn.t)) return std::unexpected(ShapeMorphError::invalid_progress);
    if (output.size() < from_.size()) return std::unexpected(ShapeMorphError::output_too_small);
    for (std::size_t i = 0; i < from_.size(); ++i) output[i] = *sample_segment(turn, i);
    return from_.size();
}

std::expected<ShapeCubic, ShapeMorphError>
PreparedShapeMorph::sample_segment(const Turn::Frame& turn, std::size_t segment) const noexcept {
    if (from_.empty()) return std::unexpected(ShapeMorphError::unprepared);
    if (!std::isfinite(turn.t)) return std::unexpected(ShapeMorphError::invalid_progress);
    if (segment >= from_.size()) return std::unexpected(ShapeMorphError::invalid_segment);
    const auto& a = from_[segment]; const auto& b = to_[segment];
    return ShapeCubic{turn.interpolate(a.start, b.start, point_path_), turn.interpolate(a.control1, b.control1, point_path_),
                      turn.interpolate(a.control2, b.control2, point_path_), turn.interpolate(a.end, b.end, point_path_)};
}

} // namespace hanim
