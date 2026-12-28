module hanim.math;

import std;
import mlibs.geom;
import mlibs.math;

namespace hanim::math {

namespace det = mlibs::math::det;

namespace {

constexpr std::size_t most_marks = 4096;      // ticks, lines or arrows along one axis
constexpr std::size_t most_segments = 4000;   // a contour's segments (hanim.object's budget is 4096)

MathFailure failure(MathError code, std::string where = {}) { return {.code = code, .where = std::move(where)}; }

bool finite(Vec2 point) noexcept { return std::isfinite(point.x) && std::isfinite(point.y); }
bool valid(const Range& range) noexcept {
    return std::isfinite(range.from) && std::isfinite(range.to) && std::isfinite(range.step) && range.from < range.to && range.step > 0;
}
bool valid(const Plane& plane) noexcept {
    return valid(plane.x) && valid(plane.y) && finite(plane.corner) && finite(plane.size) && plane.size.x > 0 && plane.size.y > 0;
}
bool valid(const Stroke& stroke) noexcept { return std::isfinite(stroke.width) && stroke.width > 0; }

// The multiples of `range.step` within it (from 0 out, so 0 is a mark whenever the range holds it).
std::expected<std::vector<double>, MathFailure> marks(const Range& range, std::string_view axis) {
    const double first = std::ceil(range.from / range.step - 1e-9), last = std::floor(range.to / range.step + 1e-9);
    if (!(last - first < static_cast<double>(most_marks))) return std::unexpected(failure(MathError::too_many_ticks, std::string(axis)));
    std::vector<double> out;
    for (double index = first; index <= last; index += 1) out.push_back(index * range.step);
    return out;
}

std::expected<Contour, MathFailure> line(Vec2 from, Vec2 to) {
    auto made = Contour::copy({from, std::vector<ShapeSegment>{ShapeSegment::line(to)}, false});
    if (!made) return std::unexpected(failure(MathError::not_finite));
    return *made;
}
// A tip at `point` facing `toward` (a unit direction), `length` long and half as wide, closed.
std::expected<Contour, MathFailure> tip(Vec2 point, Vec2 toward, double length) {
    const Vec2 back{point.x - toward.x * length, point.y - toward.y * length};
    const Vec2 side{-toward.y * length * 0.4, toward.x * length * 0.4};
    auto made = Contour::copy({point, std::vector<ShapeSegment>{ShapeSegment::line({back.x + side.x, back.y + side.y}),
                                                                ShapeSegment::line({back.x - side.x, back.y - side.y})},
                               true});
    if (!made) return std::unexpected(failure(MathError::not_finite));
    return *made;
}

PartDescription part(std::string id, std::string parent, const Stroke& stroke) {
    PartDescription out;
    out.id = std::move(id), out.parent = std::move(parent);
    out.stroke = PartStroke{stroke.colour, stroke.width};
    return out;
}
PartDescription filled(std::string id, std::string parent, Rgba colour) {
    PartDescription out;
    out.id = std::move(id), out.parent = std::move(parent), out.fill = colour;
    return out;
}

// Polylines of a sampled curve as open contours, a piece each (split where a piece is longer than a contour holds).
std::expected<std::vector<Contour>, MathFailure> polylines(const mlibs::geom::SampledCurve& sampled) {
    std::vector<Contour> out;
    for (std::size_t piece = 0; piece < sampled.pieces.size(); ++piece) {
        const std::size_t first = sampled.pieces[piece];
        const std::size_t end = piece + 1 < sampled.pieces.size() ? sampled.pieces[piece + 1] : sampled.points.size();
        for (std::size_t start = first; start + 1 < end; start += most_segments) {
            const std::size_t stop = std::min(end, start + most_segments + 1);
            std::vector<ShapeSegment> segments;
            for (std::size_t index = start + 1; index < stop; ++index) segments.push_back(ShapeSegment::line({sampled.points[index].x, sampled.points[index].y}));
            auto made = Contour::copy({{sampled.points[start].x, sampled.points[start].y}, std::move(segments), false}, most_segments + 1);
            if (!made) return std::unexpected(failure(MathError::not_finite));
            out.push_back(std::move(*made));
        }
    }
    return out;
}

// The axes' parts under `root`: where the plane holds 0 the axis is there, else along the nearer edge.
std::expected<void, MathFailure> add_axes(const Plane& plane, const AxesOptions& options, const std::string& root, ObjectDescription& out) {
    const double zero_x = std::clamp(0.0, plane.x.from, plane.x.to), zero_y = std::clamp(0.0, plane.y.from, plane.y.to);
    const Vec2 left = plane.to_stage({plane.x.from, zero_y}), right = plane.to_stage({plane.x.to, zero_y});
    const Vec2 bottom = plane.to_stage({zero_x, plane.y.from}), top = plane.to_stage({zero_x, plane.y.to});
    auto x_axis = part("axis.x", root, options.line), y_axis = part("axis.y", root, options.line);
    auto along_x = line(left, right), along_y = line(bottom, top);
    if (!along_x || !along_y) return std::unexpected(failure(MathError::not_finite));
    x_axis.contours.push_back(*along_x), y_axis.contours.push_back(*along_y);
    out.parts.push_back(std::move(x_axis)), out.parts.push_back(std::move(y_axis));
    if (options.tip > 0) {
        auto tip_x = filled("tip.x", root, options.line.colour), tip_y = filled("tip.y", root, options.line.colour);
        auto right_tip = tip({right.x + options.tip, right.y}, {1, 0}, options.tip), top_tip = tip({top.x, top.y - options.tip}, {0, -1}, options.tip);
        if (!right_tip || !top_tip) return std::unexpected(failure(MathError::not_finite));
        tip_x.contours.push_back(*right_tip), tip_y.contours.push_back(*top_tip);
        out.parts.push_back(std::move(tip_x)), out.parts.push_back(std::move(tip_y));
    }
    if (!options.ticks) return {};
    const auto xs = marks(plane.x, "x"), ys = marks(plane.y, "y");
    if (!xs) return std::unexpected(xs.error());
    if (!ys) return std::unexpected(ys.error());
    auto ticks_x = part("ticks.x", root, options.line), ticks_y = part("ticks.y", root, options.line);
    const double half = options.tick * 0.5;
    for (const double x : *xs) {
        if (x == zero_x && zero_y == 0.0 && x == 0.0) continue;  // the origin: the other axis is there
        const Vec2 at = plane.to_stage({x, zero_y});
        auto tick = line({at.x, at.y - half}, {at.x, at.y + half});
        if (!tick) return std::unexpected(tick.error());
        ticks_x.contours.push_back(*tick);
    }
    for (const double y : *ys) {
        if (y == zero_y && zero_x == 0.0 && y == 0.0) continue;
        const Vec2 at = plane.to_stage({zero_x, y});
        auto tick = line({at.x - half, at.y}, {at.x + half, at.y});
        if (!tick) return std::unexpected(tick.error());
        ticks_y.contours.push_back(*tick);
    }
    out.parts.push_back(std::move(ticks_x)), out.parts.push_back(std::move(ticks_y));
    return {};
}

// A curve in the stage's units: outside the plane's box (by half a pixel) or not finite, a break.
std::function<Vec2(double)> on_stage(const Plane& plane, std::function<Vec2(double)> curve) {
    return [plane, curve = std::move(curve)](double parameter) {
        const Vec2 number = curve(parameter);
        constexpr double nothing = std::numeric_limits<double>::quiet_NaN();
        if (!finite(number)) return Vec2{nothing, nothing};
        const Vec2 stage = plane.to_stage(number);
        const bool inside = stage.x >= plane.corner.x - 0.5 && stage.x <= plane.corner.x + plane.size.x + 0.5 &&
                            stage.y >= plane.corner.y - 0.5 && stage.y <= plane.corner.y + plane.size.y + 0.5;
        return inside ? stage : Vec2{nothing, nothing};
    };
}

std::expected<ObjectDescription, MathFailure> sampled_curve(const Plane& plane, std::function<Vec2(double)> curve, double from, double to,
                                                            const CurveOptions& options, std::string root, std::string name) {
    if (!valid(plane) || !valid(options.curve) || !std::isfinite(options.tolerance) || !(options.tolerance > 0))
        return std::unexpected(failure(MathError::not_finite, root));
    if (!std::isfinite(from) || !std::isfinite(to) || !(from < to)) return std::unexpected(failure(MathError::empty_range, root));
    const auto stage = on_stage(plane, std::move(curve));
    const auto sampled = mlibs::geom::sample_curve(from, to, stage, {.tolerance = options.tolerance, .most_points = options.most_points});
    if (!sampled.within) return std::unexpected(failure(MathError::budget, root));
    auto contours = polylines(sampled);
    if (!contours) return std::unexpected(contours.error());
    ObjectDescription out;
    out.parts.push_back(PartDescription{.id = root});
    auto drawn = part(std::move(name), root, options.curve);
    drawn.contours = std::move(*contours);
    out.parts.push_back(std::move(drawn));
    return out;
}

}  // namespace

Vec2 Plane::to_stage(Vec2 number) const noexcept {
    return {corner.x + (number.x - x.from) / (x.to - x.from) * size.x, corner.y + (y.to - number.y) / (y.to - y.from) * size.y};
}
Vec2 Plane::to_number(Vec2 stage) const noexcept {
    return {x.from + (stage.x - corner.x) / size.x * (x.to - x.from), y.to - (stage.y - corner.y) / size.y * (y.to - y.from)};
}
Vec2 Plane::unit() const noexcept { return {size.x / (x.to - x.from), size.y / (y.to - y.from)}; }

std::expected<ObjectDescription, MathFailure> axes(const Plane& plane, AxesOptions options) {
    if (!valid(plane)) return std::unexpected(failure(valid(plane.x) && valid(plane.y) ? MathError::not_finite : MathError::empty_range, "axes"));
    if (!valid(options.line) || !std::isfinite(options.tick) || !std::isfinite(options.tip) || options.tip < 0)
        return std::unexpected(failure(MathError::not_finite, "axes"));
    ObjectDescription out;
    out.parts.push_back(PartDescription{.id = "axes"});
    if (auto added = add_axes(plane, options, "axes", out); !added) return std::unexpected(added.error());
    return out;
}

std::expected<ObjectDescription, MathFailure> number_line(Range range, Vec2 start, double length, NumberLineOptions options) {
    if (!valid(range)) return std::unexpected(failure(MathError::empty_range, "number-line"));
    if (!finite(start) || !std::isfinite(length) || !(length > 0) || !valid(options.line) || !std::isfinite(options.tick) || !std::isfinite(options.tip) || options.tip < 0)
        return std::unexpected(failure(MathError::not_finite, "number-line"));
    const auto at = [&](double number) { return Vec2{start.x + (number - range.from) / (range.to - range.from) * length, start.y}; };
    ObjectDescription out;
    out.parts.push_back(PartDescription{.id = "number-line"});
    auto drawn = part("line", "number-line", options.line);
    auto along = line(start, {start.x + length, start.y});
    if (!along) return std::unexpected(along.error());
    drawn.contours.push_back(*along);
    out.parts.push_back(std::move(drawn));
    if (options.tip > 0) {
        auto head = filled("tip", "number-line", options.line.colour);
        auto made = tip({start.x + length + options.tip, start.y}, {1, 0}, options.tip);
        if (!made) return std::unexpected(made.error());
        head.contours.push_back(*made);
        out.parts.push_back(std::move(head));
    }
    const auto ticks = marks(range, "number-line");
    if (!ticks) return std::unexpected(ticks.error());
    auto major = part("ticks", "number-line", options.line);
    for (const double number : *ticks) {
        const Vec2 point = at(number);
        auto tick = line({point.x, point.y - options.tick * 0.5}, {point.x, point.y + options.tick * 0.5});
        if (!tick) return std::unexpected(tick.error());
        major.contours.push_back(*tick);
    }
    out.parts.push_back(std::move(major));
    if (options.minor > 0) {
        const Range fine{range.from, range.to, range.step / (options.minor + 1)};
        const auto minor_marks = marks(fine, "number-line");
        if (!minor_marks) return std::unexpected(minor_marks.error());
        auto minor = part("minor-ticks", "number-line", {options.line.colour, options.line.width * 0.5});
        for (const double number : *minor_marks) {
            const double ratio = number / range.step;
            if (std::abs(ratio - std::round(ratio)) < 1e-9) continue;  // a major tick is there
            const Vec2 point = at(number);
            auto tick = line({point.x, point.y - options.tick * 0.25}, {point.x, point.y + options.tick * 0.25});
            if (!tick) return std::unexpected(tick.error());
            minor.contours.push_back(*tick);
        }
        out.parts.push_back(std::move(minor));
    }
    return out;
}

std::expected<ObjectDescription, MathFailure> number_plane(const Plane& plane, PlaneOptions options) {
    if (!valid(plane)) return std::unexpected(failure(valid(plane.x) && valid(plane.y) ? MathError::not_finite : MathError::empty_range, "number-plane"));
    if (!valid(options.grid)) return std::unexpected(failure(MathError::not_finite, "number-plane"));
    ObjectDescription out;
    out.parts.push_back(PartDescription{.id = "number-plane"});
    // The fainter lines first (drawn under), then the grid, then the axes over both.
    // Lines across x at `along_x`'s marks (vertical), across y at `along_y`'s (horizontal), either none.
    const auto lines_of = [&](std::string id, std::optional<Range> along_x, std::optional<Range> along_y, const Stroke& stroke, bool skip_major)
        -> std::expected<PartDescription, MathFailure> {
        auto drawn = part(std::move(id), "number-plane", stroke);
        using Marks = std::expected<std::vector<double>, MathFailure>;
        const Marks xs = along_x ? marks(*along_x, "x") : Marks{}, ys = along_y ? marks(*along_y, "y") : Marks{};
        if (!xs) return std::unexpected(xs.error());
        if (!ys) return std::unexpected(ys.error());
        const auto major = [&](double number, double step) { const double ratio = number / step; return std::abs(ratio - std::round(ratio)) < 1e-9; };
        for (const double x : *xs) {
            if (skip_major && major(x, plane.x.step)) continue;
            auto made = line(plane.to_stage({x, plane.y.from}), plane.to_stage({x, plane.y.to}));
            if (!made) return std::unexpected(made.error());
            drawn.contours.push_back(*made);
        }
        for (const double y : *ys) {
            if (skip_major && major(y, plane.y.step)) continue;
            auto made = line(plane.to_stage({plane.x.from, y}), plane.to_stage({plane.x.to, y}));
            if (!made) return std::unexpected(made.error());
            drawn.contours.push_back(*made);
        }
        return drawn;
    };
    if (options.minor > 0) {
        const double split = static_cast<double>(options.minor + 1);
        const Stroke faint{{options.grid.colour.r, options.grid.colour.g, options.grid.colour.b, options.grid.colour.a * 0.4f}, options.grid.width * 0.5};
        auto minor = lines_of("grid.minor", Range{plane.x.from, plane.x.to, plane.x.step / split}, Range{plane.y.from, plane.y.to, plane.y.step / split}, faint, true);
        if (!minor) return std::unexpected(minor.error());
        out.parts.push_back(std::move(*minor));
    }
    // Lines across x (vertical) and across y (horizontal), each a part.
    auto vertical = lines_of("grid.x", plane.x, std::nullopt, options.grid, false);
    auto horizontal = lines_of("grid.y", std::nullopt, plane.y, options.grid, false);
    if (!vertical) return std::unexpected(vertical.error());
    if (!horizontal) return std::unexpected(horizontal.error());
    out.parts.push_back(std::move(*vertical)), out.parts.push_back(std::move(*horizontal));
    if (auto added = add_axes(plane, options.axes, "number-plane", out); !added) return std::unexpected(added.error());
    return out;
}

std::expected<ObjectDescription, MathFailure> function_graph(const Plane& plane, std::function<double(double)> function, CurveOptions options) {
    const Range domain = options.domain.value_or(plane.x);
    if (!valid(domain)) return std::unexpected(failure(MathError::empty_range, "function-graph"));
    return sampled_curve(plane, [function = std::move(function)](double x) { return Vec2{x, function(x)}; }, domain.from, domain.to, options,
                         "function-graph", "graph");
}

std::expected<ObjectDescription, MathFailure> parametric_curve(const Plane& plane, std::function<Vec2(double)> curve, double from, double to, CurveOptions options) {
    return sampled_curve(plane, std::move(curve), from, to, options, "parametric-curve", "curve");
}

std::expected<ObjectDescription, MathFailure> vector_field(const Plane& plane, std::function<Vec2(Vec2)> field, FieldOptions options) {
    if (!valid(plane)) return std::unexpected(failure(valid(plane.x) && valid(plane.y) ? MathError::not_finite : MathError::empty_range, "vector-field"));
    if (!std::isfinite(options.spacing) || !(options.spacing > 0) || !std::isfinite(options.longest) || !(options.longest > 0) ||
        !std::isfinite(options.width) || !(options.width > 0) || !std::isfinite(options.head) || options.head < 0)
        return std::unexpected(failure(MathError::not_finite, "vector-field"));
    const auto xs = marks({plane.x.from, plane.x.to, options.spacing}, "x"), ys = marks({plane.y.from, plane.y.to, options.spacing}, "y");
    if (!xs) return std::unexpected(xs.error());
    if (!ys) return std::unexpected(ys.error());
    if (xs->size() * ys->size() > most_marks) return std::unexpected(failure(MathError::too_many_ticks, "vector-field"));
    // The field everywhere first: the longest sets the scale.
    std::vector<Vec2> values;
    double strongest = 0;
    for (const double y : *ys)
        for (const double x : *xs) {
            const Vec2 value = field({x, y});
            values.push_back(value);
            if (finite(value)) strongest = std::max(strongest, std::sqrt(value.x * value.x + value.y * value.y));
        }
    ObjectDescription out;
    out.parts.push_back(PartDescription{.id = "vector-field"});
    if (!(strongest > 0)) return out;
    const double reach = options.longest * options.spacing;
    for (std::size_t row = 0; row < ys->size(); ++row)
        for (std::size_t column = 0; column < xs->size(); ++column) {
            const Vec2 value = values[row * xs->size() + column];
            const double size = std::sqrt(value.x * value.x + value.y * value.y);
            if (!finite(value) || !(size > 0)) continue;
            const double share = size / strongest;
            // The arrow in the plane's numbers, centred on its point, then on the stage.
            const Vec2 centre{(*xs)[column], (*ys)[row]};
            const Vec2 half{value.x / size * reach * share * 0.5, value.y / size * reach * share * 0.5};
            const Vec2 tail = plane.to_stage({centre.x - half.x, centre.y - half.y}), point = plane.to_stage({centre.x + half.x, centre.y + half.y});
            const Vec2 way{point.x - tail.x, point.y - tail.y};
            const double stage_length = std::sqrt(way.x * way.x + way.y * way.y);
            if (!(stage_length > 0)) continue;
            const Vec2 toward{way.x / stage_length, way.y / stage_length};
            const double head = std::min(options.head, stage_length * 0.5);
            const Rgba colour = lerp(options.weak, options.strong, share);
            PartDescription arrow;
            arrow.id = std::format("arrow.{}.{}", column, row), arrow.parent = "vector-field";
            arrow.stroke = PartStroke{colour, options.width}, arrow.fill = colour;
            auto shaft = line(tail, {point.x - toward.x * head, point.y - toward.y * head});
            auto tip_of = tip(point, toward, head);
            if (!shaft || !tip_of) return std::unexpected(failure(MathError::not_finite, arrow.id));
            arrow.contours.push_back(*shaft), arrow.contours.push_back(*tip_of);
            out.parts.push_back(std::move(arrow));
        }
    return out;
}

}  // namespace hanim::math

namespace hanim::math {

namespace {

// The functions an expression may name: each, and how it climbs where it is `value` at `at`. The same bits everywhere.
struct Named {
    std::string_view name;
    double (*of)(double at);
    double (*climb)(double at, double value);
};
double sinh_of(double at) noexcept { return std::abs(at) < 1e-3 ? at * (1 + at * at / 6) : (det::exp(at) - det::exp(-at)) / 2; }
double cosh_of(double at) noexcept { return (det::exp(at) + det::exp(-at)) / 2; }
double tanh_of(double at) noexcept { return std::abs(at) > 20 ? std::copysign(1.0, at) : sinh_of(at) / cosh_of(at); }
constexpr double ln10 = 2.30258509299404568402;
constexpr std::array<Named, 17> functions{{
    {"sin", det::sin, [](double at, double) { return det::cos(at); }},
    {"cos", det::cos, [](double at, double) { return -det::sin(at); }},
    {"tan", [](double at) { return det::sin(at) / det::cos(at); }, [](double, double value) { return 1 + value * value; }},
    {"asin", det::asin, [](double at, double) { return 1 / std::sqrt(1 - at * at); }},
    {"acos", det::acos, [](double at, double) { return -1 / std::sqrt(1 - at * at); }},
    {"atan", det::atan, [](double at, double) { return 1 / (1 + at * at); }},
    {"sinh", sinh_of, [](double at, double) { return cosh_of(at); }},
    {"cosh", cosh_of, [](double at, double) { return sinh_of(at); }},
    {"tanh", tanh_of, [](double, double value) { return 1 - value * value; }},
    {"exp", det::exp, [](double, double value) { return value; }},
    {"log", det::log, [](double at, double) { return 1 / at; }},
    {"ln", det::log, [](double at, double) { return 1 / at; }},
    {"sqrt", [](double at) { return std::sqrt(at); }, [](double, double value) { return value > 0 ? 0.5 / value : 0.0; }},
    {"abs", [](double at) { return std::abs(at); }, [](double at, double) { return at < 0 ? -1.0 : at > 0 ? 1.0 : 0.0; }},
    {"floor", [](double at) { return std::floor(at); }, [](double, double) { return 0.0; }},
    {"ceil", [](double at) { return std::ceil(at); }, [](double, double) { return 0.0; }},
    {"log10", [](double at) { return det::log(at) / ln10; }, [](double at, double) { return 1 / (at * ln10); }},
}};
// x to a power: a whole one by multiplying, of any x; another, of x not below 0.
double power(double base, double exponent) noexcept {
    if (std::floor(exponent) == exponent && std::abs(exponent) <= 64) {
        double out = 1, square = base;
        for (auto left = static_cast<unsigned>(std::abs(exponent)); left; left >>= 1, square *= square)
            if (left & 1) out *= square;
        return exponent < 0 ? 1 / out : out;
    }
    return base == 0 ? (exponent > 0 ? 0.0 : std::numeric_limits<double>::infinity()) : det::pow(base, exponent);
}

// An expression's tree: a node an operation on the ones before it.
struct Term {
    enum class Kind : std::uint8_t { number, x, z, t, add, subtract, multiply, divide, power, negate, call } kind = Kind::number;
    double value = 0;
    std::size_t left = 0, right = 0;
    const Named* function = nullptr;
};

class ExpressionReader {
public:
    ExpressionReader(std::string_view text, bool ground) : text_(text), ground_(ground) {}
    std::expected<std::vector<Term>, MathFailure> read() {
        const auto root = sum();
        if (!root) return std::unexpected(root.error());
        skip();
        if (at_ < text_.size()) return std::unexpected(fail("an operator or the end"));
        return std::move(terms_);
    }

private:
    using Made = std::expected<std::size_t, MathFailure>;
    MathFailure fail(std::string_view expected) const {
        return {.code = MathError::expression, .where = std::format("`{}` at character {}: {} expected", text_, at_, expected)};
    }
    void skip() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t')) ++at_;
    }
    std::size_t add(Term term) {
        terms_.push_back(term);
        return terms_.size() - 1;
    }
    Made sum() {
        auto left = product();
        if (!left) return left;
        while (true) {
            skip();
            if (at_ >= text_.size() || (text_[at_] != '+' && text_[at_] != '-')) return left;
            const bool plus = text_[at_++] == '+';
            auto right = product();
            if (!right) return right;
            left = add({plus ? Term::Kind::add : Term::Kind::subtract, 0, *left, *right});
        }
    }
    Made product() {
        auto left = signed_power();
        if (!left) return left;
        while (true) {
            skip();
            if (at_ >= text_.size()) return left;
            const char here = text_[at_];
            const bool times = here == '*', divided = here == '/';
            // A number, a name or a parenthesis right after: multiplied (2x, 3sin(x), (x+1)(x-1)).
            const bool implicit = here == '(' || std::isalpha(static_cast<unsigned char>(here));
            if (!times && !divided && !implicit) return left;
            if (!implicit) ++at_;
            auto right = signed_power();
            if (!right) return right;
            left = add({divided ? Term::Kind::divide : Term::Kind::multiply, 0, *left, *right});
        }
    }
    Made signed_power() {
        skip();
        if (at_ < text_.size() && (text_[at_] == '-' || text_[at_] == '+')) {
            const bool minus = text_[at_++] == '-';
            auto inner = signed_power();
            if (!inner || !minus) return inner;
            return add({Term::Kind::negate, 0, *inner, 0});
        }
        auto base = atom();
        if (!base) return base;
        skip();
        if (at_ < text_.size() && text_[at_] == '^') {
            ++at_;
            auto exponent = signed_power();
            if (!exponent) return exponent;
            return add({Term::Kind::power, 0, *base, *exponent});
        }
        return base;
    }
    Made atom() {
        skip();
        if (at_ >= text_.size()) return std::unexpected(fail("a number, x, a function or `(`"));
        const char here = text_[at_];
        if (here == '(') {
            ++at_;
            auto inner = sum();
            if (!inner) return inner;
            skip();
            if (at_ >= text_.size() || text_[at_] != ')') return std::unexpected(fail("`)`"));
            ++at_;
            return inner;
        }
        if (std::isdigit(static_cast<unsigned char>(here)) || here == '.') {
            double value = 0;
            const auto [end, error] = std::from_chars(text_.data() + at_, text_.data() + text_.size(), value);
            if (error != std::errc{}) return std::unexpected(fail("a number"));
            at_ = static_cast<std::size_t>(end - text_.data());
            return add({Term::Kind::number, value});
        }
        if (!std::isalpha(static_cast<unsigned char>(here))) return std::unexpected(fail("a number, x, a function or `(`"));
        const std::size_t begin = at_;
        while (at_ < text_.size() && std::isalnum(static_cast<unsigned char>(text_[at_]))) ++at_;
        const std::string_view name = text_.substr(begin, at_ - begin);
        if (name == "x") return add({Term::Kind::x});
        if (name == "z" && ground_) return add({Term::Kind::z});
        if (name == "t" && ground_) return add({Term::Kind::t});
        if (name == "pi") return add({Term::Kind::number, std::numbers::pi});
        if (name == "e") return add({Term::Kind::number, std::numbers::e});
        const auto found = std::ranges::find(functions, name, &Named::name);
        if (found == functions.end()) {
            at_ = begin;
            return std::unexpected(fail(std::format("{}, pi, e or a function (sin cos tan asin acos atan sinh cosh tanh exp log ln log10 sqrt abs floor ceil)", ground_ ? "x, z, t" : "x")));
        }
        skip();
        if (at_ >= text_.size() || text_[at_] != '(') return std::unexpected(fail(std::format("`(` after {}", name)));
        ++at_;
        auto inner = sum();
        if (!inner) return inner;
        skip();
        if (at_ >= text_.size() || text_[at_] != ')') return std::unexpected(fail("`)`"));
        ++at_;
        return add({Term::Kind::call, 0, *inner, 0, &*found});
    }

    std::string_view  text_;
    bool              ground_ = false;
    std::size_t       at_ = 0;
    std::vector<Term> terms_;
};

double evaluate(const std::vector<Term>& terms, std::size_t index, double x, double z, double t) {
    const Term& term = terms[index];
    const auto  of = [&](std::size_t which) { return evaluate(terms, which, x, z, t); };
    switch (term.kind) {
        case Term::Kind::number: return term.value;
        case Term::Kind::x: return x;
        case Term::Kind::z: return z;
        case Term::Kind::t: return t;
        case Term::Kind::add: return of(term.left) + of(term.right);
        case Term::Kind::subtract: return of(term.left) - of(term.right);
        case Term::Kind::multiply: return of(term.left) * of(term.right);
        case Term::Kind::divide: return of(term.left) / of(term.right);
        case Term::Kind::power: return power(of(term.left), of(term.right));
        case Term::Kind::negate: return -of(term.left);
        case Term::Kind::call: return term.function->of(of(term.left));
    }
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace

std::expected<Function, MathFailure> function_of(std::string_view text) {
    auto terms = ExpressionReader(text, false).read();
    if (!terms) return std::unexpected(terms.error());
    auto shared = std::make_shared<const std::vector<Term>>(std::move(*terms));
    return Function([shared](double x) { return evaluate(*shared, shared->size() - 1, x, 0, 0); });
}

struct Field::Program {
    std::vector<Term> terms;  // each after the ones it is worked out from
};
std::expected<Field, MathFailure> Field::of(std::string_view text) {
    auto terms = ExpressionReader(text, true).read();
    if (!terms) return std::unexpected(terms.error());
    Field out;
    out.program_ = std::make_shared<const Program>(std::move(*terms));
    return out;
}
double Field::operator()(double x, double z, double t) const { return evaluate(program_->terms, program_->terms.size() - 1, x, z, t); }
bool Field::moves() const noexcept { return std::ranges::contains(program_->terms, Term::Kind::t, &Term::kind); }

void Field::at(std::span<const double> x, std::span<const double> z, double t, std::span<double> height, std::span<double> along_x, std::span<double> along_z) const {
    // A step of the expression at a time over a run of places: what each step reads is what the ones before it left.
    constexpr std::size_t run = 64;
    struct Step {
        std::array<double, run> value, x, z;
    };
    const std::vector<Term>& terms = program_->terms;
    std::vector<Step>        steps(terms.size());
    for (std::size_t from = 0; from < x.size(); from += run) {
        const std::size_t count = std::min(run, x.size() - from);
        for (std::size_t index = 0; index < terms.size(); ++index) {
            const Term& term = terms[index];
            Step&       out = steps[index];
            const Step &left = steps[term.left], &right = steps[term.right];
            const auto each = [&](auto&& work) {
                for (std::size_t place = 0; place < count; ++place) work(place);
            };
            const auto constant = [&](double value) { each([&](std::size_t place) { out.value[place] = value, out.x[place] = out.z[place] = 0; }); };
            switch (term.kind) {
                case Term::Kind::number: constant(term.value); break;
                case Term::Kind::t: constant(t); break;
                case Term::Kind::x: each([&](std::size_t place) { out.value[place] = x[from + place], out.x[place] = 1, out.z[place] = 0; }); break;
                case Term::Kind::z: each([&](std::size_t place) { out.value[place] = z[from + place], out.x[place] = 0, out.z[place] = 1; }); break;
                case Term::Kind::add: each([&](std::size_t place) { out.value[place] = left.value[place] + right.value[place], out.x[place] = left.x[place] + right.x[place], out.z[place] = left.z[place] + right.z[place]; }); break;
                case Term::Kind::subtract: each([&](std::size_t place) { out.value[place] = left.value[place] - right.value[place], out.x[place] = left.x[place] - right.x[place], out.z[place] = left.z[place] - right.z[place]; }); break;
                case Term::Kind::negate: each([&](std::size_t place) { out.value[place] = -left.value[place], out.x[place] = -left.x[place], out.z[place] = -left.z[place]; }); break;
                case Term::Kind::multiply:
                    each([&](std::size_t place) {
                        const double one = left.value[place], other = right.value[place];
                        out.value[place] = one * other, out.x[place] = left.x[place] * other + one * right.x[place], out.z[place] = left.z[place] * other + one * right.z[place];
                    });
                    break;
                case Term::Kind::divide:
                    each([&](std::size_t place) {
                        const double other = right.value[place], value = left.value[place] / other;
                        out.value[place] = value, out.x[place] = (left.x[place] - value * right.x[place]) / other, out.z[place] = (left.z[place] - value * right.z[place]) / other;
                    });
                    break;
                case Term::Kind::power:
                    each([&](std::size_t place) {
                        const double base = left.value[place], exponent = right.value[place], value = power(base, exponent);
                        const double by_base = exponent == 0 ? 0 : exponent * power(base, exponent - 1), by_exponent = base > 0 ? value * det::log(base) : 0;
                        const bool   still = right.x[place] == 0 && right.z[place] == 0;
                        out.value[place] = value;
                        out.x[place] = by_base * left.x[place] + (still ? 0 : by_exponent * right.x[place]), out.z[place] = by_base * left.z[place] + (still ? 0 : by_exponent * right.z[place]);
                    });
                    break;
                case Term::Kind::call:
                    each([&](std::size_t place) {
                        const double at = left.value[place], value = term.function->of(at), climb = term.function->climb(at, value);
                        out.value[place] = value, out.x[place] = climb * left.x[place], out.z[place] = climb * left.z[place];
                    });
                    break;
            }
        }
        const Step& last = steps.back();
        std::ranges::copy_n(last.value.begin(), static_cast<std::ptrdiff_t>(count), height.begin() + static_cast<std::ptrdiff_t>(from));
        std::ranges::copy_n(last.x.begin(), static_cast<std::ptrdiff_t>(count), along_x.begin() + static_cast<std::ptrdiff_t>(from));
        std::ranges::copy_n(last.z.begin(), static_cast<std::ptrdiff_t>(count), along_z.begin() + static_cast<std::ptrdiff_t>(from));
    }
}

namespace {

// Three rods, each the kernel's cylinder sized and turned along its axis and cut for the view as that is, one mesh.
class Axes final : public mlibs::geom::Shape {
public:
    Axes(double length, double radius) : length_(length), radius_(radius), rod_(mlibs::geom::shape_of(mlibs::geom::Form::cylinder)) {}
    mlibs::geom::Box3 bounds() const override {
        const auto reach = static_cast<float>(std::max(length_, radius_));
        return {{-reach, -reach, -reach}, {reach, reach, reach}};
    }
    std::string part_name(std::uint32_t part) const override {
        constexpr std::array<std::string_view, 3> names{"x", "y", "z"};
        return part < names.size() ? std::string(names[part]) : std::string{};
    }
    std::shared_ptr<const mlibs::geom::Drawn> drawn_for(const mlibs::geom::Asked& asked, std::shared_ptr<const mlibs::geom::Drawn> before) const override;

private:
    struct Cut final : mlibs::geom::Drawn {
        std::array<std::shared_ptr<const mlibs::geom::Drawn>, 3> rods;
    };
    double length_, radius_;
    std::shared_ptr<const mlibs::geom::Shape> rod_;
};

std::shared_ptr<const mlibs::geom::Drawn> Axes::drawn_for(const mlibs::geom::Asked& asked, std::shared_ptr<const mlibs::geom::Drawn> before) const {
    namespace geom = mlibs::geom;
    namespace linear = mlibs::math;
    constexpr float quarter = 1.5707963267948966f;
    // What takes a rod, made along y, to each axis; and how the shape's sizes fall on the rod's.
    const std::array<linear::Quat, 3> turns{linear::Quat::about({0, 0, 1}, -quarter), linear::Quat{}, linear::Quat::about({1, 0, 0}, quarter)};
    const linear::Vec3d size = asked.size, rod{2 * radius_, 2 * length_, 2 * radius_};
    const std::array<linear::Vec3d, 3> sizes{linear::Vec3d{size.y * rod.x, size.x * rod.y, size.z * rod.z},
                                             linear::Vec3d{size.x * rod.x, size.y * rod.y, size.z * rod.z},
                                             linear::Vec3d{size.x * rod.x, size.z * rod.y, size.y * rod.z}};
    const Cut* last = before ? static_cast<const Cut*>(before.get()) : nullptr;
    auto out = std::make_shared<Cut>();
    for (std::size_t axis = 0; axis < 3; ++axis) {
        geom::Asked mine = asked;
        mine.turn = asked.turn * turns[axis];
        mine.size = sizes[axis];
        out->rods[axis] = rod_->drawn_for(mine, last ? last->rods[axis] : nullptr);
    }
    if (last && last->rods == out->rods) return before;
    // From a rod's axes to the shape's.
    const auto placed = [](std::size_t axis, linear::Vec3d at) {
        if (axis == 0) return linear::Vec3d{at.y, -at.x, at.z};
        if (axis == 2) return linear::Vec3d{at.x, -at.z, at.y};
        return at;
    };
    const auto scaled = [&](linear::Vec3d at) { return linear::Vec3d{at.x * rod.x, at.y * rod.y, at.z * rod.z}; };
    out->middle = placed(1, scaled(out->rods[1]->middle));
    constexpr std::array<linear::Vec4, 3> colours{{{0.95f, 0.3f, 0.25f, 1}, {0.35f, 0.85f, 0.35f, 1}, {0.3f, 0.5f, 0.95f, 1}}};
    geom::Mesh mesh;
    std::vector<std::uint32_t> runs, parts;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const geom::Drawn& piece = *out->rods[axis];
        const geom::Mesh& from = piece.mesh.mesh;
        const auto first = static_cast<std::uint32_t>(mesh.positions.size());
        for (std::size_t corner = 0; corner < from.positions.size(); ++corner) {
            mesh.positions.push_back(linear::narrowed(placed(axis, scaled(linear::widened(from.positions[corner]) + piece.middle)) - out->middle));
            // A cylinder's normals stand as they are under its sizes: its ends face along its axis, its side across it,
            // alike both ways.
            mesh.normals.push_back(linear::narrowed(placed(axis, linear::widened(from.normals[corner]))));
            const linear::Vec4 tangent = from.tangents[corner];
            const linear::Vec3 turned = linear::narrowed(placed(axis, linear::widened(tangent.xyz())));
            mesh.tangents.push_back({turned.x, turned.y, turned.z, tangent.w});
            mesh.uvs.push_back(from.uvs[corner]);
            mesh.colours.push_back(colours[axis]);
        }
        for (const geom::Cluster& cluster : piece.mesh.clusters) {
            for (std::uint32_t index = cluster.first_index; index < cluster.first_index + cluster.triangle_count * 3; ++index)
                mesh.indices.push_back(first + from.indices[index]);
            runs.push_back(cluster.triangle_count), parts.push_back(static_cast<std::uint32_t>(axis));
        }
    }
    out->mesh = geom::clustered(std::move(mesh), runs).value_or(geom::ClusteredMesh{});
    for (std::size_t which = 0; which < out->mesh.clusters.size() && which < parts.size(); ++which) out->mesh.clusters[which].part = parts[which];
    out->bounds = geom::bounds(out->mesh.mesh);
    return out;
}

}  // namespace

std::shared_ptr<const mlibs::geom::Shape> axes_shape(double length, double radius) { return std::make_shared<Axes>(length, radius); }

}  // namespace hanim::math
