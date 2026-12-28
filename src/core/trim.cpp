module hanim.core;

import std;

namespace hanim {
namespace {

constexpr std::size_t pieces = 16;  // sub-intervals of a segment's parameter whose lengths are tabulated

struct Segment {
    ShapeVerb verb = ShapeVerb::line;
    Vec2      p0{}, c1{}, c2{}, p3{};
    double    length = 0;
    std::array<double, pieces + 1> cumulative{};  // the length up to each sub-interval's end
};

Vec2 sub(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
Vec2 mix(Vec2 a, Vec2 b, double t) noexcept {
    if (t == 0) return a;
    if (t == 1) return b;
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

// |B'(t)|.
double speed(const Segment& s, double t) noexcept {
    Vec2 d;
    switch (s.verb) {
        case ShapeVerb::line: d = sub(s.p3, s.p0); break;
        case ShapeVerb::quadratic: {
            const Vec2 a = sub(s.c1, s.p0), b = sub(s.p3, s.c1);
            d = {2 * ((1 - t) * a.x + t * b.x), 2 * ((1 - t) * a.y + t * b.y)};
            break;
        }
        case ShapeVerb::cubic: {
            const Vec2 a = sub(s.c1, s.p0), b = sub(s.c2, s.c1), c = sub(s.p3, s.c2);
            const double u = 1 - t;
            d = {3 * (u * u * a.x + 2 * u * t * b.x + t * t * c.x), 3 * (u * u * a.y + 2 * u * t * b.y + t * t * c.y)};
            break;
        }
    }
    return dm::sqrt(d.x * d.x + d.y * d.y);
}

// Five-point Gauss–Legendre over [from, to].
double integrate(const Segment& s, double from, double to) noexcept {
    constexpr std::array<double, 5> node{0.0, -0.5384693101056831, 0.5384693101056831, -0.9061798459386640, 0.9061798459386640};
    constexpr std::array<double, 5> weight{0.5688888888888889, 0.4786286704993665, 0.4786286704993665, 0.2369268850561891, 0.2369268850561891};
    const double half = (to - from) / 2, middle = (to + from) / 2;
    double sum = 0;
    for (std::size_t i = 0; i < 5; ++i) sum += weight[i] * speed(s, middle + half * node[i]);
    return sum * half;
}

Segment make(ShapeVerb verb, Vec2 p0, Vec2 c1, Vec2 c2, Vec2 p3) noexcept {
    Segment s{verb, p0, c1, c2, p3, 0, {}};
    if (verb == ShapeVerb::line) {
        s.length = dm::sqrt((p3.x - p0.x) * (p3.x - p0.x) + (p3.y - p0.y) * (p3.y - p0.y));
        for (std::size_t j = 0; j <= pieces; ++j) s.cumulative[j] = s.length * static_cast<double>(j) / pieces;
        return s;
    }
    double total = 0;
    for (std::size_t j = 0; j < pieces; ++j) {
        total += integrate(s, static_cast<double>(j) / pieces, static_cast<double>(j + 1) / pieces);
        s.cumulative[j + 1] = total;
    }
    s.length = total;
    return s;
}

// The parameter at which the arc length from the start is `length`.
double parameter_at(const Segment& s, double length) noexcept {
    if (length <= 0) return 0;
    if (length >= s.length) return 1;
    if (s.verb == ShapeVerb::line) return length / s.length;
    std::size_t j = 0;
    while (j + 1 < pieces && s.cumulative[j + 1] < length) ++j;
    const double want = length - s.cumulative[j];
    double low = static_cast<double>(j) / pieces, high = static_cast<double>(j + 1) / pieces;
    const double begin = low;
    for (int i = 0; i < 52; ++i) {
        const double middle = (low + high) / 2;
        if (integrate(s, begin, middle) < want) low = middle;
        else high = middle;
    }
    return (low + high) / 2;
}

// The curve between two parameters, as a segment from its start point.
ShapeSegment cut(const Segment& s, double t0, double t1, Vec2& from) noexcept {
    if (s.verb == ShapeVerb::line) {
        from = mix(s.p0, s.p3, t0);
        return ShapeSegment::line(t1 == 1 ? s.p3 : mix(s.p0, s.p3, t1));
    }
    if (s.verb == ShapeVerb::quadratic) {
        // The right part from t0, then the left part up to t1 of what is left.
        Vec2 a = s.p0, b = s.c1, c = s.p3;
        if (t0 > 0) {
            const Vec2 ab = mix(a, b, t0), bc = mix(b, c, t0);
            a = mix(ab, bc, t0), b = bc;
        }
        from = a;
        const double u = t0 >= 1 ? 1 : (t1 - t0) / (1 - t0);
        if (u < 1) {
            const Vec2 ab = mix(a, b, u), bc = mix(b, c, u);
            b = ab, c = mix(ab, bc, u);
        }
        return ShapeSegment::quadratic(b, c);
    }
    Vec2 a = s.p0, b = s.c1, c = s.c2, d = s.p3;
    if (t0 > 0) {
        const Vec2 ab = mix(a, b, t0), bc = mix(b, c, t0), cd = mix(c, d, t0);
        const Vec2 abc = mix(ab, bc, t0), bcd = mix(bc, cd, t0);
        a = mix(abc, bcd, t0), b = bcd, c = cd;
    }
    from = a;
    const double u = t0 >= 1 ? 1 : (t1 - t0) / (1 - t0);
    if (u < 1) {
        const Vec2 ab = mix(a, b, u), bc = mix(b, c, u), cd = mix(c, d, u);
        const Vec2 abc = mix(ab, bc, u), bcd = mix(bc, cd, u);
        b = ab, c = abc, d = mix(abc, bcd, u);
    }
    return ShapeSegment::cubic(b, c, d);
}

struct Measured {
    Vec2                 start{};
    std::vector<Segment> segments;
    std::vector<double>  offsets;  // the length at each segment's start
    double               length = 0;
    bool                 closed = false;
};

Measured measured_of(const ShapeContour& contour) {
    Measured m;
    m.start = contour.start;
    m.closed = contour.closed;
    Vec2 at = contour.start;
    const auto add = [&](Segment s) {
        if (!(s.length > 0)) return;  // a stretch with no length is no part of the path
        m.offsets.push_back(m.length);
        m.length += s.length;
        m.segments.push_back(s);
    };
    for (const ShapeSegment& segment : contour.segments) {
        add(make(segment.verb, at, segment.control1, segment.control2, segment.end));
        at = segment.end;
    }
    if (contour.closed && (at.x != contour.start.x || at.y != contour.start.y)) add(make(ShapeVerb::line, at, at, at, contour.start));
    return m;
}

// The part of one measured contour between two lengths, as an open contour (empty: nothing of it).
std::optional<PathContour> extract(const Measured& m, double from, double to) {
    from = std::max(from, 0.0), to = std::min(to, m.length);
    if (!(to > from)) return std::nullopt;
    PathContour out;
    bool first = true;
    for (std::size_t i = 0; i < m.segments.size(); ++i) {
        const Segment& s = m.segments[i];
        const double begin = m.offsets[i], end = begin + s.length;
        if (end <= from || begin >= to) continue;
        const double a = std::max(from, begin) - begin, b = std::min(to, end) - begin;
        const double t0 = a <= 0 ? 0.0 : parameter_at(s, a), t1 = b >= s.length ? 1.0 : parameter_at(s, b);
        if (!(t1 > t0)) continue;
        Vec2 piece_start;
        const ShapeSegment piece = cut(s, t0, t1, piece_start);
        if (first) out.start = piece_start, first = false;
        out.segments.push_back(piece);
    }
    if (out.segments.empty()) return std::nullopt;
    return out;
}

PathContour copy_of(const ShapeContour& c) {
    return {c.start, std::vector<ShapeSegment>(c.segments.begin(), c.segments.end()), c.closed};
}

}  // namespace

double arc_length(const ShapeContour& contour) noexcept { return measured_of(contour).length; }

std::vector<PathContour> trim_contours(std::span<const ShapeContour> contours, const Trim& trim) {
    std::vector<PathContour> out;
    if (!std::isfinite(trim.start) || !std::isfinite(trim.end) || !std::isfinite(trim.offset)) return out;
    const double low = std::min(trim.start, trim.end), high = std::max(trim.start, trim.end);
    const double span = high - low;
    if (!(span > 0)) return out;
    std::vector<Measured> measured;
    for (const ShapeContour& c : contours) measured.push_back(measured_of(c));
    if (span >= 1) {
        for (std::size_t i = 0; i < contours.size(); ++i)
            if (measured[i].length > 0) out.push_back(copy_of(contours[i]));
        return out;
    }
    // The window in fractions of a whole turn: where it begins, wrapped, and how wide.
    double begin = low + trim.offset;
    begin -= std::floor(begin);
    const double finish = begin + span;
    if (trim.contours == Trim::Contours::each) {
        for (const Measured& m : measured) {
            if (!(m.length > 0)) continue;
            if (finish <= 1) {
                if (auto p = extract(m, begin * m.length, finish * m.length)) out.push_back(std::move(*p));
                continue;
            }
            auto tail = extract(m, begin * m.length, m.length);
            auto head = extract(m, 0, (finish - 1) * m.length);
            if (m.closed && tail && head) {
                tail->segments.insert(tail->segments.end(), head->segments.begin(), head->segments.end());
                out.push_back(std::move(*tail));
                continue;
            }
            if (tail) out.push_back(std::move(*tail));
            if (head) out.push_back(std::move(*head));
        }
        return out;
    }
    // One length for all of them, in order.
    double total = 0;
    for (const Measured& m : measured) total += m.length;
    if (!(total > 0)) return out;
    const auto window = [&](double a, double b) {
        double base = 0;
        for (const Measured& m : measured) {
            if (m.length > 0)
                if (auto p = extract(m, a * total - base, b * total - base)) out.push_back(std::move(*p));
            base += m.length;
        }
    };
    if (finish <= 1) window(begin, finish);
    else window(begin, 1), window(0, finish - 1);
    return out;
}

}  // namespace hanim
