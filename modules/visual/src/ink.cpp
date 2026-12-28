module hanim.visual;

import std;
import hanim.core;
import mlibs.geom;
import mrender.vector;

namespace hanim::visual {
namespace {

mrender::Point point(Vec2 v) noexcept { return {static_cast<float>(v.x), static_cast<float>(v.y)}; }

void add(mrender::Path& path, Vec2 start, std::span<const ShapeSegment> segments, bool closed) {
    path.move_to(point(start));
    for (const ShapeSegment& s : segments) {
        switch (s.verb) {
            case ShapeVerb::line: path.line_to(point(s.end)); break;
            case ShapeVerb::quadratic: path.quad_to(point(s.control1), point(s.end)); break;
            case ShapeVerb::cubic: path.cubic_to(point(s.control1), point(s.control2), point(s.end)); break;
        }
    }
    if (closed) path.close();
}

}  // namespace

mrender::Path path_of(std::span<const ShapeContour> contours) {
    mrender::Path path;
    for (const ShapeContour& c : contours) add(path, c.start, c.segments, c.closed);
    return path;
}

mrender::Path path_of(std::span<const PathContour> contours) {
    mrender::Path path;
    for (const PathContour& c : contours) add(path, c.start, c.segments, c.closed);
    return path;
}

void stroke_trimmed(mrender::DisplayList& list, std::span<const ShapeContour> contours, const Trim& trim, const mrender::StrokeStyle& style,
                    const mrender::Paint& paint) {
    const std::vector<PathContour> part = trim_contours(contours, trim);
    if (part.empty()) return;
    list.stroke_path(path_of(part), style, paint);
}

mlibs::geom::Affine copy_matrix(const RepeatedCopy& copy) noexcept {
    const Transform2D& t = copy.transform;
    const double cosine = dm::cos(t.rotate), sine = dm::sin(t.rotate);
    const double a = cosine * t.sx, b = sine * t.sx, c = -sine * t.sy, d = cosine * t.sy;
    const double e = copy.anchor.x - (a * copy.anchor.x + c * copy.anchor.y) + t.tx;
    const double f = copy.anchor.y - (b * copy.anchor.x + d * copy.anchor.y) + t.ty;
    return {static_cast<float>(a), static_cast<float>(b), static_cast<float>(c), static_cast<float>(d), static_cast<float>(e), static_cast<float>(f)};
}

mrender::GlyphStyle mixed(const mrender::GlyphStyle& from, const mrender::GlyphStyle& to, double weight) noexcept {
    if (weight <= 0) return from;
    if (weight >= 1) return to;
    const auto lerp = [&](float x, float y) { return static_cast<float>(x + (y - x) * weight); };
    mrender::GlyphStyle out;
    out.transform = {lerp(from.transform.a, to.transform.a), lerp(from.transform.b, to.transform.b), lerp(from.transform.c, to.transform.c),
                     lerp(from.transform.d, to.transform.d), lerp(from.transform.e, to.transform.e), lerp(from.transform.f, to.transform.f)};
    out.opacity = lerp(from.opacity, to.opacity);
    out.tint = {lerp(from.tint.r, to.tint.r), lerp(from.tint.g, to.tint.g), lerp(from.tint.b, to.tint.b), lerp(from.tint.a, to.tint.a)};
    return out;
}

void style_glyph_range(mrender::DisplayList& list, std::size_t command, const RangeSelector& selector, std::span<const std::uint64_t> keys,
                       const mrender::GlyphStyle& rest, const mrender::GlyphStyle& target) {
    const std::vector<double> weight = select(selector, keys);
    std::vector<mrender::GlyphStyle> styles;
    styles.reserve(weight.size());
    for (const double w : weight) styles.push_back(mixed(rest, target, w));
    list.style_glyphs(command, styles);
}

}  // namespace hanim::visual
