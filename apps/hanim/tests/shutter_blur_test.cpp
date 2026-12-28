// HA4 drawn (hanim.core's shutter, mrender.effect's accumulation): a rectangle moving at a steady speed, drawn at
// the instants the shutter says and added by the weights it gives, is the analytic blur — the share of the
// exposure each pixel is covered for — within what a sampled integral and eight-bit pictures allow; and the same
// frame twice is the same bytes.
import std;
import hanim.core;
import mlibs.geom;
import mrender.raster;
import mrender.vector;
import mrender.effect;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;
namespace fx = mrender::effect;
using hanim::seconds;

namespace {

constexpr int width = 128, height = 16;
constexpr double speed = 1200;       // pixels a second
constexpr double frame_time = 1.0 / 30;  // 40 pixels a frame
constexpr double left = 30, side = 40;   // the rectangle's left edge at the frame's instant, its width

// The rectangle at time `t`, whole pixels in y so that its coverage across is the horizontal overlap alone.
raster::Surface draw(double t) {
    render::DisplayList list;
    render::Path box;
    const double x = left + speed * t;
    box.add_rect({static_cast<float>(x), 4, static_cast<float>(side), 8});
    list.fill_path(box, render::FillRule::nonzero, render::Paint::solid(geom::Color::hex(0x000000)));
    raster::Surface pixels(width, height);
    render::CpuRenderer renderer;
    (void)renderer.render(list, pixels, {nullptr, nullptr}, {.scale = 1});
    return pixels;
}

// The shutter's blur of one frame by its sub-frames: each drawn at its instant, added by its weight.
raster::Surface blurred(const hanim::Shutter& shutter, double frame_start, std::vector<hanim::Exposure>* instants = nullptr) {
    const auto exposure = hanim::exposures(shutter, seconds{frame_start}, seconds{frame_time});
    std::vector<double> shape;
    for (const auto& one : exposure) shape.push_back(one.weight);
    const auto weights = fx::Shutter::from(shape);
    fx::Accumulator accumulator(width, height, *weights);
    for (const auto& one : exposure) accumulator.add(draw(one.at.count()));
    raster::Surface out;
    expect(accumulator.resolve(out));
    if (instants) *instants = exposure;
    return out;
}

// What a pixel column is covered for, averaged over the exposure of a box shutter: the rectangle's overlap with the
// column, integrated finely (the rectangle's own coverage is exact there).
double analytic(int column, const hanim::Shutter& shutter, double frame_start) {
    const double from = frame_start + frame_time * shutter.phase / 360, to = from + frame_time * shutter.angle / 360;
    constexpr int steps = 200000;
    double total = 0;
    for (int step = 0; step < steps; ++step) {
        const double t = from + (to - from) * (static_cast<double>(step) + 0.5) / steps;
        const double x = left + speed * t;
        total += std::max(0.0, std::min(x + side, column + 1.0) - std::max(x, static_cast<double>(column)));
    }
    return total / steps;
}

}  // namespace

static UTest cases{"hanim shutter blur", [] {
    "a rectangle moving steadily, blurred by the shutter's instants, is the analytic blur within a level or two"_test = [] {
        const hanim::Shutter shutter{.angle = 180, .samples = 128};
        const raster::Surface blur = blurred(shutter, 0);
        double worst = 0;
        int smeared = 0;
        for (int column = 0; column < width; ++column) {
            const double expected = 255 * analytic(column, shutter, 0);
            const double got = blur.at(column, 8).a;
            worst = std::max(worst, std::abs(got - expected));
            smeared += got > 8 && got < 247;
        }
        std::println("  moving rectangle, 180°, 128 sub-frames: worst {:.2f} levels from the analytic blur; {} columns of the blur's ramps", worst, smeared);
        // The bound, from the method: a midpoint sum of a coverage that is piecewise linear in position (four kinks) is
        // within h²/(2L) of the integral, 0.16 levels here; each sub-frame is eight-bit (half a level, the average of
        // them less), the sum rounds once (half a level), and the rasteriser's own coverage is within a level.
        expect(lt(worst, 2.0)) << "a pixel's coverage is the share of the exposure it is covered for";
        expect(gt(smeared, 10)) << "the blur is a blur: the ramps at both ends are many pixels";
        expect(eq(static_cast<int>(blur.at(60, 8).a), 255)) << "inside the rectangle through the whole exposure (columns 50 to 70): whole";
        expect(blur.at(width - 2, 8).a == 0 && blur.at(2, 8).a == 0) << "away from it: nothing";
    };

    "the shutter's phase moves the blur, a softer shutter softens its ends, one sample is no blur"_test = [] {
        // Opens at the frame's instant; centred on it; the blur's middle moves with the phase by half the open time's distance.
        const auto centre_of = [](const raster::Surface& picture) {
            double mass = 0, weighted = 0;
            for (int column = 0; column < width; ++column) mass += picture.at(column, 8).a, weighted += picture.at(column, 8).a * (column + 0.5);
            return weighted / mass;
        };
        const double after = centre_of(blurred({.angle = 180, .phase = 0, .samples = 64}, 0));
        const double about = centre_of(blurred({.angle = 180, .phase = -90, .samples = 64}, 0));
        const double sharp = centre_of(blurred({.angle = 180, .samples = 1}, 0));
        const double moved = speed * frame_time * 0.25;  // a quarter of a frame's travel, 10 pixels
        expect(near(after - about, moved, 0.25)) << std::format("{} against {}", after - about, moved);
        expect(near(about, sharp, 0.25)) << std::format("centred on the frame's instant, the blur's middle is the sharp picture's: {} and {}", about, sharp);
        // A soft shutter weighs the middle: its ends are fainter than a box's.
        const raster::Surface box = blurred({.angle = 360, .samples = 64}, 0), soft = blurred({.angle = 360, .softness = 0.5, .samples = 64}, 0);
        const int end = static_cast<int>(left + 2);
        expect(soft.at(end, 8).a < box.at(end, 8).a) << "the leading edge's first pixels are fainter under a soft shutter";
        const raster::Surface still = blurred({.angle = 180, .samples = 1}, 0);
        int partial = 0;
        for (int column = 0; column < width; ++column) partial += still.at(column, 8).a > 0 && still.at(column, 8).a < 255;
        expect(partial <= 2) << "one sample is the sharp rectangle: only its two edge pixels are partial";
    };

    "the same frame twice is the same bytes"_test = [] {
        const hanim::Shutter shutter{.angle = 200, .phase = -40, .softness = 0.25, .samples = 24};
        const raster::Surface one = blurred(shutter, 1.0 / 30), other = blurred(shutter, 1.0 / 30);
        expect(std::ranges::equal(one.pixels(), other.pixels(), [](const auto& left_pixel, const auto& right_pixel) {
            return left_pixel.r == right_pixel.r && left_pixel.g == right_pixel.g && left_pixel.b == right_pixel.b && left_pixel.a == right_pixel.a;
        })) << "bit for bit";
    };
}};
