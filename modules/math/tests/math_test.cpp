// Mathematical pictures as hanim objects: the plane's numbers land where they should on the stage; axes, a
// number line and a number plane put their ticks and lines on the steps; a function's graph and a parametric
// curve stay within their tolerance of the curve, break at poles and where they leave the plane; a vector
// field's arrows are as long and as coloured as the field says. Each picture is drawn by the CPU reference
// through hanim's bridge to mrender (the evidence images), and every refusal names its way out.
import std;
import hanim.math;
import mlibs.geom;
import hanim.render.vector;
import mrender.raster;
import mlibs.image;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace math = hanim::math;
namespace raster = mrender::raster;

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr int width = 640, height = 360;
const math::Plane plane{.x = {-7, 7, 1}, .y = {-4, 4, 1}, .corner = {20, 20}, .size = {600, 320}};  // room for the tips

const hanim::PartDescription* find(const hanim::ObjectDescription& object, std::string_view id) {
    for (const auto& part : object.parts)
        if (part.id == id) return &part;
    return nullptr;
}
hanim::ShapeContour view(const hanim::Contour& contour) { return *contour.view(); }
double distance_to_chord(hanim::Vec2 from, hanim::Vec2 to, hanim::Vec2 point) {
    const double across = to.x - from.x, up = to.y - from.y, square = across * across + up * up;
    if (!(square > 0)) return std::hypot(point.x - from.x, point.y - from.y);
    const double along = std::clamp(((point.x - from.x) * across + (point.y - from.y) * up) / square, 0.0, 1.0);
    return std::hypot(point.x - (from.x + along * across), point.y - (from.y + along * up));
}

// The picture drawn by the CPU reference through hanim's bridge (hanim.render.vector), kept as a PNG.
raster::Surface drawn(const hanim::ObjectDescription& object, std::string_view name) {
    auto registry = *hanim::ObjectRegistry::make();
    const auto made = registry.create(object);
    expect(fatal(made.has_value())) << (made ? "" : std::string(hanim::describe(made.error()).text));
    const auto snapshot = *registry.capture(*made);
    const auto plan = hanim::PreparedObjectAnimation::prepare(snapshot, snapshot);
    expect(fatal(plan.has_value())) << (plan ? "" : plan.error().text());
    const auto needs = plan->requirements();
    std::vector<hanim::FramePart> parts(needs.parts);
    std::vector<hanim::ShapeCubic> cubics(needs.cubics);
    std::vector<double> values(needs.values);
    const auto frame = plan->sample(1, {parts, cubics, values});
    expect(fatal(frame.has_value()));
    const auto bound = hanim::vector_render::PreparedVector::bind(*plan);
    expect(fatal(bound.has_value())) << (bound ? "" : bound.error().text());
    const auto buffers = bound->requirements();
    std::vector<mlibs::geom::Affine> world(buffers.world_transforms);
    std::vector<float> parameters(buffers.backend_parameters);
    std::vector<mlibs::geom::Rect> layers(buffers.effect_layers);
    mrender::DisplayList list, recording;
    expect(fatal(bound->record(*frame, {}, list, {&recording, world, parameters, layers}).has_value()));
    raster::Surface surface(width, height);
    mrender::CpuRenderer renderer;
    const auto report = renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0.07f, 0.08f, 0.11f, 1}});
    expect(eq(report.invalid_paints, std::size_t{0}));
    const auto directory = std::filesystem::temp_directory_path() / "openmui-tests" / "hanim-math";
    std::filesystem::create_directories(directory);
    const mlibs::image::View pixels{reinterpret_cast<const std::uint8_t*>(surface.pixels().data()), surface.width(), surface.height(), surface.width() * 4};
    expect(mlibs::image::save_png(directory / std::format("{}.png", name), pixels).has_value());
    return surface;
}
// How many pixels are not the background.
std::size_t inked(const raster::Surface& surface) {
    const auto background = surface.at(0, 0);
    std::size_t count = 0;
    for (const auto pixel : surface.pixels()) count += pixel.r != background.r || pixel.g != background.g || pixel.b != background.b;
    return count;
}

}  // namespace

UTest cases{"hanim.math", [] {

    "a plane's numbers on the stage: its corners, y up, and back"_test = [] {
        expect(plane.to_stage({-7, 4}) == hanim::Vec2{20, 20} && plane.to_stage({7, -4}) == hanim::Vec2{620, 340});
        expect(plane.to_stage({0, 0}) == hanim::Vec2{320, 180});
        const auto back = plane.to_number(plane.to_stage({1.25, -3.5}));
        expect(std::abs(back.x - 1.25) < 1e-12 && std::abs(back.y + 3.5) < 1e-12);
        expect(plane.unit().x == 600.0 / 14 && plane.unit().y == 40);
    };

    "axes: through the origin, tipped, a tick at every step but the origin"_test = [] {
        const auto axes = math::axes(plane);
        expect(fatal(axes.has_value()));
        for (const auto id : {"axes", "axis.x", "axis.y", "tip.x", "tip.y", "ticks.x", "ticks.y"}) expect(find(*axes, id) != nullptr) << id;
        const auto& ticks = find(*axes, "ticks.x")->contours;
        expect(eq(ticks.size(), std::size_t{14})) << "−7 … 7 but 0";
        const auto first = view(ticks.front());
        expect(std::abs(first.start.x - plane.to_stage({-7, 0}).x) < 1e-12 && std::abs(first.start.y - (180 - 5)) < 1e-12);
        expect(eq(find(*axes, "ticks.y")->contours.size(), std::size_t{8}));
        expect(gt(inked(drawn(*axes, "axes")), std::size_t{2000}));
    };

    "a number line: a tick at each number of its range, minor ticks between"_test = [] {
        const auto line = math::number_line({-5, 5, 1}, {40, 180}, 560, {.minor = 3});
        expect(fatal(line.has_value()));
        expect(eq(find(*line, "ticks")->contours.size(), std::size_t{11}) && eq(find(*line, "minor-ticks")->contours.size(), std::size_t{30}));
        expect(view(find(*line, "ticks")->contours[5]).start.x == 40 + 280.0) << "0 in the middle";
        expect(gt(inked(drawn(*line, "number-line")), std::size_t{1000}));
    };

    "a number plane: a line at every step each way, fainter ones between, the axes over them"_test = [] {
        const auto grid = math::number_plane(plane);
        expect(fatal(grid.has_value()));
        expect(eq(find(*grid, "grid.x")->contours.size(), std::size_t{15}) && eq(find(*grid, "grid.y")->contours.size(), std::size_t{9}));
        expect(eq(find(*grid, "grid.minor")->contours.size(), std::size_t{14 + 8}));
        expect(find(*grid, "axis.x") != nullptr && find(*grid, "tip.y") != nullptr);
        expect(gt(inked(drawn(*grid, "number-plane")), std::size_t{10000}));
    };

    "a function's graph: within a quarter pixel of the curve everywhere, fewer points where it is straight, broken at poles and where it leaves the plane"_test = [] {
        const auto wave = [](double x) { return 3 * std::sin(x) * std::exp(-0.08 * x * x); };
        const auto graph = math::function_graph(plane, wave);
        expect(fatal(graph.has_value()));
        const auto& pieces = find(*graph, "graph")->contours;
        expect(eq(pieces.size(), std::size_t{1}));
        // Every chord against the curve at 64 points between its ends, in pixels.
        const auto curve = view(pieces.front());
        double worst = 0;
        hanim::Vec2 from = curve.start;
        for (const auto& segment : curve.segments) {
            const auto start = plane.to_number(from), end = plane.to_number(segment.end);
            for (int step = 1; step < 64; ++step) {
                const double x = start.x + (end.x - start.x) * step / 64;
                worst = std::max(worst, distance_to_chord(from, segment.end, plane.to_stage({x, wave(x)})));
            }
            from = segment.end;
        }
        std::println("    the wave: {} points, the curve at most {:.4f} px from a chord", curve.segments.size() + 1, worst);
        expect(worst <= 0.25 + 1e-9);
        // tan x: a piece between each two poles in −7 … 7 (poles at ±π/2, ±3π/2, ±5π/2, ±7π/2 beyond: 4 + 1 = 5 … the plane holds 8 poles).
        const auto tangent = math::function_graph(plane, [](double x) { return std::tan(x); });
        expect(fatal(tangent.has_value()));
        const std::size_t poles = 2 * static_cast<std::size_t>(std::floor(7 / pi + 0.5));  // ±π/2, ±3π/2, … within ±7
        expect(eq(find(*tangent, "graph")->contours.size(), poles + 1)) << "pieces";
        expect(gt(inked(drawn(*graph, "function-graph")), std::size_t{500}));
        auto both = *math::number_plane(plane);
        for (auto part : find(*tangent, "graph") ? std::vector<hanim::PartDescription>{*find(*tangent, "graph")} : std::vector<hanim::PartDescription>{})
            part.id = "tan", part.parent = "number-plane", part.stroke->color = hanim::Rgba{0.4f, 0.85f, 0.75f, 1}, both.parts.push_back(std::move(part));
        auto wave_part = *find(*graph, "graph");
        wave_part.parent = "number-plane";
        both.parts.push_back(std::move(wave_part));
        expect(gt(inked(drawn(both, "graphs-on-a-plane")), std::size_t{10000}));
    };

    "a parametric curve: a Lissajous figure within its tolerance, closed where it ends where it began"_test = [] {
        const auto figure = [](double t) { return hanim::Vec2{5 * std::sin(3 * t), 3 * std::sin(2 * t)}; };
        const auto curve = math::parametric_curve(plane, figure, 0, 2 * pi);
        expect(fatal(curve.has_value()));
        const auto drawn_curve = view(find(*curve, "curve")->contours.front());
        const auto end = drawn_curve.segments.back().end;
        expect(std::abs(end.x - drawn_curve.start.x) < 1e-9 && std::abs(end.y - drawn_curve.start.y) < 1e-9);
        expect(gt(inked(drawn(*curve, "parametric-curve")), std::size_t{1000}));
    };

    "a vector field: an arrow a point, the longest as long as asked, coloured by length, none where the field is zero"_test = [] {
        const auto swirl = [](hanim::Vec2 at) { return hanim::Vec2{-at.y, at.x * 0.6}; };
        const auto field = math::vector_field(plane, swirl, {.spacing = 1});
        expect(fatal(field.has_value()));
        expect(eq(field->parts.size(), std::size_t{1 + 15 * 9 - 1})) << "every point but the origin";
        expect(find(*field, "arrow.7.4") == nullptr && find(*field, "arrow.0.0") != nullptr);
        // The longest is at a corner: 0.8 of a unit long on the stage, tail to tip, and of the strong colour.
        const auto* corner = find(*field, "arrow.0.0");
        const auto shaft = view(corner->contours[0]), head = view(corner->contours[1]);
        const hanim::Vec2 tail = shaft.start, tip = head.start;
        const auto number_tail = plane.to_number(tail), number_tip = plane.to_number(tip);
        expect(std::abs(std::hypot(number_tip.x - number_tail.x, number_tip.y - number_tail.y) - 0.8) < 1e-9);
        expect(corner->stroke->color == hanim::Rgba{0.98f, 0.45f, 0.3f, 1});
        expect(gt(inked(drawn(*field, "vector-field")), std::size_t{3000}));
    };

    "refusals: each names its way out"_test = [] {
        expect(math::axes({.x = {3, 3, 1}}).error().code == math::MathError::empty_range);
        expect(math::number_line({0, 1e6, 1e-3}, {0, 0}, 100).error().code == math::MathError::too_many_ticks);
        expect(math::number_plane({.size = {0, 10}}).error().code == math::MathError::not_finite);
        const auto budget = math::function_graph(plane, [](double x) { return std::sin(x * 400); }, {.most_points = 100});
        expect(!budget && budget.error().code == math::MathError::budget);
        for (const auto code : {math::MathError::empty_range, math::MathError::too_many_ticks, math::MathError::not_finite, math::MathError::budget})
            expect(!math::describe(code).way.empty() && math::describe(code).name.starts_with("hanim.math."));
    };
    "a function of x read from text, and a refusal at its character"_test = [] {
        const auto wave = math::function_of("3*sin(x)*exp(-0.08*x^2)");
        expect(fatal(wave.has_value()));
        for (const double x : {-2.0, 0.0, 0.7, 3.0}) expect(std::abs((*wave)(x) - 3 * std::sin(x) * std::exp(-0.08 * x * x)) < 1e-12) << x;
        const auto implicit = math::function_of("2x + (x+1)(x-1) - -x^2");
        expect(fatal(implicit.has_value()));
        expect(eq((*implicit)(3.0), 2 * 3.0 + 4.0 * 2.0 + 9.0)) << "2x, a product of parentheses, and -x^2 as -(x^2)";
        expect(eq((*math::function_of("pi"))(0.0), pi));
        const auto refused = math::function_of("sin(x");
        expect(!refused && refused.error().code == math::MathError::expression && refused.error().where.contains("character 5")) << (refused ? "" : refused.error().where);
        expect(!math::function_of("cot(x)") && !math::function_of("x +") && !math::function_of(""));
        const auto ripple = math::Field::of("sin(x)*cos(z)");
        expect(fatal(ripple.has_value()));
        expect(std::abs((*ripple)(0.5, 1.5) - std::sin(0.5) * std::cos(1.5)) < 1e-15 && !ripple->moves());
        expect(!math::function_of("x*y") && math::function_of("x*y").error().where.contains("character 2")) << "y is not a variable of one";
    };

    "a height over the ground as time goes on: many places at once, how it climbs by the rules and not by steps"_test = [] {
        // Everything an expression may say, each beside what its steps make of it.
        for (const std::string_view text : {"0.05*sin(1.3x + t)*cos(1.1z)", "0.6*exp(-(sqrt(x^2 + z^2) - 4t)^2)", "x^3 - z^2/(1 + x^2)", "2^x + abs(z)^1.5", "tanh(x)*atan(z) + log(2 + x^2)",
                                            "asin(0.4x)*acos(0.3z) + tan(0.5x) - log10(3 + z)", "sinh(x)/cosh(z) + pi*e", "-x^2 + 3"}) {
            const auto field = math::Field::of(text);
            expect(fatal(field.has_value())) << text;
            std::vector<double> x, z;
            for (int index = 0; index < 150; ++index) x.push_back(-1.9 + 0.0261 * index), z.push_back(1.7 - 0.0213 * index);
            std::vector<double> height(x.size()), along_x(x.size()), along_z(x.size());
            field->at(x, z, 0.4, height, along_x, along_z);
            constexpr double step = 1e-5;
            for (std::size_t index = 0; index < x.size(); ++index) {
                expect(eq(height[index], (*field)(x[index], z[index], 0.4))) << text;
                expect(std::abs(along_x[index] - ((*field)(x[index] + step, z[index], 0.4) - (*field)(x[index] - step, z[index], 0.4)) / (2 * step)) < 1e-5) << text << x[index];
                expect(std::abs(along_z[index] - ((*field)(x[index], z[index] + step, 0.4) - (*field)(x[index], z[index] - step, 0.4)) / (2 * step)) < 1e-5) << text << z[index];
            }
        }
        expect(math::Field::of("x + t")->moves() && !math::Field::of("y").has_value() && !math::function_of("t").has_value());
    };

    "three axes in space as one shape, each coloured by its corners and a part of its name"_test = [] {
        const auto axes = math::axes_shape(2, 0.02);
        const auto drawn = axes->drawn_for({.eye = {9, 7, 11}, .pixels = 900}, nullptr);
        const auto& mesh = drawn->mesh.mesh;
        expect(mlibs::geom::check(mesh).has_value() && eq(mesh.colours.size(), mesh.positions.size()));
        double high_x = 0, low_y = 0, high_z = 0;
        for (const auto& position : mesh.positions) {
            high_x = std::max(high_x, drawn->middle.x + position.x), low_y = std::min(low_y, drawn->middle.y + position.y);
            high_z = std::max(high_z, drawn->middle.z + position.z);
        }
        expect(std::abs(high_x - 2) < 1e-5 && std::abs(low_y + 2) < 1e-5 && std::abs(high_z - 2) < 1e-5) << "each rod from −2 to 2";
        std::size_t red = 0, green = 0, blue = 0;
        for (const auto& colour : mesh.colours) red += colour.x > 0.9f, green += colour.y > 0.8f, blue += colour.z > 0.9f;
        expect(red > 0 && red == green && green == blue) << "three rods alike";
        std::set<std::string> names;
        for (const auto& cluster : drawn->mesh.clusters) names.insert(axes->part_name(cluster.part));
        expect(names == std::set<std::string>{"x", "y", "z"}) << names.size();
        expect(axes->drawn_for({.eye = {9, 7, 11}, .pixels = 900}, drawn) == drawn) << "asked the same: the same";
    };
}};
