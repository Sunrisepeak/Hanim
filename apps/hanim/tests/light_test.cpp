// The light of a film (EV9): a lamp colours what is near it and the air about it; points of light have an edge and a far
// side, spread out of the lens's focus, burst and go out, and are gathered again. Each from the pictures alone.
import std;
import hanim.studio;
import mrender.raster;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace studio = hanim::studio;

namespace {

studio::Studio opened(const std::string& text) {
    const auto document = hanim::document::read(text, studio::extensions());
    expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
    auto made = studio::Studio::open(*document);
    expect(fatal(made.has_value())) << (made ? "" : hanim::document::to_text(made.error()));
    return std::move(*made);
}
mrender::raster::Surface at(studio::Studio& film, double time, int width, int height) {
    mrender::raster::Surface out(width, height);
    const auto drawn = film.render(hanim::seconds(time), out);
    expect(fatal(drawn.has_value())) << (drawn ? "" : hanim::document::to_text(drawn.error()));
    return out;
}
struct Light {
    double red = 0, green = 0, blue = 0;
    [[nodiscard]] double all() const { return red + green + blue; }
};
// The light of a part of the picture, in levels added up.
Light light(const mrender::raster::Surface& picture, int left, int top, int right, int bottom) {
    Light out;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x) {
            const auto pixel = picture.at(x, y);
            out.red += pixel.r, out.green += pixel.g, out.blue += pixel.b;
        }
    return out;
}
// 200 × 200, a cloud in the middle of a black stage, four units off; `more` the other nodes, `camera` more of the camera.
std::string cloud(std::string_view of, std::string_view program, std::string_view more = "", std::string_view camera = "") {
    return std::format(R"({{"version": 1, "size": [200, 200], "background": "#000000", "objects": [], "program": {},
      "world": {{"camera": {{"at": [0, 0, 4], "look": [0, 0, 0], "fov": 50{}}}, "nodes": [{{"id": "dust", "mesh": {{"cloud": {{"count": 12000, "size": 0.03, "light": 0.2, {}}}}}}}{}]}}}})",
                       program, camera, of, more);
}
constexpr std::string_view still = R"({"do": "wait", "duration": 1})";

}  // namespace

static UTest cases{"hanim.studio.light", [] {
    "a lamp colours what is within its reach and the air about it; what is out of its reach stays as it was"_test = [] {
        const auto stage = [](std::string_view lamp) {
            return std::format(R"({{"version": 1, "size": [400, 100], "background": "#000000", "look": {{"air": {{"haze": 0.15}}}}, "program": {{"do": "wait", "duration": 1}}, "objects": [
              {{"id": "near", "shape": {{"rect": [20, 60]}}, "fill": "#c0c0c0", "at": [110, 50]}}, {{"id": "far", "shape": {{"rect": [20, 60]}}, "fill": "#c0c0c0", "at": [350, 50]}},
              {{"id": "lamp", "shape": {{"circle": 8}}, "fill": "#ff7a20", "at": [60, 50]{}}}]}})", lamp);
        };
        auto lit = opened(stage(R"(, "glow": 1.2, "reach": 140)"));
        const auto picture = at(lit, 0, 400, 100);
        const auto near = picture.at(110, 50), far = picture.at(350, 50), air = picture.at(60, 25);
        expect(near.r * 4 > near.b * 5) << std::format("the near bar in the lamp's colour: {} {} {}", near.r, near.g, near.b);
        expect(far.r == far.g && far.g == far.b && far.r > 180) << std::format("the far one as it was: {} {} {}", far.r, far.g, far.b);
        expect(air.r > 10 && air.r > air.b) << "the air above the lamp shows it";
        expect(!hanim::document::read(stage(R"(, "glow": 1.2)"), studio::extensions())) << "a glow with no reach is said";
    };

    "points near a lamp take on its light, on the side that faces it"_test = [] {
        const auto lamp = [](std::string_view reach) { return std::format(R"(, {{"id": "lamp", "mesh": {{"sphere": 0.05}}, "color": "#ff6a10", "glow": 6, "at": [1.5, 0, 0.4]{}}})", reach); };
        auto lit = opened(cloud(R"("color": "#1030ff", "form": {"sphere": 1})", still, lamp(R"(, "reach": 2)")));
        auto unlit = opened(cloud(R"("color": "#1030ff", "form": {"sphere": 1})", still, lamp("")));
        const auto with = at(lit, 0, 200, 200), without = at(unlit, 0, 200, 200);
        // The sphere is 54 pixels about the middle; the lamp stands 81 to the right.
        const double right = light(with, 125, 60, 150, 140).red - light(without, 125, 60, 150, 140).red, left = light(with, 50, 60, 75, 140).red - light(without, 50, 60, 75, 140).red;
        expect(right > 2000 && right > 10 * std::max(left, 1.0)) << std::format("red added on the lamp's side {}, on the other {}", right, left);
        // What is itself a light shows none of it.
        auto own = opened(cloud(R"("color": "#1030ff", "lamps": 0, "form": {"sphere": 1})", still, lamp(R"(, "reach": 2)")));
        expect(std::ranges::equal(std::as_bytes(at(own, 0, 200, 200).pixels()), std::as_bytes(without.pixels()))) << "with `lamps` 0, as if there were no lamp";
    };

    "a lamp may be the first of the nodes, or the only one: the sun beside it"_test = [] {
        auto alone = opened(R"({"version": 1, "size": [80, 80], "background": "#000000", "objects": [], "program": {"do": "wait", "duration": 1},
            "world": {"camera": {"at": [0, 0, 4], "look": [0, 0, 0]}, "nodes": [{"id": "lamp", "mesh": {"sphere": 0.3}, "color": "#ff6a10", "glow": 5, "reach": 3},
                      {"id": "floor", "mesh": {"box": [4, 0.05, 4]}, "color": "#404040", "at": [0, -0.8, 0]}]}})");
        const auto lit = light(at(alone, 0, 80, 80), 20, 56, 60, 76);
        expect(lit.red > 1.3 * lit.blue) << std::format("the floor under it takes its colour: {} {}", lit.red, lit.blue);
    };

    "a closed form's far side is behind it, and its edge is brighter than its face"_test = [] {
        auto depth = opened(cloud(R"("color": ["#ff0000", "#0000ff"], "along": [0, 0, 1], "rim": 0, "form": {"sphere": 1})", still));
        const Light middle = light(at(depth, 0, 200, 200), 80, 80, 120, 120);
        // A sixteenth of the light is a quarter to a third of the picture's number.
        expect(middle.blue > 3.5 * middle.red) << std::format("the near side blue {}, the far one red {}", middle.blue, middle.red);
        const auto edge_to_face = [&](std::string_view rim) {
            auto film = opened(cloud(std::format(R"("color": "#ffffff", "rim": {}, "form": {{"sphere": 1}})", rim), still));
            const auto picture = at(film, 0, 200, 200);
            return light(picture, 146, 90, 154, 110).all() / light(picture, 90, 90, 98, 110).all();
        };
        expect(edge_to_face("0.9") > 1.5 * edge_to_face("0")) << "the rim's share";
    };

    "out of the lens's focus, as much light over a wider place"_test = [] {
        const auto seen = [](std::string_view focus) {
            auto film = opened(cloud(R"("color": "#ffffff", "count": 1, "size": 0.05, "light": 0.8, "vary": 0, "form": {"ball": 0.001})", still, "", focus));
            const auto picture = at(film, 0, 200, 200);
            int lit = 0, brightest = 0;
            for (int y = 0; y < 200; ++y)
                for (int x = 0; x < 200; ++x) lit += picture.at(x, y).r > 2, brightest = std::max<int>(brightest, picture.at(x, y).r);
            return std::pair{lit, brightest};
        };
        const auto [sharp, bright] = seen(R"(, "focus": [0, 0, 0], "aperture": 0.2)");
        const auto [wide, faint] = seen(R"(, "focus": [0, 0, 2.5], "aperture": 0.2)");
        expect(wide > 3 * sharp && faint < bright) << std::format("{} pixels at most {} in focus, {} at most {} out of it", sharp, bright, wide, faint);
    };

    "a burst goes out from where it is struck, falls and is gone; the next form gathers the points; any moment the same however it is reached"_test = [] {
        auto film = opened(cloud(R"("color": "#4080ff", "form": {"sphere": 0.6})",
                                 R"({"do": "sequence", "items": [{"do": "wait", "duration": 0.5}, {"do": "burst", "node": "dust", "from": [0.6, 0, 0], "speed": [2, 1], "gravity": 3, "color": "#ff7a20", "duration": 1},
                                    {"do": "flow_to", "node": "dust", "form": {"torus": [0.8, 0.2]}, "duration": 0.8}]})"));
        const auto whole = at(film, 0.4, 200, 200), out = at(film, 0.8, 200, 200), gone = at(film, 1.499, 200, 200), again = at(film, 2.3, 200, 200);
        const auto beyond = [](const mrender::raster::Surface& picture) { return light(picture, 0, 0, 200, 200).all() - light(picture, 60, 60, 140, 140).all(); };
        expect(beyond(whole) < 200 && beyond(out) > 5000) << std::format("outside the ball {} before, {} on their way", beyond(whole), beyond(out));
        expect(light(out, 0, 0, 200, 200).red > light(out, 0, 0, 200, 200).blue) << "in the burst's colour";
        expect(light(gone, 0, 0, 200, 200).all() < 0.02 * light(whole, 0, 0, 200, 200).all()) << "gone at its end";
        expect(light(again, 0, 0, 200, 200).all() > 0.5 * light(whole, 0, 0, 200, 200).all()) << "gathered into the ring";
        const auto back = at(film, 0.8, 200, 200);
        expect(std::ranges::equal(std::as_bytes(out.pixels()), std::as_bytes(back.pixels()))) << "sought back, the same bytes";
    };

    "light that falls off slowly in the dark shows no bands: patch by patch it falls evenly, though a level is twenty pixels wide"_test = [] {
        // Twelve levels of blue over 256 pixels. In bands, patches of 16 pixels would stand still and step by turns.
        auto film = opened(R"({"version": 1, "size": [512, 64], "background": ["#06070c", "#000000"], "objects": [{"id": "a", "shape": {"circle": 1}, "fill": "#000", "hidden": true, "at": [0, 0]}], "program": {"do": "wait", "duration": 1}})");
        const auto picture = at(film, 0, 512, 64);
        std::vector<double> falls;
        const auto mean = [&](int left) { return light(picture, left, 0, left + 16, 64).blue / (16 * 64); };
        for (int left = 272; left + 32 <= 464; left += 16) falls.push_back(mean(left) - mean(left + 16));
        double uneven = 0;
        for (std::size_t index = 1; index < falls.size(); ++index) uneven = std::max(uneven, std::abs(falls[index] - falls[index - 1]));
        expect(uneven < 0.2) << "from patch to patch the fall changes by " << uneven << " of a level";
    };

    "a ring's near side stands before its far one: where it does, at the two ends of the hole, it is dimmer than the ring's own edge"_test = [] {
        auto film = opened(R"json({"version": 1, "size": [400, 200], "background": "#000000", "objects": [], "world": {"camera": {"at": [0, 1.4, 4], "look": [0, 0, 0], "fov": 40}, "nodes": [
            {"id": "ring", "mesh": {"cloud": {"count": 60000, "size": 0.012, "light": 0.3, "color": ["#ffffff", "#ffffff"], "form": {"torus": [1, 0.32]}}}}]}, "program": {"do": "wait", "duration": 1}})json");
        const auto picture = at(film, 0, 400, 200);
        // The brightest patch of the outer edge, right and left.
        double edge = 0;
        for (int y = 0; y + 8 <= 200; y += 4)
            for (int x = 0; x + 8 <= 400; x += 4)
                if (std::abs(x + 4 - 200) > 70) edge = std::max(edge, light(picture, x, y, x + 8, y + 8).all());
        // Two layers of light there, one shining through the other, were a quarter brighter than any edge.
        for (const int left : {156, 236}) {
            const double overlap = light(picture, left, 99, left + 8, 107).all();
            expect(overlap > 0 && overlap < edge) << overlap / edge;
        }
    };

    "a look by its name is one look; the rest changed from it"_test = [] {
        const auto of = [](std::string_view look) {
            return hanim::document::read(std::format(R"({{"version": 1, "objects": [{{"id": "a", "shape": {{"circle": 4}}, "fill": "#fff"}}], "look": {}, "program": {{"do": "wait", "duration": 1}}}})", look), studio::extensions());
        };
        const auto night = of(R"("night")"), changed = of(R"({"like": "night", "vignette": 0})");
        expect(fatal(night && changed));
        expect(night->look.bloom_radius > 0 && night->look.shutter && night->look.haze > 0 && night->look.vignette > 0);
        expect(changed->look.bloom_radius == night->look.bloom_radius && changed->look.vignette == 0);
        expect(!of(R"("noir")")) << "no such look";
    };
}};
