// hanim.math — mathematical pictures as hanim objects: axes, a number line, a number plane, a function's graph,
// a parametric curve, a vector field. Each is an `ObjectDescription` of named parts (`axis.x`, `ticks.x`,
// `graph`, `arrow.3.2` …), so the engine animates it as any other object: drawn in along its strokes, morphed
// into another, coloured; an agent addresses a part by its name.
//
//     const hanim::math::Plane plane{.x = {-4, 4, 1}, .y = {-2, 2, 1}, .size = {640, 320}};
//     auto picture = hanim::math::number_plane(plane);
//     auto wave = *hanim::math::function_graph(plane, [](double x) { return std::sin(x); });
//
// Curves are sampled by mlibs.geom's adaptive sampling in the stage's units: within `tolerance` pixels of the
// curve, broken where it leaves the plane or is not finite. Formulas (`typeset`, `write_terms`, `match`,
// `aligned`) are the partition :formula's, from mlibs.text's formula layouts.
export module hanim.math;

import std;
import mlibs.error;
import mlibs.geom;
export import hanim.library;
export import :formula;

export namespace hanim::math {

// Numbers from `from` to `to`, a tick every `step`.
struct Range {
    double from = -5, to = 5, step = 1;
};
// Where numbers are drawn: the ranges onto a box of the stage at `corner` (its top left), `size` across; y goes
// up in the numbers and down on the stage.
struct Plane {
    Range x{-7, 7, 1}, y{-4, 4, 1};
    Vec2  corner{0, 0};
    Vec2  size{640, 360};
    [[nodiscard]] Vec2 to_stage(Vec2 number) const noexcept;
    [[nodiscard]] Vec2 to_number(Vec2 stage) const noexcept;
    // Pixels a unit along each axis.
    [[nodiscard]] Vec2 unit() const noexcept;
};
struct Stroke {
    Rgba   colour{0.92f, 0.92f, 0.94f, 1};
    double width = 2;
};

struct AxesOptions {
    Stroke line{};
    double tick = 10;     // a tick's length, pixels
    double tip = 12;      // the arrow tip's length, pixels (0: none)
    bool   ticks = true;
};
struct NumberLineOptions {
    Stroke line{};
    double tick = 12;
    double tip = 12;
    std::uint32_t minor = 0;  // ticks between two of the range's, half as long
};
struct PlaneOptions {
    AxesOptions axes{};
    Stroke grid{{0.35f, 0.55f, 0.85f, 0.55f}, 1};
    std::uint32_t minor = 1;  // fainter lines between two of the grid's
};
struct CurveOptions {
    Stroke curve{{0.98f, 0.82f, 0.25f, 1}, 3};
    double tolerance = 0.25;  // pixels between the curve and a chord, at most
    std::optional<Range> domain;  // a function's x (default: the plane's)
    std::size_t most_points = 65536;
};
struct FieldOptions {
    double spacing = 1;       // between two arrows, in the plane's numbers
    double longest = 0.8;     // the longest arrow, as a share of the spacing
    Rgba   weak{0.35f, 0.6f, 0.95f, 1}, strong{0.98f, 0.45f, 0.3f, 1};  // by the vector's length
    double width = 2;
    double head = 7;          // an arrow's head, pixels
};

enum class MathError : std::uint8_t { empty_range, too_many_ticks, not_finite, budget, expression };
[[nodiscard]] constexpr mlibs::error::Description describe(MathError error) noexcept {
    using Kind = mlibs::error::Kind;
    switch (error) {
        case MathError::empty_range: return {"hanim.math.empty-range", Kind::invalid_argument, "a range whose end is not after its start, or a step that is not above 0", "give from < to and a step above 0, all finite"};
        case MathError::too_many_ticks: return {"hanim.math.too-many-ticks", Kind::refused, "more ticks, lines or arrows than a picture holds (4096 an axis)", "make the step larger, or the range shorter"};
        case MathError::not_finite: return {"hanim.math.not-finite", Kind::invalid_argument, "a plane, a size or an option that is not finite or not above 0", "give the plane a finite corner and a size above 0, and finite options"};
        case MathError::expression: return {"hanim.math.expression", Kind::invalid_argument, "a function of x outside what is read: numbers, x, pi, e, + - * / ^, parentheses and sin cos tan asin acos atan sinh cosh tanh exp log ln sqrt abs floor ceil", "correct it where `where` says (the character and what was expected)"};
        case MathError::budget: return {"hanim.math.budget", Kind::refused, "a curve that needs more points than its budget at its tolerance", "raise most_points, loosen the tolerance, or shorten the domain"};
    }
    return {"hanim.math.?", Kind::internal};
}
using MathFailure = mlibs::error::Error<MathError>;

// A function of x read from text (what a document says): `3*sin(x)*exp(-0.08*x^2)`, `2x + 1`, `tan(x)`. A
// number before a letter or a parenthesis multiplies it; ^ binds tighter than a sign before it (-x^2 is -(x^2)).
using Function = std::function<double(double)>;
[[nodiscard]] std::expected<Function, MathFailure> function_of(std::string_view text);
// A height over the ground, x and z, as time goes on, `t` seconds, read the same way: `0.1*sin(2x + t)*cos(z)`, a ring
// that widens `exp(-(sqrt(x^2 + z^2) - 4t)^2)`. Worked out for many places at once, how it climbs there with it: by the
// rules of differentiation, not by steps. The same bits on every machine.
class Field {
public:
    [[nodiscard]] static std::expected<Field, MathFailure> of(std::string_view text);
    [[nodiscard]] double operator()(double x, double z, double t = 0) const;
    // The heights at places, and how they climb along x and along z; every span as long as `x`.
    void at(std::span<const double> x, std::span<const double> z, double t, std::span<double> height, std::span<double> along_x, std::span<double> along_z) const;
    [[nodiscard]] bool moves() const noexcept;  // it names t

private:
    struct Program;
    std::shared_ptr<const Program> program_;
};
// Three axes in space as one shape about the origin, each a rod from −length to +length coloured by its corners
// (x red, y green, z blue; parts "x", "y", "z"), for a 3D stage's coordinate system. Round as near as a view asks.
[[nodiscard]] std::shared_ptr<const mlibs::geom::Shape> axes_shape(double length = 2, double radius = 0.015);

// x and y axes through the plane's origin (or its nearest edge), tipped with arrows, ticked at the ranges' steps:
// parts `axes` (the root), `axis.x`, `axis.y`, `tip.x`, `tip.y`, `ticks.x`, `ticks.y`.
[[nodiscard]] std::expected<ObjectDescription, MathFailure> axes(const Plane& plane, AxesOptions options = {});
// A number line from `start` (stage) `length` pixels to the right: parts `number-line`, `line`, `tip`, `ticks`,
// and `minor-ticks` where it has them.
[[nodiscard]] std::expected<ObjectDescription, MathFailure> number_line(Range range, Vec2 start, double length, NumberLineOptions options = {});
// A grid of the plane's steps under its axes: parts `number-plane`, `grid.x` (lines across x), `grid.y`,
// `grid.minor` where it has them, and the axes' parts.
[[nodiscard]] std::expected<ObjectDescription, MathFailure> number_plane(const Plane& plane, PlaneOptions options = {});
// y = f(x) over the domain, within the plane: parts `function-graph` and `graph` (a contour a piece).
[[nodiscard]] std::expected<ObjectDescription, MathFailure> function_graph(const Plane& plane, std::function<double(double)> function, CurveOptions options = {});
// (x, y)(t) for t from `from` to `to`, within the plane: parts `parametric-curve` and `curve`.
[[nodiscard]] std::expected<ObjectDescription, MathFailure> parametric_curve(const Plane& plane, std::function<Vec2(double)> curve, double from, double to, CurveOptions options = {});
// An arrow at each point of a grid `spacing` apart, its length the field's there (the longest `longest` of the
// spacing), its colour from `weak` to `strong` by that length: parts `vector-field` and `arrow.<i>.<j>` (i along
// x from the left, j along y from the bottom); a zero vector has none.
[[nodiscard]] std::expected<ObjectDescription, MathFailure> vector_field(const Plane& plane, std::function<Vec2(Vec2)> field, FieldOptions options = {});

}  // namespace hanim::math
