// HA5 drawn (hanim.visual:ink): a path drawing itself on, a drawing repeated, content through a track matte whose
// shape moves, a text's letters under a sweeping range — each sampled over its whole course on the CPU renderer
// (ends, middles, an interruption), the pixels probed where the numbers say they are.
import std;
import hanim.core;
import hanim.visual;
import mlibs.geom;
import mrender.raster;
import mrender.vector;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;
namespace vis = hanim::visual;

namespace {

constexpr int width = 64, height = 48;

raster::Surface draw(const render::DisplayList& list) {
    raster::Surface pixels(width, height);
    render::CpuRenderer renderer;
    (void)renderer.render(list, pixels, {nullptr, nullptr}, {.scale = 1});
    return pixels;
}
int alpha(const raster::Surface& s, int x, int y) { return s.at(x, y).a; }

constexpr std::array<hanim::ShapeSegment, 1> across{{hanim::ShapeSegment::line({60, 24})}};

}  // namespace

static UTest cases{"hanim.visual ink", [] {
    "a path drawing itself on: ink up to the progress along it, none before, all at the end; turned back it retraces"_test = [] {
        const std::array<hanim::ShapeContour, 1> line{hanim::ShapeContour{{4, 24}, across, false}};
        hanim::Motion<std::array<double, 3>> reveal({0, 0, 0});
        reveal.tween_to(hanim::seconds{0}, {0, 1, 0}, hanim::seconds{1}, hanim::ease::linear);
        reveal.tween_to(hanim::seconds{0.6}, {0, 0, 0}, hanim::seconds{1}, hanim::ease::linear);  // interrupted: back
        const auto at = [&](double t) {
            render::DisplayList list;
            vis::stroke_trimmed(list, line, hanim::Trim::from_lanes(reveal.value(hanim::seconds{t})), {.width = 6}, render::Paint::solid(geom::Color::hex(0x000000)));
            return draw(list);
        };
        for (const double t : {0.0, 0.15, 0.3, 0.45, 0.6, 0.8, 1.0, 1.3, 1.7}) {
            const double progress = reveal.value(hanim::seconds{t})[1];
            const auto pixels = at(t);
            const double tip = 4 + 56 * progress;
            for (int x = 6; x < 58; x += 4) {
                const bool inked = alpha(pixels, x, 24) > 200, bare = alpha(pixels, x, 24) < 20;
                if (x < tip - 1.5) expect(inked) << std::format("t {} x {} behind the tip {:.1f}", t, x, tip);
                else if (x > tip + 1.5) expect(bare) << std::format("t {} x {} past the tip {:.1f}", t, x, tip);
            }
        }
        render::DisplayList nothing;
        vis::stroke_trimmed(nothing, line, hanim::Trim{.start = 0, .end = 0}, {.width = 6}, render::Paint::solid(geom::Color::hex(0)));
        expect(nothing.empty()) << "nothing visible records nothing";
    };

    "a drawing repeated: a copy a step further, fading to the last's opacity; a count that grows fades its new copy in"_test = [] {
        const auto row = [](double copies, double last) {
            render::DisplayList list;
            vis::repeated(list, {.copies = copies, .shift = {14, 0}, .first_opacity = 1, .last_opacity = last}, [](render::DisplayList& l, const hanim::RepeatedCopy&) {
                render::Path box;
                box.add_rect({4, 16, 8, 16});
                l.fill_path(box, render::FillRule::nonzero, render::Paint::solid(geom::Color::hex(0x000000)));
            });
            return draw(list);
        };
        const auto four = row(4, 0.4);
        for (int k = 0; k < 4; ++k) {
            const int expected = static_cast<int>(std::lround(255 * (1 - 0.6 * k / 3)));
            expect(std::abs(alpha(four, 8 + 14 * k, 24) - expected) <= 3) << std::format("copy {}: {} vs {}", k, alpha(four, 8 + 14 * k, 24), expected);
        }
        expect(alpha(four, 8 + 14 * 4 + 1, 24) == 0) << "no fifth";
        // The count grows 1 → 4: the copies appear as ink, never as a jump larger than a copy's fade.
        int before = 255;  // one copy: the first, whole
        for (int step = 0; step <= 30; ++step) {
            const double count = 1 + 3.0 * step / 30;
            const auto pixels = row(count, 1);
            int ink = 0;
            for (int k = 0; k < 4; ++k) ink += alpha(pixels, 8 + 14 * k, 24);
            expect(ink >= before - 1 && ink - before <= 255 * 3.0 / 30 + 12) << std::format("count {:.2f}: {} after {}", count, ink, before);
            before = ink;
        }
        expect(std::abs(before - 4 * 255) <= 4) << "all four at the end";
    };

    "content through a track matte whose shape moves: the matte's alpha, inverted, and its luminance — ends and middles"_test = [] {
        hanim::Motion<double> radius(0.0);
        radius.tween_to(hanim::seconds{0}, 20.0, hanim::seconds{1}, hanim::ease::linear);
        radius.tween_to(hanim::seconds{0.5}, 4.0, hanim::seconds{1}, hanim::ease::linear);  // interrupted: closes in
        const auto picture = [&](render::MatteMode mode, double t, geom::Color matte_colour) {
            const double r = radius.value(hanim::seconds{t});
            render::DisplayList list;
            vis::masked(
                list, mode,
                [&](render::DisplayList& l) {
                    if (r <= 0) return;
                    render::Path circle;
                    circle.add_circle({32, 24}, static_cast<float>(r));
                    l.fill_path(circle, render::FillRule::nonzero, render::Paint::solid(matte_colour));
                },
                [](render::DisplayList& l) {
                    render::Path all;
                    all.add_rect({0, 0, width, height});
                    l.fill_path(all, render::FillRule::nonzero, render::Paint::solid(geom::Color::hex(0xff0000)));
                });
            return draw(list);
        };
        for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0, 1.5}) {
            const double r = radius.value(hanim::seconds{t});
            const auto through = picture(render::MatteMode::alpha, t, geom::Color::hex(0xffffff));
            const auto around = picture(render::MatteMode::alpha_inverted, t, geom::Color::hex(0xffffff));
            if (r < 1) {
                expect(alpha(through, 32, 24) == 0) << "no matte, nothing shown";
                expect(alpha(around, 32, 24) == 255) << "inverted, with nothing to cut: all shown";
                continue;
            }
            expect(alpha(through, 32, 24) == 255 && alpha(around, 32, 24) == 0) << std::format("t {} centre", t);
            expect(alpha(through, 2, 2) == 0 && alpha(around, 2, 2) == 255) << "the corner";
            expect(alpha(through, static_cast<int>(32 + r - 2.5), 24) > 230 && alpha(through, static_cast<int>(32 + r + 2.5), 24) < 25) << std::format("t {} the edge at {:.1f}", t, r);
        }
        // A luminance matte: white lets the content through, black does not, grey half.
        const auto white = picture(render::MatteMode::luminance, 0.5, geom::Color::hex(0xffffff));
        const auto black = picture(render::MatteMode::luminance, 0.5, geom::Color::hex(0x000000));
        const auto grey = picture(render::MatteMode::luminance, 0.5, geom::Color::hex(0x808080));
        expect(alpha(white, 32, 24) == 255 && alpha(black, 32, 24) == 0);
        expect(std::abs(alpha(grey, 32, 24) - 128) <= 24) << alpha(grey, 32, 24);
    };

    "a text's letters under a sweeping range: each letter's style mixed by its weight, the window passing over all of them"_test = [] {
        constexpr std::size_t count = 10;
        std::vector<render::Glyph> glyphs(count);
        std::vector<std::uint64_t> keys(count);
        for (std::size_t i = 0; i < count; ++i) glyphs[i].id = static_cast<std::uint32_t>(i + 1), glyphs[i].position = {static_cast<float>(i * 8), 0}, keys[i] = i + 1;
        const render::GlyphStyle rest{};
        render::GlyphStyle lifted;
        lifted.transform = geom::Affine::translate(0, -6);
        lifted.opacity = 0.5f;
        std::vector<double> peak(count, 0);
        hanim::Motion<double> sweep(-0.2);
        sweep.tween_to(hanim::seconds{0}, 1.0, hanim::seconds{1}, hanim::ease::linear);
        sweep.tween_to(hanim::seconds{0.5}, -0.2, hanim::seconds{0.5}, hanim::ease::linear);  // back before it got through
        for (int step = 0; step <= 20; ++step) {
            const double t = step / 20.0;
            render::DisplayList list;
            list.draw_glyphs({1}, 12, {0, 20}, glyphs, render::Paint::solid(geom::Color::hex(0)));
            vis::style_glyph_range(list, 0, {.start = 0, .end = 0.3, .offset = sweep.value(hanim::seconds{t}), .shape = hanim::RangeShape::triangle}, keys, rest, lifted);
            const auto* run = std::get_if<render::DrawGlyphs>(&list.commands()[0]);
            expect(run != nullptr && run->styles.size() == count);
            if (!run || run->styles.size() != count) return;
            const auto weights = hanim::select({.start = 0, .end = 0.3, .offset = sweep.value(hanim::seconds{t}), .shape = hanim::RangeShape::triangle}, keys);
            for (std::size_t i = 0; i < count; ++i) {
                expect(std::abs(run->styles[i].opacity - (1 - 0.5 * weights[i])) < 1e-6) << std::format("t {} letter {}", t, i);
                expect(std::abs(run->styles[i].transform.f - (-6 * weights[i])) < 1e-5);
                peak[i] = std::max(peak[i], weights[i]);
            }
        }
        for (std::size_t i = 0; i < count; ++i) expect(peak[i] > 0 == (i < 7)) << std::format("letter {} reached: {}", i, peak[i]);  // the window turned back at offset 0.4: it reaches places below 0.7
        render::DisplayList plain;
        plain.draw_glyphs({1}, 12, {0, 20}, glyphs, render::Paint::solid(geom::Color::hex(0)));
        vis::style_glyph_range(plain, 0, {.start = 0.5, .end = 0.5}, keys, rest, lifted);
        const auto* untouched = std::get_if<render::DrawGlyphs>(&plain.commands()[0]);
        expect(untouched != nullptr && std::ranges::all_of(untouched->styles, [](const render::GlyphStyle& s) { return s.plain(); })) << "an empty window reaches none";
    };
}};
