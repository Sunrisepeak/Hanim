// hanim.svg: mlibs.svg's rendering tree to hanim's parts, each refusal said; the object drawn through
// hanim.render.vector.
module hanim.svg;

import std;
import hanim.render.vector;

namespace hanim::svg {

namespace {

namespace sv = mlibs::svg;
namespace geom = mlibs::geom;

bool is_shape(sv::Kind kind) {
    using enum sv::Kind;
    return kind == path || kind == rect || kind == circle || kind == ellipse || kind == line || kind == polyline || kind == polygon;
}
bool has_markers(sv::Kind kind) {
    using enum sv::Kind;
    return kind == path || kind == line || kind == polyline || kind == polygon;
}

// What a contour is to hanim's shapes: one it takes, one that draws nothing (dropped), or one SVG draws that hanim's
// shapes cannot hold — a contour of no length (round and square caps draw it as a dot) or a closed one enclosing no
// area (a stroke draws it as a line there and back).
enum class Usable : std::uint8_t { taken, nothing, dot, flat };
Usable usable(const Contour& contour, bool stroked, StrokeCap cap) {
    const auto shape = contour.view();
    if (!shape) return Usable::nothing;
    Vec2 low = shape->start, high = shape->start, at = shape->start;
    double area = 0;
    const auto add = [&](Vec2 point) {
        low = {std::min(low.x, point.x), std::min(low.y, point.y)}, high = {std::max(high.x, point.x), std::max(high.y, point.y)};
    };
    for (const ShapeSegment& segment : shape->segments) {
        // The area by the curve flattened (enough to tell none from some).
        const Vec2 from = at;
        for (int step = 1; step <= 16; ++step) {
            const double t = step / 16.0, u = 1 - t;
            Vec2 point = segment.end;
            if (segment.verb == ShapeVerb::quadratic)
                point = {u * u * from.x + 2 * u * t * segment.control1.x + t * t * segment.end.x, u * u * from.y + 2 * u * t * segment.control1.y + t * t * segment.end.y};
            else if (segment.verb == ShapeVerb::cubic)
                point = {u * u * u * from.x + 3 * u * u * t * segment.control1.x + 3 * u * t * t * segment.control2.x + t * t * t * segment.end.x,
                         u * u * u * from.y + 3 * u * u * t * segment.control1.y + 3 * u * t * t * segment.control2.y + t * t * t * segment.end.y};
            else if (step < 16)
                continue;
            area += at.x * point.y - point.x * at.y;
            at = point;
        }
        add(segment.end);
        if (segment.verb != ShapeVerb::line) add(segment.control1);
        if (segment.verb == ShapeVerb::cubic) add(segment.control2);
    }
    area += at.x * shape->start.y - shape->start.x * at.y;
    const bool point = shape->segments.empty() || (high.x - low.x == 0 && high.y - low.y == 0);
    if (point) return stroked && cap != StrokeCap::butt ? Usable::dot : Usable::nothing;
    if (shape->closed && std::abs(area) < 1e-9) return stroked ? Usable::flat : Usable::nothing;
    return Usable::taken;
}

// A stroke as hanim's parts hold it: what SVG draws and one part's stroke cannot, in parts of its own.
struct Stroked {
    std::vector<Contour> lines;  // stroked: the outline's own contours, or the dashes they are cut into
    std::vector<Contour> dots;   // filled: what the caps draw of a subpath or a dash of no length
    std::vector<Contour> flats;  // stroked with their joins' ends: closed subpaths that enclose nothing, there and back
    bool                 cut = false;  // `lines` are dashes
    bool                 kept = true;  // false: more dashes than a part holds; the stroke whole
};

constexpr std::size_t most_dashes = 4096;  // a part's contours (PathImportLimits)

// What a cap draws where there is no length: a disc, or a square along `way`.
Contour dot(Vec2 centre, Vec2 way, double width, StrokeCap cap) {
    const double half = width / 2;
    PathContour outline{.closed = true};
    if (cap == StrokeCap::round) {
        const double reach = half * 0.5522847498307936;  // a quarter circle's cubic
        const auto at = [&](double x, double y) { return Vec2{centre.x + x, centre.y + y}; };
        outline.start = at(half, 0);
        outline.segments = {ShapeSegment::cubic(at(half, reach), at(reach, half), at(0, half)), ShapeSegment::cubic(at(-reach, half), at(-half, reach), at(-half, 0)),
                            ShapeSegment::cubic(at(-half, -reach), at(-reach, -half), at(0, -half)), ShapeSegment::cubic(at(reach, -half), at(half, -reach), at(half, 0))};
    } else {
        const Vec2 along{way.x * half, way.y * half}, across{-along.y, along.x};
        outline.start = {centre.x - along.x - across.x, centre.y - along.y - across.y};
        outline.segments = {ShapeSegment::line({centre.x + along.x - across.x, centre.y + along.y - across.y}),
                            ShapeSegment::line({centre.x + along.x + across.x, centre.y + along.y + across.y}),
                            ShapeSegment::line({centre.x - along.x + across.x, centre.y - along.y + across.y})};
    }
    return Contour::copy(outline.view()).value_or(Contour{});
}

// `shape` cut into its dashes. The pattern begins anew on each subpath; on a closed one a dash that runs over the
// start is one dash (SVG 2 §13.5.6, and what resvg draws).
void cut_into_dashes(const ShapeContour& shape, const sv::Dashes& dashes, double width, StrokeCap cap, Stroked& out) {
    const double length = arc_length(shape);
    if (!(length > 0)) return;
    double total = 0;
    for (const double each : dashes.lengths) total += each;
    double phase = std::isfinite(total) ? std::fmod(dashes.offset, total) : dashes.offset;
    if (phase < 0) phase += std::isfinite(total) ? total : 0;
    struct Dash {
        double from = 0, to = 0;
    };
    std::vector<Dash> on;
    const std::size_t count = dashes.lengths.size();
    double at = -phase;
    for (std::size_t index = 0; at < length; ++index) {
        const double each = dashes.lengths[index % count];
        const Dash   dash{std::max(at, 0.0), std::min(at + each, length)};
        if (index % 2 == 0 && dash.to >= dash.from && (dash.to > dash.from || (each == 0 && at >= 0))) on.push_back(dash);
        if (out.lines.size() + out.dots.size() + on.size() > most_dashes) {
            out.kept = false;
            return;
        }
        at += each;
    }
    const auto piece = [&](double from, double span) -> std::optional<PathContour> {
        const std::array one{shape};
        auto cut = trim_contours(one, {.start = 0, .end = span / length, .offset = from / length});
        return cut.empty() ? std::nullopt : std::optional(std::move(cut.front()));
    };
    if (shape.closed && on.size() > 1 && on.front().from == 0 && on.front().to > 0 && on.back().to == length && on.back().from < length) {
        on.back().to += on.front().to;
        on.erase(on.begin());
    }
    for (const Dash& dash : on) {
        if (dash.to - dash.from >= length) {
            out.lines.push_back(Contour::copy(shape).value_or(Contour{}));
        } else if (dash.to > dash.from) {
            if (const auto drawn = piece(dash.from, dash.to - dash.from)) out.lines.push_back(Contour::copy(drawn->view()).value_or(Contour{}));
        } else if (cap != StrokeCap::butt) {
            // No length: the caps alone, along the path there.
            const double hair = length * 1e-6;
            const auto   near = piece(std::min(dash.from, length - hair), hair);
            if (!near) continue;
            const Vec2   to = near->segments.back().end, way{to.x - near->start.x, to.y - near->start.y};
            const double size = std::hypot(way.x, way.y);
            out.dots.push_back(dot(near->start, size > 0 ? Vec2{way.x / size, way.y / size} : Vec2{1, 0}, width, cap));
        }
    }
}

Stroked stroked(const ImportedPath& outline, const sv::Dashes& dashes, const PartStroke& stroke) {
    Stroked out;
    // A gap of no length cuts too: each dash ends in its own caps, and no join is drawn where one meets the next.
    const bool gaps = !dashes.lengths.empty();
    for (const ImportedContour& contour : outline.contours) {
        const auto shape = contour.geometry.view();
        if (!shape) continue;
        switch (usable(contour.geometry, true, stroke.cap)) {
            case Usable::nothing: break;
            case Usable::dot: out.dots.push_back(dot(shape->start, {1, 0}, stroke.width, stroke.cap)); break;
            case Usable::flat:
                if (!gaps) {
                    std::vector<ShapeSegment> there(shape->segments.begin(), shape->segments.end());
                    there.push_back(ShapeSegment::line(shape->start));
                    out.flats.push_back(Contour::copy({shape->start, there, false}).value_or(Contour{}));
                    break;
                }
                [[fallthrough]];
            case Usable::taken:
                if (gaps) cut_into_dashes(*shape, dashes, stroke.width, stroke.cap, out);
                else out.lines.push_back(contour.geometry);
                break;
        }
    }
    out.cut = gaps;
    return out;
}

std::array<double, 6> matrix_of(const geom::AffineD& affine) { return {affine.a, affine.b, affine.c, affine.d, affine.e, affine.f}; }

Rgba rgba_of(const geom::Color& colour, double alpha) {
    return {colour.r, colour.g, colour.b, static_cast<float>(std::clamp(alpha, 0.0, 1.0))};
}

StrokeCap cap_of(sv::LineCap cap) {
    return cap == sv::LineCap::round ? StrokeCap::round : cap == sv::LineCap::square ? StrokeCap::square : StrokeCap::butt;
}
// SVG 2's miter-clip and arcs, where a renderer has neither, fall back to miter (as usvg's do).
StrokeJoin join_of(sv::LineJoin join) {
    return join == sv::LineJoin::round ? StrokeJoin::round : join == sv::LineJoin::bevel ? StrokeJoin::bevel : StrokeJoin::miter;
}

// A gradient as drawn in its element's user space: the server's space (its transform, and the element's box for
// objectBoundingBox units) folded into its points. A linear gradient stays one under any affine map; a radial one
// only under a similarity (a stretched one is an ellipse, which mrender's radial gradient is not).
std::expected<PartGradient, std::string> gradient_of(const sv::Document& document, const sv::Painted& painted, std::size_t element, double opacity) {
    const sv::Gradient& server = painted.gradient;
    geom::AffineD space = server.transform;
    if (server.units == sv::Units::object_bounding_box) {
        const auto box = document.bounding_box(element);
        if (!box) return std::unexpected("its element has no box for objectBoundingBox units");
        space = geom::AffineD{box->width, 0, 0, box->height, box->x, box->y} * space;
    }
    if (document.style(server.element).color_interpolation == sv::Style::Interpolation::linear_rgb)
        return std::unexpected("a gradient mixed in linear RGB (color-interpolation)");
    if (space.a * space.d - space.b * space.c == 0) return std::unexpected("a gradient whose transform cannot be inverted");
    PartGradient out;
    const auto spread = server.spread == sv::Gradient::Spread::reflect  ? mrender::Spread::reflect
                        : server.spread == sv::Gradient::Spread::repeat ? mrender::Spread::repeat
                                                                        : mrender::Spread::pad;
    if (!server.radial) {
        const double across = server.x2 - server.x1, down = server.y2 - server.y1, square = across * across + down * down;
        // t(p) = n · (space⁻¹ p − p1) with n = (p2 − p1) / |p2 − p1|²: an affine function of p, w · p + w0.
        const double determinant = space.a * space.d - space.b * space.c;
        if (!(square > 0) || determinant == 0) return std::unexpected("a linear gradient of no length");
        const double nx = across / square, ny = down / square;
        // w = L⁻ᵀ n for space = [L | o]; L⁻¹ = [d −c; −b a] / det, so L⁻ᵀ n = (d·nx − b·ny, −c·nx + a·ny) / det.
        const double wx = (space.d * nx - space.b * ny) / determinant, wy = (-space.c * nx + space.a * ny) / determinant;
        const double w0 = -(wx * space.e + wy * space.f) - (nx * server.x1 + ny * server.y1);
        const double length = wx * wx + wy * wy;
        if (!(length > 0)) return std::unexpected("a linear gradient of no length");
        const double sx = -w0 * wx / length, sy = -w0 * wy / length;
        out.gradient = {.kind = mrender::GradientKind::linear,
                        .start = {static_cast<float>(sx), static_cast<float>(sy)},
                        .end = {static_cast<float>(sx + wx / length), static_cast<float>(sy + wy / length)},
                        .spread = spread};
    } else {
        if (server.fr > 0) return std::unexpected("a radial gradient with a focal radius (fr)");
        const double first = space.a * space.a + space.b * space.b, second = space.c * space.c + space.d * space.d;
        const double skew = space.a * space.c + space.b * space.d;
        if (std::abs(first - second) > 1e-9 * std::max(first, second) || std::abs(skew) > 1e-9 * std::max(first, second))
            return std::unexpected("a radial gradient stretched into an ellipse (by objectBoundingBox units on a box that is not square, "
                                   "or by its transform)");
        const auto at = [&](double x, double y) {
            return mrender::Point{static_cast<float>(space.a * x + space.c * y + space.e), static_cast<float>(space.b * x + space.d * y + space.f)};
        };
        out.gradient = {.kind = mrender::GradientKind::radial,
                        .start = at(server.cx, server.cy),
                        .end = at(server.fx, server.fy),
                        .radius = static_cast<float>(server.r * std::sqrt(first)),
                        .spread = spread};
    }
    for (const sv::Stop& stop : server.stops) {
        out.stops.push_back({static_cast<float>(std::clamp(stop.offset, 0.0, 1.0)),
                             mrender::Color{stop.color.r, stop.color.g, stop.color.b, static_cast<float>(std::clamp(stop.opacity * opacity, 0.0, 1.0))}});
    }
    return out;
}

// A nested viewport that clips what it holds (overflow: hidden): a rectangle in the space its svg element is placed in.
struct Viewport {
    geom::AffineD around;  // that space's to the root viewport's
    struct {
        double x = 0, y = 0, width = 0, height = 0;
    } sheet;
    [[nodiscard]] std::array<Vec2, 4> corners(const geom::AffineD& to) const {
        const auto at = [&](double x, double y) { return Vec2{to.a * x + to.c * y + to.e, to.b * x + to.d * y + to.f}; };
        return {at(sheet.x, sheet.y), at(sheet.x + sheet.width, sheet.y), at(sheet.x + sheet.width, sheet.y + sheet.height), at(sheet.x, sheet.y + sheet.height)};
    }
    // Whether a box of the root viewport lies in it (a turned one: in its own box).
    [[nodiscard]] bool holds(const geom::Rect& box) const {
        double left = std::numeric_limits<double>::infinity(), right = -left, upper = left, lower = -left;
        for (const auto& corner : corners(around)) {
            left = std::min(left, corner.x), right = std::max(right, corner.x);
            upper = std::min(upper, corner.y), lower = std::max(lower, corner.y);
        }
        constexpr double slack = 1e-3;
        return box.left() >= left - slack && box.right() <= right + slack && box.top() >= upper - slack && box.bottom() <= lower + slack;
    }
};

std::vector<Contour> contours_of(const ImportedPath& path) {
    std::vector<Contour> out;
    for (const ImportedContour& contour : path.contours) out.push_back(contour.geometry);
    return out;
}

// What of a filled outline a viewport shows, in the outline's own space (`space`: that one to the root viewport's).
std::expected<std::vector<Contour>, std::string> cut_to(const std::vector<Contour>& outline, const Viewport& viewport, const geom::AffineD& space, geom::FillRule rule) {
    const auto back = space.inverse();
    if (!back) return std::unexpected("a transform that flattens it");
    const auto at = [](Vec2 place) { return geom::Vec2d{place.x, place.y}; };
    geom::Region drawn{{}, {"outline"}}, sheet{{{}}, {"viewport"}};
    for (const Contour& contour : outline) {
        const auto shape = contour.view();
        if (!shape) continue;
        geom::Contour& one = drawn.contours.emplace_back(at(shape->start));
        const auto add = [&](geom::Edge edge) {
            const auto from = one.edges.empty() ? one.from : one.edges.back().to;
            const bool bent = (edge.kind != geom::Edge::Kind::line && !(edge.first == from)) || (edge.kind == geom::Edge::Kind::cubic && !(edge.second == from));
            if (bent || !(edge.to == from)) one.edges.push_back(edge);
        };
        for (const ShapeSegment& segment : shape->segments) {
            if (segment.verb == ShapeVerb::line) add({.kind = geom::Edge::Kind::line, .to = at(segment.end)});
            else if (segment.verb == ShapeVerb::quadratic) add({.kind = geom::Edge::Kind::quadratic, .to = at(segment.end), .first = at(segment.control1)});
            else add({.kind = geom::Edge::Kind::cubic, .to = at(segment.end), .first = at(segment.control1), .second = at(segment.control2)});
        }
        add({.kind = geom::Edge::Kind::line, .to = one.from});
        if (one.edges.empty()) drawn.contours.pop_back();
    }
    const auto corners = viewport.corners(*back * viewport.around);
    sheet.contours[0].from = at(corners[0]);
    for (const std::size_t next : {1, 2, 3, 0}) sheet.contours[0].edges.push_back({.kind = geom::Edge::Kind::line, .to = at(corners[next])});
    const auto shown = geom::region_of(drawn, rule).and_then([&](const geom::Region& filled) { return geom::combine(filled, sheet, geom::Combine::intersect); });
    if (!shown) return std::unexpected(shown.error());
    if (shown->contours.empty()) return std::vector<Contour>{};
    const auto taken = import_path(geom::path_of(*shown).view());
    if (!taken) return std::unexpected("its cut outline is more than a part holds");
    return contours_of(*taken);
}

struct Mapper {
    const sv::Document& document;
    const Options& options;
    Imported out;
    std::set<std::string, std::less<>> taken;

    void refuse(std::size_t element, std::string what, std::string instead, bool left_out) {
        out.refused.push_back({element, document.elements[element].where, std::move(what), std::move(instead), left_out});
    }
    std::string name_of(std::size_t element) const {
        const sv::Element& written = document.elements[element];
        return written.id.empty() ? std::format("{}.{}", written.name, element) : written.id;
    }
    std::string unique(std::string id) {
        if (id.size() > 120) id.resize(120);
        std::string candidate = id;
        for (int again = 2; taken.contains(candidate); ++again) candidate = std::format("{}#{}", id, again);
        taken.insert(candidate);
        return candidate;
    }
};

}  // namespace

std::string Refusal::text(std::string_view file) const {
    return std::format("{}:{}:{}: {}{} ({})", file, where.line, where.column, what, left_out ? ", left out" : ", drawn without it", instead);
}

mrender::Paint PartGradient::paint() const {
    mrender::Paint out;
    out.kind = mrender::Paint::Kind::gradient;
    out.gradient = gradient;
    out.gradient.stops = stops;
    return out;
}

Imported to_object(const sv::Document& document, const Options& options) {
    Mapper mapper{document, options, {}, {}};
    Imported& out = mapper.out;
    out.width = document.width, out.height = document.height;
    out.parts.assign(document.elements.size(), std::string());
    if (document.elements.empty()) return out;
    const std::vector<sv::Drawn> tree = document.drawn();
    const std::size_t count = tree.size();
    // What each node paints: a shape's fill and stroke as drawn, and how many painting things each container holds
    // (an opacity laid on one of them is exact; over several that overlap it is not).
    std::vector<sv::Painted> fills(count), strokes(count);
    std::vector<std::size_t> painting(count, 0);
    std::vector<geom::AffineD> space(count);
    for (std::size_t node = 0; node < count; ++node) {
        const sv::Drawn& drawn = tree[node];
        space[node] = drawn.parent == sv::none ? drawn.local : space[drawn.parent] * drawn.local;
        const sv::Kind kind = document.elements[drawn.element].kind;
        if (is_shape(kind)) {
            fills[node] = document.painted(drawn.style.fill, drawn.style.fill_opacity, drawn.element);
            if (drawn.style.stroke_width > 0) strokes[node] = document.painted(drawn.style.stroke, drawn.style.stroke_opacity, drawn.element);
            painting[node] = (fills[node].kind != sv::Painted::Kind::none) + (strokes[node].kind != sv::Painted::Kind::none);
        } else if (kind == sv::Kind::text && options.set_text) {
            painting[node] = 2;  // glyphs may overlap
        }
    }
    for (std::size_t node = count; node-- > 1;)
        if (tree[node].parent != sv::none) painting[tree[node].parent] += painting[node];
    // Each shape's box in the root viewport, stroke included, for a nested viewport's clip.
    std::vector<std::optional<geom::Rect>> boxes(count);
    for (std::size_t node = 0; node < count; ++node) {
        if (!painting[node] || !is_shape(document.elements[tree[node].element].kind)) continue;
        auto box = document.bounding_box(tree[node].element, space[node]);
        if (box && strokes[node].kind != sv::Painted::Kind::none) {
            const auto& at = space[node];
            const float reach = static_cast<float>(tree[node].style.stroke_width * std::max(1.0, tree[node].style.stroke_miterlimit) *
                                                   std::sqrt(std::abs(at.a * at.d - at.b * at.c)));
            box = geom::Rect::ltrb(box->left() - reach, box->top() - reach, box->right() + reach, box->bottom() + reach);
        }
        boxes[node] = box;
    }
    for (std::size_t node = count; node-- > 1;) {
        const std::size_t parent = tree[node].parent;
        if (parent == sv::none || !boxes[node]) continue;
        auto& held = boxes[parent];
        held = held ? geom::Rect::ltrb(std::min(held->left(), boxes[node]->left()), std::min(held->top(), boxes[node]->top()),
                                       std::max(held->right(), boxes[node]->right()), std::max(held->bottom(), boxes[node]->bottom()))
                    : boxes[node];
    }

    std::vector<double> faded(count, 1);   // the opacity laid on what a node paints
    std::vector<std::string> ids(count);
    std::vector<bool> kept(count, false);
    std::vector<std::vector<Viewport>> cut_by(count);  // the nested viewports that cut something a node holds, outermost first
    for (std::size_t node = 0; node < count; ++node) {
        const sv::Drawn& drawn = tree[node];
        const std::size_t element = drawn.element;
        const sv::Element& written = document.elements[element];
        const sv::Style& style = drawn.style;
        const bool top = drawn.parent == sv::none;
        if (!top && !kept[drawn.parent]) continue;  // under a part that was left out
        // Its id: its element's own, else its kind and index; in an instance, under the <use>'s part.
        std::string id = drawn.instance == sv::none ? mapper.name_of(element) : std::format("{}/{}", ids[drawn.instance], mapper.name_of(element));
        if (drawn.instance == sv::none && !written.id.empty() && document.find(written.id) != element) id = std::format("{}.{}", written.name, element);
        id = mapper.unique(std::move(id));
        ids[node] = id;
        double opacity = (top ? 1.0 : faded[drawn.parent]);
        if (style.opacity < 1) {
            if (painting[node] > 1 && !is_shape(written.kind))
                mapper.refuse(element, std::format("opacity {} on a group over {} drawn things that may overlap", style.opacity, painting[node]),
                              "set the opacity on each shape inside (fill-opacity and stroke-opacity), or keep the group opaque", false);
            else if (painting[node] > 1)
                mapper.refuse(element, std::format("opacity {} over a fill and its stroke, which overlap", style.opacity),
                              "write it as fill-opacity and stroke-opacity", false);
            else
                opacity *= style.opacity;
        }
        faded[node] = opacity;
        if (!top) cut_by[node] = cut_by[drawn.parent];
        for (const auto& [effect, name] : {std::pair{&style.clip_path, "clip-path"}, std::pair{&style.mask, "mask"}, std::pair{&style.filter, "filter"}})
            if (!effect->empty())
                mapper.refuse(element, std::format("{} {}", name, *effect), "hanim's parts are not clipped, masked or filtered: draw the shapes as they show", false);
        // A nested viewport clips what it holds (overflow: hidden): nothing to clip when everything is inside it.
        if (!top && style.overflow == sv::Style::Overflow::hidden && (written.kind == sv::Kind::svg || written.kind == sv::Kind::symbol) && boxes[node]) {
            // A symbol's or a used svg's viewport is its <use>'s placement; a nested svg's its own.
            const std::size_t above = tree[drawn.parent].element;
            const bool symbol = document.elements[above].kind == sv::Kind::use;
            const std::size_t holder = symbol ? above : element;
            const auto size = [&](std::string_view name, char axis) {
                if (document.elements[holder].attribute(name)) return document.length_of(holder, name, axis);
                if (written.attribute(name)) return document.length_of(element, name, axis);
                return document.user_units({100, sv::Length::Unit::percent}, holder, axis);
            };
            const double x = document.length_of(holder, "x", 'x') + (symbol ? document.length_of(element, "x", 'x') : 0);
            const double y = document.length_of(holder, "y", 'y') + (symbol ? document.length_of(element, "y", 'y') : 0);
            const Viewport viewport{space[drawn.parent] * written.transform, {x, y, size("width", 'x'), size("height", 'y')}};
            if (!viewport.holds(*boxes[node])) cut_by[node].push_back(viewport);
        }

        std::vector<PartDescription> added;  // what its stroke draws in parts of its own, over it
        PartDescription part{.id = id, .parent = top ? std::string() : ids[drawn.parent]};
        const auto local = Transform2D::from_matrix(matrix_of(drawn.local));
        if (!local) {
            mapper.refuse(element, "a transform that flattens it", "remove the transform", true);
            continue;
        }
        part.local = *local;
        if (written.kind == sv::Kind::image) {
            mapper.refuse(element, "an <image>", "hanim's parts are paths: trace the picture, or lay it under the drawing", true);
            continue;
        }
        if (written.kind == sv::Kind::text) {
            if (!options.set_text) {
                mapper.refuse(element, "a <text>, which needs its glyphs set",
                              "give Options::set_text (hanim.studio sets text with mlibs.text), or convert the text to paths", true);
                continue;
            }
            auto glyphs = options.set_text(document, element);
            if (!glyphs) {
                mapper.refuse(element, std::format("a <text> its setter refused: {}", glyphs.error()), "convert the text to paths", true);
                continue;
            }
            const sv::Painted fill = document.painted(style.fill, style.fill_opacity, element);
            if (fill.kind != sv::Painted::Kind::color && fill.kind != sv::Painted::Kind::none)
                mapper.refuse(element, "a text filled with a gradient or pattern", "fill it with a colour", false);
            out.object.parts.push_back(std::move(part));
            kept[node] = true;
            if (out.parts[element].empty()) out.parts[element] = id;
            for (std::size_t index = 0; index < glyphs->size(); ++index) {
                const auto imported = import_path((*glyphs)[index].view());
                if (!imported || imported->contours.empty()) continue;  // a space
                PartDescription glyph{.id = mapper.unique(std::format("{}.{}", id, index)), .parent = id};
                for (const auto& contour : imported->contours)
                    if (usable(contour.geometry, false, StrokeCap::butt) == Usable::taken) glyph.contours.push_back(contour.geometry);
                glyph.fill = fill.kind == sv::Painted::Kind::color ? std::optional<Rgba>(rgba_of(fill.color, fill.opacity * opacity)) : std::nullopt;
                glyph.fill_rule = style.fill_rule;
                if (!glyph.fill) glyph.contours.clear();
                out.object.parts.push_back(std::move(glyph));
            }
            continue;
        }
        if (is_shape(written.kind)) {
            if (has_markers(written.kind) && (!style.marker_start.empty() || !style.marker_mid.empty() || !style.marker_end.empty()))
                mapper.refuse(element, "markers", "draw each marker as a shape of its own", false);
            std::optional<ImportedPath> imported;
            if (const auto outline = document.outline(element))
                if (auto taken = import_path(outline->view())) imported = std::move(*taken);
            if (!imported) {
                mapper.refuse(element, "an outline hanim cannot take", "simplify the path", true);
                continue;
            }
            part.fill_rule = style.fill_rule;
            // A viewport it reaches out of cuts it: what it fills, exactly; a stroke, no.
            std::vector<Contour> inside;
            bool                 cut = false;
            if (boxes[node])
                for (const Viewport& viewport : cut_by[node]) {
                    if (viewport.holds(*boxes[node])) continue;
                    if (strokes[node].kind != sv::Painted::Kind::none) {
                        mapper.refuse(element, "a stroke its viewport cuts (overflow: hidden)", "move the shape into the viewport, or set overflow: visible", false);
                        continue;
                    }
                    const auto held = cut_to(cut ? inside : contours_of(*imported), viewport, space[node], style.fill_rule);
                    if (!held) {
                        mapper.refuse(element, std::format("its viewport's clip (overflow: hidden): {}", held.error()), "move the shape into the viewport, or set overflow: visible", false);
                        continue;
                    }
                    inside = std::move(*held), cut = true;
                }
            const sv::Painted& fill = fills[node];
            if (fill.kind == sv::Painted::Kind::color) {
                part.fill = rgba_of(fill.color, fill.opacity * opacity);
            } else if (fill.kind == sv::Painted::Kind::linear || fill.kind == sv::Painted::Kind::radial) {
                auto gradient = gradient_of(document, fill, element, fill.opacity * opacity);
                if (gradient) {
                    gradient->part = id;
                    // The part's own fill under the binding: its first stop's colour.
                    const auto& first = gradient->stops.front().color;
                    part.fill = Rgba{first.r, first.g, first.b, first.a};
                    out.gradients.push_back(std::move(*gradient));
                } else {
                    mapper.refuse(element, std::format("its fill: {}", gradient.error()), "use a linear gradient, or a radial one in user space", false);
                }
            } else if (fill.kind == sv::Painted::Kind::pattern) {
                mapper.refuse(element, "a fill by a pattern", "fill it with a colour or a gradient", false);
            }
            const sv::Painted& stroke = strokes[node];
            std::optional<PartGradient> along;  // the stroke's gradient
            if (stroke.kind == sv::Painted::Kind::linear || stroke.kind == sv::Painted::Kind::radial) {
                if (auto gradient = gradient_of(document, stroke, element, stroke.opacity * opacity)) along = std::move(*gradient), along->stroke = true;
                else mapper.refuse(element, std::format("its stroke: {}", gradient.error()), "use a linear gradient, or a radial one in user space", false);
            } else if (stroke.kind == sv::Painted::Kind::pattern) {
                mapper.refuse(element, "a stroke by a pattern", "stroke it with a colour or a gradient", false);
            }
            if (stroke.kind == sv::Painted::Kind::color || along) {
                const auto first = along ? along->stops.front().color : mrender::Color{};
                part.stroke = PartStroke{.color = along ? Rgba{first.r, first.g, first.b, first.a} : rgba_of(stroke.color, stroke.opacity * opacity),
                                         .width = style.stroke_width,
                                         .cap = cap_of(style.stroke_linecap),
                                         .join = join_of(style.stroke_linejoin),
                                         .miter_limit = std::max(1.0, style.stroke_miterlimit)};
                if (style.stroke_linejoin == sv::LineJoin::miter_clip || style.stroke_linejoin == sv::LineJoin::arcs)
                    mapper.refuse(element, "a miter-clip or arcs join, drawn as a miter", "join with miter, round or bevel", false);
            }
            if (part.stroke) {
                Stroked drawn_line = stroked(*imported, document.dashes(element), *part.stroke);
                if (!drawn_line.kept) {
                    mapper.refuse(element, std::format("a stroke of more than {} dashes", most_dashes), "lengthen the dashes, or draw the stroke whole", false);
                    drawn_line = stroked(*imported, {}, *part.stroke);
                }
                const PartStroke stroke_of = *part.stroke;
                // The stroke's gradient goes with it, wherever the stroke is: over a stroke, or a fill where its caps are filled.
                const auto inked = [&](const std::string& on, bool stroke) {
                    if (!along) return;
                    out.gradients.push_back(*along);
                    out.gradients.back().part = on, out.gradients.back().stroke = stroke;
                };
                const auto beside = [&](std::string_view suffix, std::vector<Contour> contours, std::optional<Rgba> filled, std::optional<PartStroke> line) {
                    if (contours.empty()) return;
                    added.push_back({.id = mapper.unique(std::format("{}.{}", id, suffix)), .parent = id, .contours = std::move(contours), .fill = filled, .stroke = line});
                    inked(added.back().id, line.has_value());
                };
                // The part's own contours are the outline when it is filled or its stroke is whole; dashes over a fill
                // are a part of their own, as the dots and the flat subpaths are.
                if (!drawn_line.cut || !part.fill) {
                    part.contours = std::move(drawn_line.lines);
                    if (!part.contours.empty()) inked(id, true);
                } else {
                    part.stroke.reset();
                    beside("dashes", std::move(drawn_line.lines), std::nullopt, stroke_of);
                }
                PartStroke ends = stroke_of;
                ends.cap = stroke_of.join == StrokeJoin::round ? StrokeCap::round : StrokeCap::butt;
                beside("flat", std::move(drawn_line.flats), std::nullopt, ends);
                beside("dots", std::move(drawn_line.dots), stroke_of.color, std::nullopt);
            }
            if (part.fill && !part.stroke) {
                part.contours = cut ? std::move(inside) : contours_of(*imported);
                std::erase_if(part.contours, [](const Contour& contour) { return usable(contour, false, StrokeCap::butt) != Usable::taken; });
            }
            if (part.contours.empty()) part.fill.reset(), part.stroke.reset();
        }
        out.object.parts.push_back(std::move(part));
        if (top && document.style(0).background.a > 0) {
            // The root's background-color: the root viewport's own rectangle, under everything it holds.
            const auto& colour = document.style(0).background;
            const auto  back = Transform2D::from_matrix(matrix_of(drawn.local.inverse().value_or(geom::AffineD{})));
            const std::array sides{ShapeSegment::line({out.width, 0}), ShapeSegment::line({out.width, out.height}), ShapeSegment::line({0, out.height})};
            if (back)
                if (auto sheet = Contour::copy({{0, 0}, sides, true}))
                    out.object.parts.push_back({.id = mapper.unique(std::format("{}.background", id)), .parent = id, .local = *back, .contours = {std::move(*sheet)}, .fill = rgba_of(colour, colour.a)});
        }
        for (PartDescription& one : added) out.object.parts.push_back(std::move(one));
        kept[node] = true;
        if (out.parts[element].empty()) out.parts[element] = id;
    }
    return out;
}

std::expected<void, std::string> draw(const Imported& imported, mrender::DisplayList& list) {
    if (imported.object.parts.empty()) return {};
    auto registry = ObjectRegistry::make();
    if (!registry) return std::unexpected(std::string(describe(registry.error()).text));
    const auto made = registry->create(imported.object);
    if (!made) return std::unexpected(std::format("the object: {}", describe(made.error()).text));
    const auto snapshot = registry->capture(*made);
    if (!snapshot) return std::unexpected(std::format("the object: {}", describe(snapshot.error()).text));
    const auto plan = PreparedObjectAnimation::prepare(*snapshot, *snapshot);
    if (!plan) return std::unexpected(plan.error().text());
    const auto needs = plan->requirements();
    std::vector<FramePart> parts(needs.parts);
    std::vector<ShapeCubic> cubics(needs.cubics);
    std::vector<double> values(needs.values);
    const auto frame = plan->sample(1, {parts, cubics, values});
    if (!frame) return std::unexpected(frame.error().text());
    std::vector<vector_render::MaterialBinding> materials;
    for (const PartGradient& gradient : imported.gradients) materials.push_back({gradient.part, gradient.paint(), gradient.paint(), gradient.stroke});
    const auto bound = vector_render::PreparedVector::bind(*plan, {}, materials);
    if (!bound) return std::unexpected(bound.error().text());
    const auto buffers = bound->requirements();
    std::vector<geom::Affine> world(buffers.world_transforms);
    std::vector<float> parameters(buffers.backend_parameters);
    std::vector<geom::Rect> layers(buffers.effect_layers);
    mrender::DisplayList recording;
    if (const auto recorded = bound->record(*frame, {}, list, {&recording, world, parameters, layers}); !recorded) return std::unexpected(recorded.error().text());
    return {};
}

}  // namespace hanim::svg
