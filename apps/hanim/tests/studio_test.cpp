// The animation tool as an Agent uses it: a document read whole (every
// problem where it is), opened through hanim.control, sampled at moments in
// any order the same each time, and drawn — the ball's whole course checked
// in its numbers and its pixels, not only its ends.
import std;
import hanim.studio;
import mrender.vector.svg;
import mlibs.image;
import mlibs.image.gif;
import mlibs.lottie;
import mlibs.json;
import mcpplibs.os;
import mcpplibs.mtest;
import mlibs.quote;

using namespace mcpplibs::mtest;
namespace studio = hanim::studio;

namespace {
std::string example() {
    std::ifstream in(std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "examples" /
                         "bounce.animation.xdef.json",
                     std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
const studio::ObjectState& find(const std::vector<studio::ObjectState>& states, std::string_view id) {
    return *std::ranges::find(states, id, &studio::ObjectState::id);
}
bool says(const hanim::document::Problems& problems, std::string_view where, std::string_view text) {
    return std::ranges::any_of(problems, [&](const auto& p) { return p.where == where && p.text.find(text) != std::string::npos; });
}
std::string linked_example(std::string_view name) {
    std::ifstream in(std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "examples" / std::format("{}.animation.xdef.json", name),
                     std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
// A rounded card 200 × 120 (corner 28) about the middle of a 320 × 200 stage, and a disc of radius 44 that goes
// across it in one second: what `how` makes of them, and how far a point is outside it, from the shapes themselves.
std::string live_window(std::string_view how) {
    return std::format(R"json({{"version": 1, "size": [320, 200], "background": "#000000", "objects": [
        {{"id": "card", "shape": {{"rect": {{"size": [200, 120], "radius": 28}}}}, "fill": "#ffffff", "at": [160, 100]}},
        {{"id": "lens", "shape": {{"circle": 44}}, "fill": "#ffffff", "at": [40, 100]}},
        {{"id": "window", "shape": {{"combine": {{"how": "{}", "of": ["card", "lens"]}}}}, "fill": "#ffffff"}}],
      "program": {{"do": "move_to", "object": "lens", "to": [280, 100], "duration": 1, "ease": "linear"}}}})json", how);
}
double outside(std::string_view how, double time, double x, double y) {
    const double across = std::abs(x - 160) - (100 - 28), down = std::abs(y - 100) - (60 - 28);
    const double card = std::hypot(std::max(across, 0.0), std::max(down, 0.0)) + std::min(std::max(across, down), 0.0) - 28;
    const double lens = std::hypot(x - (40 + 240 * time), y - 100) - 44;
    if (how == "unite") return std::min(card, lens);
    if (how == "subtract") return std::max(card, -lens);
    if (how == "intersect") return std::max(card, lens);
    return std::max(std::min(card, lens), -std::max(card, lens));
}
// A world of `nodes` seen by `camera`, `program` played: opened beside the examples (their mannequin is there).
std::expected<studio::Studio, hanim::document::Problems> filmed(std::string_view camera, std::string_view nodes, std::string_view program) {
    auto document = hanim::document::read(std::format(R"json({{"version": 1, "size": [320, 200], "background": "#000000", "objects": [],
        "world": {{"camera": {}, "nodes": [{}]}}, "program": {}}})json", camera, nodes, program), studio::extensions());
    if (!document) return std::unexpected(std::move(document.error()));
    document->directory = std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "examples";
    return studio::Studio::open(*document);
}
double apart(const hanim::Vec3& one, const hanim::Vec3& other) { return std::hypot(one.x - other.x, one.y - other.y, one.z - other.z); }
// How far the camera's way ahead is from the way to `what`: 0 when it looks straight at it.
double off_aim(const hanim::CameraPose& pose, const hanim::Vec3& what) {
    const hanim::Vec3 ahead = pose.forward(), to{what.x - pose.eye.x, what.y - pose.eye.y, what.z - pose.eye.z};
    const double far = std::hypot(to.x, to.y, to.z);
    return apart(ahead, {to.x / far, to.y / far, to.z / far});
}
// A directory of its own for a case's files.
std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / std::format("hanim-{}", name);
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    return directory;
}
// A picture `width` × `height`, each column of the colour `of` says.
mlibs::image::Image painted(int width, int height, const std::function<std::array<std::uint8_t, 3>(int x)>& of) {
    mlibs::image::Image made{.width = width, .height = height, .rgba = std::vector<std::uint8_t>(static_cast<std::size_t>(width) * height * 4)};
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const auto colour = of(x);
            const auto row = made.row(y);
            std::copy_n(colour.begin(), 3, row.begin() + x * 4);
            row[static_cast<std::size_t>(x) * 4 + 3] = 255;
        }
    return made;
}
using Pixels = std::vector<std::array<int, 3>>;
// The stage at `time`, a unit `scale` pixels: every pixel's red, green, blue, a row after a row.
Pixels drawn_at(studio::Studio& stage, double time, float scale = 1) {
    const auto& document = stage.document();
    mrender::raster::Surface surface(static_cast<int>(document.width * scale), static_cast<int>(document.height * scale));
    const auto done = stage.render(hanim::seconds(time), surface, {.scale = scale});
    expect(fatal(done.has_value())) << (done ? "" : hanim::document::to_text(done.error()));
    Pixels out;
    for (int y = 0; y < surface.height(); ++y)
        for (int x = 0; x < surface.width(); ++x) out.push_back({surface.row(y)[x].r, surface.row(y)[x].g, surface.row(y)[x].b});
    return out;
}
bool near(std::array<int, 3> pixel, int red, int green, int blue, int by = 2) {
    return std::abs(pixel[0] - red) <= by && std::abs(pixel[1] - green) <= by && std::abs(pixel[2] - blue) <= by;
}
// A picture of `shows` in a box 100 × 100 about the middle of a black stage 200 × 200, `program` played.
std::string screen(std::string_view shows, std::string_view program, std::string_view more = "") {
    return std::format(R"json({{"version": 1, "size": [200, 200], "background": "#000000",
        "objects": [{{"id": "screen", "shape": {{"picture": {{{}, "size": [100, 100]}}}}, "at": [100, 100]{}}}], "program": {}}})json", shows, more, program);
}
std::expected<studio::Studio, hanim::document::Problems> opened_in(const std::filesystem::path& directory, std::string_view text) {
    return studio::Studio::open(text, directory);
}
// An animation with a world, a look and a moving node: what a picture shows with all of it.
constexpr std::string_view lit = R"json({"version": 1, "size": [160, 100], "background": "#101830",
    "objects": [{"id": "mark", "shape": {"circle": 9}, "fill": "#ffd23d", "at": [20, 80], "glow": 1, "reach": 60}],
    "look": {"bloom": {"threshold": 0.6, "radius": 6, "strength": 0.8}},
    "world": {"camera": {"at": [0, 0.5, 3], "look": [0, 0, 0], "fov": 40}, "nodes": [{"id": "ball", "mesh": {"sphere": 0.4}, "color": "#ff6b6b", "at": [-0.8, 0, 0]}]},
    "program": {"do": "place_to", "node": "ball", "to": [0.8, 0, 0], "duration": 2, "ease": "linear"}})json";
}  // namespace

UTest cases{"hanim.studio", [] {

    "a picture of a file fills its box, centred, cut to its corner, and fades as any object"_test = [] {
        const auto directory = fresh("picture-still");
        const auto halves = painted(200, 100, [](int x) { return x < 100 ? std::array<std::uint8_t, 3>{255, 0, 0} : std::array<std::uint8_t, 3>{0, 255, 0}; });
        expect(fatal(mlibs::image::save_png(directory / "halves.png", mlibs::image::view(halves)).has_value()));
        auto stage = opened_in(directory, screen(R"("file": "halves.png", "radius": 20)", R"({"do": "fade_to", "object": "screen", "opacity": 0.5, "duration": 1, "ease": "linear"})"));
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const Pixels start = drawn_at(*stage, 0);
        const auto at = [](const Pixels& pixels, int x, int y) { return pixels[static_cast<std::size_t>(y) * 200 + static_cast<std::size_t>(x)]; };
        // As large as covers the box: 100 of the picture's columns at its middle, its red half left, its green right.
        expect(near(at(start, 80, 100), 255, 0, 0) && near(at(start, 120, 100), 0, 255, 0)) << at(start, 80, 100)[0] << " " << at(start, 120, 100)[1];
        expect(near(at(start, 40, 100), 0, 0, 0) && near(at(start, 160, 100), 0, 0, 0)) << "nothing outside its box";
        expect(near(at(start, 52, 52), 0, 0, 0) && near(at(start, 62, 62), 255, 0, 0)) << "cut to its corner of 20";
        const Pixels faded = drawn_at(*stage, 1);
        expect(near(at(faded, 80, 100), 128, 0, 0) && near(at(faded, 120, 100), 0, 128, 0)) << at(faded, 80, 100)[0];
        expect(!stage->display(hanim::seconds(0)).has_value()) << "its vectors are not the whole of it";
        expect(!stage->baked(hanim::seconds(0)).has_value()) << "Lottie does not carry it";
    };

    "a moving file shows the frame of its moment, held at its end or looping, the same in any order"_test = [] {
        const auto directory = fresh("picture-moving");
        std::vector<mlibs::image::Image> frames;
        for (const auto& colour : {std::array<std::uint8_t, 3>{255, 0, 0}, {0, 255, 0}, {0, 0, 255}}) frames.push_back(painted(64, 64, [colour](int) { return colour; }));
        std::vector<mlibs::image::View> views;
        for (const auto& frame : frames) views.push_back(mlibs::image::view(frame));
        expect(fatal(mlibs::image::save_apng(directory / "three.png", views, {.delay_num = 1, .delay_den = 2}).has_value()));
        expect(fatal(mlibs::image::save_animated_webp(directory / "three.webp", views, {.delay_num = 1, .delay_den = 2, .lossless = true}).has_value()));
        constexpr std::string_view waits = R"({"do": "wait", "duration": 3})";
        const auto middle = [](studio::Studio& stage, double time) { return drawn_at(stage, time)[100 * 200 + 100]; };
        for (const std::string_view file : {"three.png", "three.webp"}) {
            auto once = opened_in(directory, screen(std::format(R"("file": "{}")", file), waits));
            expect(fatal(once.has_value())) << (once ? "" : hanim::document::to_text(once.error()));
            expect(near(middle(*once, 0.25), 255, 0, 0) && near(middle(*once, 0.75), 0, 255, 0) && near(middle(*once, 1.25), 0, 0, 255)) << file;
            expect(near(middle(*once, 2.5), 0, 0, 255)) << file << ": held at its end";
            const Pixels late = drawn_at(*once, 2.5), early = drawn_at(*once, 0.25);
            expect(drawn_at(*once, 2.5) == late && drawn_at(*once, 0.25) == early) << file << ": sought back and forth, the same pixels";
        }
        auto loop = opened_in(directory, screen(R"("file": "three.png", "loop": true)", waits));
        expect(fatal(loop.has_value()));
        expect(near(middle(*loop, 1.75), 255, 0, 0) && near(middle(*loop, 2.25), 0, 255, 0)) << "1.5 s, then again";
        auto held = opened_in(directory, screen(R"("file": "three.png", "start": 0.75, "speed": 0)", waits));
        expect(fatal(held.has_value()));
        expect(near(middle(*held, 0), 0, 255, 0) && near(middle(*held, 2.9), 0, 255, 0)) << "speed 0 holds the frame at `start`";
    };

    "an animation inside is drawn with its own world and look, at the size it is seen, at its own moment"_test = [] {
        auto inside = opened_in({}, lit);
        expect(fatal(inside.has_value())) << (inside ? "" : hanim::document::to_text(inside.error()));
        // A box of the inner stage's own size at the corner of a black stage: the inner film's pixels, at any scale of the outer.
        const std::string outer = std::format(R"json({{"version": 1, "size": [320, 200], "background": "#000000",
            "objects": [{{"id": "screen", "shape": {{"picture": {{"size": [160, 100], "start": 0.5, "animation": {}}}}}, "at": [80, 50]}}],
            "program": {{"do": "wait", "duration": 2}}}})json", lit);
        auto stage = studio::Studio::open(outer, {});
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        for (const auto& [time, scale] : {std::pair{0.0, 1.0f}, std::pair{1.0, 1.0f}, std::pair{0.5, 2.0f}, std::pair{0.0, 1.0f}}) {
            const Pixels whole = drawn_at(*stage, time, scale), own = drawn_at(*inside, time + 0.5, scale);
            const int across = static_cast<int>(160 * scale), down = static_cast<int>(100 * scale);
            int apart = 0;
            for (int y = 0; y < down; ++y)
                for (int x = 0; x < across; ++x)
                    for (std::size_t part = 0; part < 3; ++part)
                        apart = std::max(apart, std::abs(whole[static_cast<std::size_t>(y) * 320 * static_cast<std::size_t>(scale) + static_cast<std::size_t>(x)][part] -
                                                         own[static_cast<std::size_t>(y) * static_cast<std::size_t>(across) + static_cast<std::size_t>(x)][part]));
            expect(apart <= 1) << "at " << time << " × " << scale << ": " << apart;
            expect(near(whole.back(), 0, 0, 0)) << "beside it, the outer stage";
        }
        expect(drawn_at(*inside, 0.5) != drawn_at(*inside, 1.5)) << "and what it shows does move";
    };

    "a picture's moment: its start and speed, held at its ends, or round"_test = [] {
        using hanim::document::PictureSpec;
        const auto moment = [](PictureSpec picture, double time, double duration) { return hanim::document::picture_moment(picture, time, duration); };
        const double endless = std::numeric_limits<double>::infinity();
        expect(moment({}, 0.5, 2) == 0.5 && moment({}, 3, 2) == 2 && moment({.start = 1, .speed = -1}, 3, 2) == 0);
        expect(moment({.loop = true}, 2.5, 2) == 0.5 && moment({.speed = -1, .loop = true}, 0.5, 2) == 1.5);
        expect(moment({.start = 0.25, .speed = 2}, 1, endless) == 2.25 && moment({}, 4, 0) == 0);
    };

    "a picture that cannot be shown is refused where it says it"_test = [] {
        const auto directory = fresh("picture-refused");
        expect(fatal(mcpplibs::os::fs::write(directory / "note.png", "not a picture").has_value()));
        const auto problems = [&](std::string_view text) {
            auto stage = opened_in(directory, text);
            return stage ? hanim::document::Problems{} : stage.error();
        };
        constexpr std::string_view waits = R"({"do": "wait", "duration": 1})";
        const std::string shape = "/objects/0/shape/picture";
        expect(says(problems(screen(R"("start": 0)", waits)), shape, "\"file\"")) << "neither a file nor an animation";
        expect(says(problems(screen(R"("file": "../a.png")", waits)), shape + "/file", "beside the document"));
        expect(says(problems(screen(R"("file": "none.png")", waits)), shape + "/file", "cannot be read"));
        expect(says(problems(screen(R"("file": "note.png")", waits)), shape + "/file", "not a PNG"));
        expect(says(problems(screen(R"("file": "note.png")", waits, R"(, "fill": "#fff")")), "/objects/0/fill", "its own colour"));
        expect(says(problems(screen(R"("file": "note.png")", R"({"do": "fill_to", "object": "screen", "color": "#fff"})")), "/program", "not filled or morphed"));
        const std::string wrong = R"json("animation": {"version": 1, "objects": [{"id": "a", "shape": {"circle": 9}, "fill": "#fff"}], "program": {"do": "nope"}})json";
        const auto within = problems(screen(wrong, waits));
        expect(std::ranges::any_of(within, [&](const auto& one) { return one.where.starts_with(shape + "/animation/program"); })) << hanim::document::to_text(within);
        std::string nested = R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": 9}, "fill": "#fff"}], "program": {"do": "wait", "duration": 1}})json";
        for (int deep = 0; deep < 5; ++deep) nested = screen(std::format(R"("animation": {})", nested), waits);
        const auto too_deep = problems(nested);
        expect(std::ranges::any_of(too_deep, [](const auto& one) { return one.text.contains("4 deep"); })) << hanim::document::to_text(too_deep);
        // A reader without the studio's extensions, and a page's player, refuse it by name.
        const std::string one = screen(R"("file": "note.png")", waits);
        const auto plain = hanim::document::read(one, {});
        expect(!plain.has_value() && says(plain.error(), shape, "hanim.studio"));
        const auto read = hanim::document::read(one, studio::extensions());
        expect(fatal(read.has_value()));
        const auto player = hanim::document::Player::open(*read);
        expect(!player.has_value() && says(player.error(), "/objects/0/shape", "hanim.studio"));
    };

    "inside a sheet going across: one picture left of its edge and another right of it, sought in any order"_test = [] {
        auto stage = opened_in({}, R"json({"version": 1, "size": [200, 100], "background": "#000000", "objects": [
            {"id": "under", "shape": {"rect": [200, 100]}, "fill": "#ff0000", "at": [100, 50]},
            {"id": "sheet", "shape": {"rect": [200, 100]}, "at": [-100, 50]},
            {"id": "over", "shape": {"rect": [200, 100]}, "fill": "#0000ff", "at": [100, 50], "inside": "sheet"}],
          "program": {"do": "move_to", "object": "sheet", "to": [100, 50], "duration": 1, "ease": "linear"}})json");
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto at = [](const Pixels& pixels, int x) { return pixels[static_cast<std::size_t>(50 * 200 + x)]; };
        std::vector<Pixels> played;
        for (const double time : {0.25, 0.5, 0.75}) {
            played.push_back(drawn_at(*stage, time));
            const int edge = static_cast<int>(200 * time);
            expect(near(at(played.back(), 10), 0, 0, 255) && near(at(played.back(), edge - 2), 0, 0, 255)) << time << ": the sheet's side";
            expect(near(at(played.back(), edge + 2), 255, 0, 0) && near(at(played.back(), 195), 255, 0, 0)) << time << ": beyond its edge";
            mrender::raster::Surface surface(200, 100);
            expect(stage->render(hanim::seconds(time), surface, {.objects = true}).has_value());
            expect(stage->object_at(10, 50, 200) == std::optional<std::size_t>(2)) << "what is seen there names its object";
            expect(stage->object_at(edge + 20, 50, 200) == std::optional<std::size_t>(0)) << "and what is cut away names nothing of its own";
        }
        expect(drawn_at(*stage, 0.75) == played[2] && drawn_at(*stage, 0.25) == played[0] && drawn_at(*stage, 0.5) == played[1]);
    };

    "inside a circle, inside what is inside another, inside a word's letters; a hidden one only cuts"_test = [] {
        const auto made = [](std::string_view objects) {
            auto stage = opened_in({}, std::format(R"json({{"version": 1, "size": [200, 100], "background": "#000000", "objects": [{}],
                "program": {{"do": "wait", "duration": 1}}}})json", objects));
            expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
            return drawn_at(*stage, 0.5);
        };
        const auto at = [](const Pixels& pixels, int x, int y) { return pixels[static_cast<std::size_t>(y * 200 + x)]; };
        constexpr std::string_view bar = R"json({"id": "bar", "shape": {"rect": [40, 100]}, "fill": "#ffffff", "at": [50, 50], "inside": "lens"})json";
        const Pixels circle = made(std::format(R"json({{"id": "lens", "shape": {{"circle": 30}}, "fill": "#ff0000", "at": [60, 50], "hidden": true}}, {})json", bar));
        expect(near(at(circle, 45, 50), 255, 255, 255) && near(at(circle, 65, 50), 255, 255, 255)) << "within its radius";
        expect(near(at(circle, 60, 90), 0, 0, 0) && near(at(circle, 34, 75), 0, 0, 0)) << "beyond it";
        expect(near(at(circle, 80, 50), 0, 0, 0)) << "and the hidden one's own paint never seen";
        expect(std::ranges::any_of(circle, [](const auto& pixel) { return pixel[0] > 20 && pixel[0] < 235; })) << "an edge is covered in part";
        const Pixels chain = made(std::format(R"json({{"id": "half", "shape": {{"rect": [200, 100]}}, "at": [-40, 50]}},
            {{"id": "lens", "shape": {{"circle": 30}}, "at": [60, 50], "inside": "half"}}, {})json", bar));
        expect(near(at(chain, 45, 50), 255, 255, 255) && near(at(chain, 65, 50), 0, 0, 0)) << "inside both";
        const Pixels word = made(R"json({"id": "word", "shape": {"text": {"text": "HH", "size": 90, "weight": 900, "split": "letters"}}, "at": [100, 50]},
            {"id": "film", "shape": {"rect": [200, 100]}, "fill": "#ffffff", "at": [100, 50], "inside": "word"})json");
        const auto white = [&](int from, int to) {
            int count = 0;
            for (int y = 0; y < 100; ++y)
                for (int x = from; x < to; ++x) count += near(at(word, x, y), 255, 255, 255);
            return count;
        };
        expect(white(0, 100) > 300 && white(100, 200) > 300 && white(0, 200) < 8000) << "within each letter: " << white(0, 100) << " " << white(100, 200);
        const Pixels formula = made(R"json({"id": "f", "shape": {"formula": {"latex": "x", "size": 120}}, "at": [60, 80]},
            {"id": "film", "shape": {"rect": [200, 100]}, "fill": "#ff0000", "at": [100, 50], "inside": "f"})json");
        expect(std::ranges::all_of(formula, [](const auto& pixel) { return pixel[1] == 0 && pixel[2] == 0; }) && std::ranges::any_of(formula, [](const auto& pixel) { return pixel[0] > 200; }))
            << "a formula with no fill is an outline: none of its ink";
    };

    "what cannot be inside is refused where it says it; SVG writes the clip and Lottie does not take it"_test = [] {
        const auto problems = [](std::string_view objects) {
            auto stage = opened_in({}, std::format(R"json({{"version": 1, "size": [200, 100], "objects": [{}], "program": {{"do": "wait", "duration": 1}}}})json", objects));
            return stage ? hanim::document::Problems{} : stage.error();
        };
        const auto ring = problems(R"json({"id": "a", "shape": {"circle": 9}, "fill": "#fff", "inside": "b"}, {"id": "b", "shape": {"circle": 9}, "fill": "#fff", "inside": "a"})json");
        expect(says(ring, "/objects/0/inside", "a inside b inside a")) << hanim::document::to_text(ring);
        const auto missing = problems(R"json({"id": "lens", "shape": {"circle": 9}, "fill": "#fff"}, {"id": "a", "shape": {"circle": 9}, "fill": "#fff", "inside": "lenz"})json");
        expect(says(missing, "/objects/1/inside", "`lens`")) << hanim::document::to_text(missing);
        const auto line = problems(R"json({"id": "l", "shape": {"line": [[0, 0], [9, 9]]}, "stroke": {"color": "#fff"}}, {"id": "a", "shape": {"circle": 9}, "fill": "#fff", "inside": "l"})json");
        expect(says(line, "/objects/1/inside", "no inside")) << hanim::document::to_text(line);
        const auto unpainted = problems(R"json({"id": "a", "shape": {"circle": 9}})json");
        expect(says(unpainted, "/objects/0", "may have neither")) << hanim::document::to_text(unpainted);
        const std::string clipped = R"json({"version": 1, "size": [200, 100], "objects": [{"id": "lens", "shape": {"circle": 30}, "at": [60, 50]},
            {"id": "bar", "shape": {"rect": [40, 100]}, "fill": "#ffffff", "at": [50, 50], "inside": "lens"}], "program": {"do": "wait", "duration": 1}})json";
        const auto plain = hanim::document::read(clipped, {});
        expect(!plain.has_value() && says(plain.error(), "/objects/1/inside", "hanim.studio"));
        auto stage = opened_in({}, clipped);
        expect(fatal(stage.has_value()));
        mrender::raster::Surface surface(200, 100);
        expect(stage->render(hanim::seconds(0), surface, {.objects = true}).has_value());
        expect(stage->object_at(45, 50, 200) == std::optional<std::size_t>(1) && !stage->object_at(80, 50, 200)) << "an outline with no paint names no pixel";
        const auto list = stage->display(hanim::seconds(0));
        expect(fatal(list.has_value()));
        const auto picture = mrender::svg::write(**list, {}, {.view = {0, 0, 200, 100}});
        expect(picture.has_value() && picture->text.contains("clip-path")) << (picture ? picture->text : picture.error());
        const auto lottie = stage->baked(hanim::seconds(0));
        expect(!lottie.has_value() && says(lottie.error(), "/objects/1/inside", "Lottie"));
    };

    "a hidden object is seen from its first step's beginning to its last's end; what is inside it is cut by it all the while"_test = [] {
        auto stage = opened_in({}, R"json({"version": 1, "size": [200, 100], "background": "#000000", "objects": [
            {"id": "ghost", "shape": {"rect": [20, 40]}, "fill": "#ff0000", "at": [20, 50], "hidden": true},
            {"id": "sheet", "shape": {"rect": [40, 80]}, "fill": "#00ff00", "at": [100, 40], "hidden": true},
            {"id": "bar", "shape": {"rect": [200, 10]}, "fill": "#0000ff", "at": [100, 75], "inside": "sheet"}],
          "program": {"do": "sequence", "items": [{"do": "wait", "duration": 1}, {"do": "parallel", "items": [
              {"do": "move_to", "object": "ghost", "to": [180, 50], "duration": 1, "ease": "linear"},
              {"do": "move_to", "object": "sheet", "to": [140, 40], "duration": 1, "ease": "linear"}]}, {"do": "wait", "duration": 1}]}})json");
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto at = [](const Pixels& pixels, int x, int y) { return pixels[static_cast<std::size_t>(y * 200 + x)]; };
        const auto seen = [&](double time) {
            const auto states = stage->state(hanim::seconds(time));
            expect(fatal(states.has_value()));
            return find(*states, "ghost").drawn;
        };
        expect(!seen(0.5) && seen(1) && seen(1.5) && seen(2) && !seen(2.5));
        const Pixels before = drawn_at(*stage, 0.5), during = drawn_at(*stage, 1.5), after = drawn_at(*stage, 2.5);
        expect(near(at(before, 20, 50), 0, 0, 0) && near(at(before, 100, 30), 0, 0, 0)) << "nothing of either before its step";
        expect(near(at(during, 95, 50), 255, 0, 0) && near(at(during, 130, 30), 0, 255, 0)) << "both while it runs";
        expect(near(at(after, 180, 50), 0, 0, 0) && near(at(after, 140, 30), 0, 0, 0)) << "nothing after it";
        expect(near(at(before, 100, 75), 0, 0, 255) && near(at(before, 140, 75), 0, 0, 0) && near(at(after, 140, 75), 0, 0, 255) && near(at(after, 100, 75), 0, 0, 0))
            << "cut by where the sheet is, seen or not";
    };

    "a mono face sets every letter as wide as every other"_test = [] {
        auto stage = opened_in({}, R"json({"version": 1, "size": [400, 300], "objects": [
            {"id": "narrow", "shape": {"text": {"text": "|il|", "size": 60, "face": "mono"}}, "fill": "#fff", "at": [200, 60]},
            {"id": "wide", "shape": {"text": {"text": "|WM|", "size": 60, "face": "mono"}}, "fill": "#fff", "at": [200, 150]},
            {"id": "plain", "shape": {"text": {"text": "|il|", "size": 60}}, "fill": "#fff", "at": [200, 240]},
            {"id": "broad", "shape": {"text": {"text": "|WM|", "size": 60}}, "fill": "#fff", "at": [200, 270]}],
          "program": {"do": "wait", "duration": 1}})json");
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto states = stage->state(hanim::seconds(0));
        expect(fatal(states.has_value()));
        const auto wide = [&](std::string_view id) { return find(*states, id).high.x - find(*states, id).low.x; };
        expect(std::abs(wide("narrow") - wide("wide")) < 0.05) << wide("narrow") << " " << wide("wide");
        expect(wide("broad") - wide("plain") > 20) << "and the face said none is not: " << wide("plain") << " " << wide("broad");
        const auto wrong = hanim::document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"text": {"text": "x", "face": "serif"}}, "fill": "#fff"}],
            "program": {"do": "wait", "duration": 1}})json", studio::extensions());
        expect(!wrong.has_value() && says(wrong.error(), "/objects/0/shape/text/face", "mono"));
    };

    "a camera follows a node as it is at each moment, late by its lag, and is a function of the time"_test = [] {
        auto stage = filmed(R"json({"at": {"node": "runner", "plus": [0, 1, 5]}, "look": {"node": "runner", "plus": [0, 1, 0]}, "fov": 40})json",
                            R"json({"id": "runner", "mesh": {"sphere": 0.2}})json",
                            R"json({"do": "parallel", "items": [{"do": "place_to", "node": "runner", "to": [4, 0, 0], "duration": 4, "ease": "linear"},
                                {"do": "sequence", "items": [{"do": "wait", "duration": 2}, {"do": "camera_to", "at": {"node": "runner", "plus": [0, 1, 5], "lag": 0.5}, "roll": 10, "duration": 1, "ease": "linear"},
                                                             {"do": "wait", "duration": 0.5}, {"do": "camera_orbit", "around": {"node": "runner"}, "radius": 3, "turn": 90, "duration": 0.5, "ease": "linear"}]}]})json");
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        std::map<double, hanim::CameraPose> played;
        for (const double time : {0.0, 0.5, 1.5, 2.5, 3.25, 4.0}) played.emplace(time, stage->camera(hanim::seconds(time)));
        for (const double time : {0.0, 0.5, 1.5}) {
            expect(apart(played.at(time).eye, {time, 1, 5}) < 1e-5) << "beside it: " << time << ": " << played.at(time).eye.x;
            expect(off_aim(played.at(time), {time, 1, 0}) < 1e-5) << "looking at it: " << time;
        }
        // Half way into coming late: between where it is and where it was half a second ago; then late by that all along.
        expect(std::abs(played.at(2.5).eye.x - 2.25) < 1e-5) << played.at(2.5).eye.x;
        expect(std::abs(played.at(3.25).eye.x - 2.75) < 1e-5) << "where it was half a second before: " << played.at(3.25).eye.x;
        // Leaning ten degrees: the camera's right goes down.
        const auto view = played.at(3.25).view();
        expect(std::abs(std::atan2(view.at(0, 1), view.at(0, 0)) - 10 * std::numbers::pi / 180) < 1e-4) << std::atan2(view.at(0, 1), view.at(0, 0));
        // At the end of its turn about it: a quarter round from before it, three off.
        expect(apart(played.at(4.0).eye, {7, 0, 0}) < 1e-4) << played.at(4.0).eye.x << ", " << played.at(4.0).eye.z;
        for (const double time : {3.25, 0.5, 4.0, 1.5, 2.5, 0.0}) {
            const hanim::CameraPose again = stage->camera(hanim::seconds(time));
            expect(again.eye.x == played.at(time).eye.x && again.eye.z == played.at(time).eye.z && again.orientation == played.at(time).orientation) << "sought as played: " << time;
        }
        // Asking the camera leaves the scene as it was: the picture is the same asked for before or after.
        mrender::raster::Surface before(320, 200), after(320, 200);
        expect(stage->render(hanim::seconds(3.0), before).has_value());
        static_cast<void>(stage->camera(hanim::seconds(0.5)));
        expect(stage->render(hanim::seconds(3.0), after).has_value());
        expect(std::ranges::equal(before.pixels(), after.pixels()));
    };

    "one smooth way through keys, a camera's and a node's: at each key at its time, stopping at none, never past; a hand over it"_test = [] {
        auto stage = filmed(R"json({"at": [0, 0, 10], "look": [0, 0, 0]})json", R"json({"id": "ball", "mesh": {"sphere": 0.2}})json",
                            R"json({"do": "parallel", "items": [
                                {"do": "sequence", "items": [{"do": "camera_through", "keys": [{"at": [2, 0, 10], "for": 1}, {"at": [5, 0, 10], "for": 1}, {"time": 3}, {"at": [5, 3, 10], "look": [0, 1, 0], "for": 1}]},
                                                             {"do": "wait", "duration": 0.2}, {"do": "camera_hand", "amount": 0.1, "rate": 2, "duration": 0}, {"do": "wait", "duration": 2}, {"do": "camera_hand", "amount": 0, "duration": 0}, {"do": "wait", "duration": 1}]},
                                {"do": "sequence", "items": [{"do": "wait", "duration": 0.5}, {"do": "place_through", "node": "ball", "keys": [{"at": [1, 2, 0], "for": 1}, {"at": [3, 0, 0], "for": 1}]}]}]})json");
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto eye = [&](double time) { return stage->camera(hanim::seconds(time)).eye; };
        expect(apart(eye(1), {2, 0, 10}) < 1e-9 && apart(eye(2), {5, 0, 10}) < 1e-9 && apart(eye(3), {5, 0, 10}) < 1e-9) << "at each key at its time";
        expect((eye(1.02).x - eye(0.98).x) / 0.04 > 1.0) << "going on as it passes the first: " << (eye(1.02).x - eye(0.98).x) / 0.04;
        double most = 0;
        for (int tick = 0; tick <= 120; ++tick) most = std::max(most, eye(tick / 30.0).x);
        expect(most <= 5 + 1e-9 && apart(eye(2.5), {5, 0, 10}) < 1e-9) << "never past, and stood between two alike: " << most;
        expect(apart(eye(4), {5, 3, 10}) < 1e-9 && off_aim(stage->camera(hanim::seconds(4)), {0, 1, 0}) < 1e-6) << "the last key holds";

        const auto ball = [&](double time) {
            const auto nodes = stage->world_nodes(hanim::seconds(time));
            const auto at = std::ranges::find(*nodes, "ball", &studio::Studio::NodePlace::node)->world.translation;
            return hanim::Vec3{at.x, at.y, at.z};
        };
        expect(apart(ball(0.25), {0, 0, 0}) < 1e-6 && apart(ball(1.5), {1, 2, 0}) < 1e-6 && apart(ball(2.5), {3, 0, 0}) < 1e-6 && apart(ball(3.5), {3, 0, 0}) < 1e-6);
        expect(ball(1.55).x > ball(1.45).x + 0.02) << "it does not stop at the key between";
        const hanim::Vec3 between = ball(1.0), later = ball(2.0);
        expect(between.x > 0.1 && between.x < 1 && between.y > 0.3 && between.y < 2 && later.y <= 2 + 1e-6) << between.x << ", " << between.y;
        expect(apart(ball(1.0), between) == 0 && apart(ball(2.0), later) == 0) << "sought as played";

        // Held by a hand from a little after the fourth second to a little after the sixth: about where it was said to be, the same bytes each time.
        double wandered = 0;
        for (const double time : {4.3, 4.9, 5.4, 5.9}) {
            const hanim::Vec3 held = eye(time);
            wandered = std::max(wandered, apart(held, {5, 3, 10}));
            expect(std::abs(held.x - 5) <= 0.15 && std::abs(held.y - 3) <= 0.15 && std::abs(held.z - 10) <= 0.15) << "within its amount: " << time;
            expect(apart(eye(time), held) == 0);
        }
        expect(wandered > 0.01) << "it lives: " << wandered;
        expect(apart(eye(6.5), {5, 3, 10}) < 1e-9) << "put down";
    };

    "the focus racked to a node lands as if it had been there from the start"_test = [] {
        const std::string nodes = R"json({"id": "near", "mesh": {"sphere": 0.001}, "at": [0, 0, 2]}, {"id": "far", "mesh": {"sphere": 0.001}, "at": [0, 0, -3]},
            {"id": "dust", "mesh": {"cloud": {"count": 800, "size": 0.05, "light": 0.6, "form": {"ring": [1, 0.1]}}}, "at": [0, 0, -3]})json";
        auto racked = filmed(R"json({"at": [0, 0, 5], "focus": "near", "aperture": 0.2})json", nodes, R"json({"do": "focus_to", "to": "far", "duration": 1})json");
        auto set = filmed(R"json({"at": [0, 0, 5], "focus": "far", "aperture": 0.2})json", nodes, R"json({"do": "wait", "duration": 1})json");
        expect(fatal(racked.has_value() && set.has_value())) << (racked ? "" : hanim::document::to_text(racked.error()));
        const auto picture = [](studio::Studio& of, double time) {
            mrender::raster::Surface surface(320, 200);
            expect(of.render(hanim::seconds(time), surface).has_value());
            return std::vector(surface.pixels().begin(), surface.pixels().end());
        };
        expect(picture(*racked, 1) == picture(*set, 1)) << "landed";
        expect(picture(*racked, 0) != picture(*set, 0)) << "from somewhere else";
        const auto half = picture(*racked, 0.5);
        expect(half != picture(*racked, 0) && half != picture(*racked, 1) && half == picture(*racked, 0.5)) << "through what is between";
    };

    "a camera looks at a figure's joint as it moves; what a figure has not is refused with what it has"_test = [] {
        const std::string figure = R"json({"id": "one", "mesh": {"gltf": "mannequin.glb"}, "at": [1, 0, 0], "character": {"plays": []}}, {"id": "lamp", "mesh": {"sphere": 0.1}})json";
        auto stage = filmed(R"json({"at": [0, 2, 4], "look": {"node": "one", "joint": "head"}})json", figure, R"json({"do": "wait", "duration": 1})json");
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto figures = stage->characters(hanim::seconds(0.5));
        const auto head = std::ranges::find(figures->front().joints, "head", &studio::Studio::CharacterState::Joint::name)->world.translation;
        expect(off_aim(stage->camera(hanim::seconds(0.5)), {head.x, head.y, head.z}) < 1e-5) << "at its head, " << head.y << " up";
        const auto unknown = filmed(R"json({"look": {"node": "one", "joint": "tail"}})json", figure, R"json({"do": "camera_to", "at": {"node": "lamp", "joint": "head"}})json");
        expect(fatal(!unknown.has_value()));
        expect(says(unknown.error(), "/world/camera/look/joint", "has no joint `tail`: its joints are ") && says(unknown.error(), "/program/at/joint", "only a figure has joints"))
            << hanim::document::to_text(unknown.error());
        const auto wrong = filmed("{}", figure, R"json({"do": "sequence", "items": [{"do": "camera_to"}, {"do": "camera_through", "keys": [{"at": [0, 0, 1], "for": 1}]},
            {"do": "camera_to", "at": {"node": "nobody"}}, {"do": "camera_to", "look": {"plus": [0, 1, 0]}},
            {"do": "place_through", "node": "lamp", "keys": [{"at": [0, 0, 1], "for": 1, "time": 2}, {"at": {"node": "one", "lag": 0.2}, "for": 1}]},
            {"do": "camera_through", "keys": [{"at": [0, 0, 1], "time": 1}, {"at": [0, 1, 1], "time": 0.5}]}, {"do": "camera_hand"}, {"do": "focus_to"}]})json");
        expect(fatal(!wrong.has_value()));
        for (const auto& [where, text] : std::initializer_list<std::pair<std::string_view, std::string_view>>{
                 {"/program/items/0", "says what changes"}, {"/program/items/1", "two keys or more"}, {"/program/items/2/at/node", "no node `nobody`"},
                 {"/program/items/3/look", "a place [x, y, z], or a node's"}, {"/program/items/4/keys/0", "a key says when"}, {"/program/items/4/keys/1/at/lag", "`lag` is the camera's"},
                 {"/program/items/5/keys/1/time", "after the key before it"}, {"/program/items/6", "how far it wanders"}, {"/program/items/7", "`to` a node"}})
            expect(says(wrong.error(), where, text)) << where << ": " << text << "\n" << hanim::document::to_text(wrong.error());
    };


    "the example reads, opens through hanim.control and has its plan"_test = [] {
        const auto document = hanim::document::read(example(), studio::extensions());
        expect(document.has_value()) << (document ? "" : hanim::document::to_text(document.error()));
        if (!document) return;
        expect(eq(document->objects.size(), std::size_t{4}));
        auto opened = studio::Studio::open(*document);
        expect(opened.has_value()) << (opened ? "" : hanim::document::to_text(opened.error()));
        if (!opened) return;
        // The drop's course and its squash settling, the travel with the star's spring, the morph, the wobble.
        expect(opened->duration().count() > 3 && opened->duration().count() < 8) << std::format("{} s", opened->duration().count());
        expect(opened->markers().size() == 2 && opened->markers()[0].name == "landed" && opened->markers()[1].name == "arrived") << "the markers";
        const auto ops = opened->operations();
        expect(ops.size() == 3 && ops[0].name == "animation.prepare" && ops[1].name == "animation.play" && ops[2].name == "animation.pause" &&
                  std::ranges::all_of(ops, [](const auto& op) { return op.decision == openas::Decision::run; })) << "prepared, played, paused — each admitted";
    };

    "the ball's course: it falls, bounces lower each time, travels, becomes the box; the star springs"_test = [] {
        auto opened = studio::Studio::open(*hanim::document::read(example(), studio::extensions()));
        if (!opened) { expect(false) << hanim::document::to_text(opened.error()); return; };
        const double landed = opened->markers()[0].time.count(), arrived = opened->markers()[1].time.count();
        std::vector<double> heights;
        for (int step = 0; step <= 120; ++step) heights.push_back(find(*opened->state(hanim::seconds(1.2 * step / 120)), "ball").high.y);
        expect(std::abs(heights.front() - 98) < 0.5) << std::format("starts with its bottom at 98: {}", heights.front());
        expect(std::abs(heights.back() - 280) < 0.5) << std::format("lands for good on the ground: {}", heights.back());
        // Its bounces: the heights it rises back to, lower each time.
        std::vector<double> peaks;
        for (std::size_t index = 1; index + 1 < heights.size(); ++index)
            if (heights[index] < heights[index - 1] && heights[index] <= heights[index + 1] && heights[index] < 279) peaks.push_back(heights[index]);
        expect(peaks.size() == 2 && peaks[0] < peaks[1]) << std::format("{} bounces", peaks.size());
        const auto ground = find(*opened->state(hanim::seconds(0.6)), "ground");
        expect(ground.drawn && std::abs(ground.position.y - 283) < 1e-9) << "the ground stands still, drawn";
        expect(std::abs(find(*opened->state(hanim::seconds(landed)), "ball").position.x - 120) < 1e-9) << "it lands where it fell";
        const auto travelled = *opened->state(hanim::seconds(arrived));
        expect(std::abs(find(travelled, "ball").position.x - 360) < 1e-6) << std::format("travelled to the box: {}", find(travelled, "ball").position.x);
        // The star's spring overshoots before it settles at 1.
        double most = 0;
        for (int step = 0; step <= 60; ++step) most = std::max(most, find(*opened->state(hanim::seconds(landed + (arrived - landed) * step / 60)), "star").scale.x);
        expect(most > 1.02) << std::format("the star overshoots: {}", most);
        expect(std::abs(find(travelled, "star").scale.x - 1) < 1e-3) << "and settles";
        const auto end = *opened->state(opened->duration());
        const auto& ball = find(end, "ball");
        expect(std::abs((ball.high.x - ball.low.x) - 64) < 0.5 && std::abs((ball.high.y - ball.low.y) - 64) < 0.5) << std::format("the ball is the box at the end: {} × {}", ball.high.x - ball.low.x, ball.high.y - ball.low.y);
        expect(!find(end, "box").drawn) << "the hidden box is never drawn itself";
        // Any order, the same answers.
        const auto again = find(*opened->state(hanim::seconds(0.6)), "ball").high.y;
        expect(eq(again, heights[60]));
    };

    "drawn: the frames differ through the course and repeat exactly"_test = [] {
        auto opened = studio::Studio::open(*hanim::document::read(example(), studio::extensions()));
        if (!opened) { expect(false) << hanim::document::to_text(opened.error()); return; };
        const auto draw = [&](double time) {
            mrender::raster::Surface surface(480, 320);
            const auto drawn = opened->render(hanim::seconds(time), surface);
            expect(drawn.has_value()) << (drawn ? "" : hanim::document::to_text(drawn.error()));
            return std::vector<mrender::raster::Rgba8>(surface.pixels().begin(), surface.pixels().end());
        };
        const double end_time = opened->duration().count();
        const auto start = draw(0), middle = draw(1.0), end = draw(end_time), repeated = draw(1.0);
        expect(start != middle && middle != end) << "the picture changes";
        expect(middle == repeated) << "the same moment, the same pixels";
        // The ball's colour at its start, under its centre.
        const auto& pixel = start[70 * 480 + 120];
        expect(pixel.r > 200 && pixel.g < 140 && pixel.b < 100) << std::format("orange under the ball: {} {} {}", pixel.r, pixel.g, pixel.b);
    };

    "hanim's recipes as steps: entrances fade in, exits fade out, cues return, loops count, moves arrive"_test = [] {
        const auto document = hanim::document::read(R"({"version": 1, "size": [480, 320], "objects": [
            {"id": "a", "shape": {"rect": [40, 40]}, "fill": "#e4572e", "at": [100, 100]},
            {"id": "b", "shape": {"circle": 20}, "fill": "#29335c", "at": [300, 100]},
            {"id": "c", "shape": {"star": {"points": 5, "outer": 24, "inner": 10}}, "stroke": {"color": "#ffffff", "width": 2}, "at": [200, 220]},
            {"id": "d", "shape": {"circle": 10}, "fill": "#2a9d8f", "at": [400, 250]}
        ], "program": {"do": "sequence", "items": [
            {"do": "parallel", "items": [{"do": "pop_in", "object": "a"}, {"do": "rise_in", "object": "b", "distance": 30}, {"do": "write_in", "object": "c"}]},
            {"do": "marker", "name": "in"},
            {"do": "heartbeat", "object": "a", "scale": 1.2},
            {"do": "swap", "object": "a", "with": "b", "by": [200, 0]},
            {"do": "marker", "name": "swapped"},
            {"do": "bob", "object": "d", "amplitude": 8, "period": 1, "count": 2},
            {"do": "fade_out", "object": "c"}
        ]}})", studio::extensions());
        expect(document.has_value()) << (document ? "" : hanim::document::to_text(document.error()));
        if (!document) return;
        auto opened = studio::Studio::open(*document);
        expect(opened.has_value()) << (opened ? "" : hanim::document::to_text(opened.error()));
        if (!opened) return;
        const auto start = *opened->state(hanim::seconds(0));
        expect(find(start, "a").opacity < .01 && std::abs(find(start, "a").scale.x - .3) < 1e-6) << "a pops in from small and unseen";
        expect(std::abs(find(start, "b").position.y - 130) < 1e-6) << "b rises from 30 below";
        const double in = opened->markers()[0].time.count(), swapped = opened->markers()[1].time.count();
        const auto shown = *opened->state(hanim::seconds(in));
        expect(std::abs(find(shown, "a").opacity - 1) < 1e-6 && std::abs(find(shown, "a").scale.x - 1) < 1e-6 && std::abs(find(shown, "b").position.y - 100) < 1e-6) << "both in place, seen";
        const auto after = *opened->state(hanim::seconds(swapped));
        expect(std::abs(find(after, "a").position.x - 300) < 1e-6 && std::abs(find(after, "b").position.x - 100) < 1e-6) << "a and b exchanged places";
        double highest = 1e9;
        for (int k = 0; k <= 40; ++k) highest = std::min(highest, find(*opened->state(hanim::seconds(swapped + 2.0 * k / 40)), "d").position.y);
        expect(std::abs(highest - 242) < .01) << std::format("d bobs 8 up: {}", highest);
        const auto end = *opened->state(opened->duration());
        expect(find(end, "c").opacity < .01 && std::abs(find(end, "d").position.y - 250) < 1e-6) << "c faded out; d back where it was";
        mrender::raster::Surface surface(480, 320);
        for (const double t : {0.1, in, swapped, opened->duration().count()}) expect(opened->render(hanim::seconds(t), surface).has_value()) << "drawn";
        // An object whose first step is an entrance is not on the stage before it; one standing still is.
        const auto later = hanim::document::read(R"({"version": 1, "objects": [{"id": "a", "shape": {"circle": 5}, "fill": "#fff", "at": [10, 10]},
            {"id": "b", "shape": {"circle": 5}, "fill": "#fff", "at": [30, 10]}],
            "program": {"do": "sequence", "items": [{"do": "wait", "duration": 0.5}, {"do": "fade_in", "object": "a"}]}})", studio::extensions());
        auto waiting = studio::Studio::open(*later);
        expect(waiting && !find(*waiting->state(hanim::seconds(.2)), "a").drawn && find(*waiting->state(hanim::seconds(.2)), "b").drawn &&
                  find(*waiting->state(hanim::seconds(.6)), "a").drawn) << "on the stage from its entrance";
        // A path shape: SVG path data, arcs and all; bad data said where it stops.
        const auto drawn = hanim::document::read(R"({"version": 1, "objects": [{"id": "ring", "shape": {"path": "M-10 0 A10 10 0 1 1 10 0 A10 10 0 1 1 -10 0 Z M-5 0 A5 5 0 1 0 5 0 A5 5 0 1 0 -5 0 Z"}, "fill": "#fff", "at": [50, 50]}],
            "program": {"do": "pulse", "object": "ring"}})", studio::extensions());
        auto ring = drawn ? studio::Studio::open(*drawn) : std::unexpected(drawn.error());
        expect(ring.has_value()) << (ring ? "" : hanim::document::to_text(ring.error()));
        if (ring) {
            const auto shown = *ring->state(hanim::seconds(0));  // kept: `find` answers a part of it
            const auto& state = find(shown, "ring");
            expect(std::abs(state.high.x - state.low.x - 20) < .01) << std::format("a ring 20 across: {}", state.high.x - state.low.x);
        }
        const auto broken_path = hanim::document::read(R"({"version": 1, "objects": [{"id": "a", "shape": {"path": "M0 0 L5"}, "fill": "#fff"}], "program": {"do": "pulse", "object": "a"}})", studio::extensions());
        expect(!broken_path && says(broken_path.error(), "/objects/0/shape/path", "stops at character")) << (broken_path ? "accepted" : hanim::document::to_text(broken_path.error()));
        // A recipe's fields are its own.
        const auto wrong = hanim::document::read(R"({"version": 1, "objects": [{"id": "a", "shape": {"circle": 5}, "fill": "#fff"}],
            "program": {"do": "rise_in", "object": "a", "distnace": 10}})", studio::extensions());
        expect(!wrong && says(wrong.error(), "/program/distnace", "not a field of `rise_in`")) << (wrong ? "accepted" : hanim::document::to_text(wrong.error()));
    };

    "the examples: each reads, opens, has an end and moves through it — every object drawn where it should be; each frame as SVG is vectors alone"_test = [] {
        const auto dir = std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "examples";
        std::size_t count = 0;
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (!entry.path().string().ends_with(".animation.xdef.json")) continue;
            ++count;
            const auto name = entry.path().filename().string();
            std::ifstream in(entry.path(), std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
            auto document = hanim::document::read(text, studio::extensions());
            expect(document.has_value()) << std::format("{}: {}", name, document ? "" : hanim::document::to_text(document.error()));
            if (!document) continue;
            document->directory = dir;  // the files it names (a glTF) beside it
            auto opened = studio::Studio::open(*document);
            expect(opened.has_value()) << std::format("{}: {}", name, opened ? "" : hanim::document::to_text(opened.error()));
            if (!opened) continue;
            const double length = opened->duration().count();
            expect(std::isfinite(length) && length > .3 && length < 10) << std::format("{} lasts {} s", name, length);
            mrender::raster::Surface a(static_cast<int>(document->width), static_cast<int>(document->height)), b = a, c = a;
            expect(opened->render(hanim::seconds(length * .1), a).has_value() && opened->render(hanim::seconds(length * .5), b).has_value() &&
                      opened->render(hanim::seconds(length), c).has_value()) << std::format("{} draws", name);
            expect(!std::ranges::equal(a.bytes(), b.bytes()) || !std::ranges::equal(b.bytes(), c.bytes())) << std::format("{} moves", name);
            // A picture is drawn as pixels: its document's vectors are refused by name.
            if (std::ranges::any_of(document->objects, [](const auto& object) { return object.shape.kind == hanim::document::ShapeKind::picture; })) {
                const auto list = opened->display(hanim::seconds(0));
                expect(!list && says(list.error(), "/objects/0/shape/picture", "pixels")) << name;
                continue;
            }
            // Every frame of it as SVG is vectors alone: shapes, paths, fades (the opacity
            // effect), trimmed strokes — nothing left as pixels.
            for (const double at : {0.0, length * .25, length * .5, length * .75, length}) {
                const auto list = opened->display(hanim::seconds(at));
                const auto picture = list ? mrender::svg::write(**list, {}, {.view = {0, 0, static_cast<float>(document->width), static_cast<float>(document->height)}})
                                          : std::expected<mrender::svg::Picture, std::string>(std::unexpected("no list"));
                expect(picture && picture->report.islands.empty() && picture->report.unencoded == 0) << std::format("{} at {:.2f} s as SVG: {}", name, at, picture ? std::format("{} islands", picture->report.islands.size()) : picture.error());
            }
        }
        expect(count >= 20) << std::format("{} examples", count);
    };

    "one document with all the format has: read with its figure, and every moment sought backwards is the moment played"_test = [] {
        const auto tests = std::filesystem::path(std::source_location::current().file_name()).parent_path(), dir = tests.parent_path() / "examples";
        auto document = hanim::document::read(mcpplibs::os::fs::read(tests / "data" / "any-moment.animation.xdef.json").value_or(""), studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        document->directory = dir;
        document->look.shutter.reset();
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        const double length = opened->duration().count();
        expect(length > 28 && length < 30) << length;
        std::map<double, std::string> played;
        for (double at = 0; at <= length; at += length / 40) {
            const auto list = opened->display(hanim::seconds(at));
            expect(fatal(list.has_value())) << at;
            played.emplace(at, mrender::svg::write(**list, {}, {.view = {0, 0, 1280, 720}}).transform([](const auto& picture) { return picture.text; }).value_or("no picture"));
        }
        std::set<std::string_view> different;
        for (const auto& [at, picture] : std::views::reverse(played)) {
            const auto list = opened->display(hanim::seconds(at));
            const auto again = list ? mrender::svg::write(**list, {}, {.view = {0, 0, 1280, 720}}).transform([](const auto& one) { return one.text; }).value_or("") : std::string();
            expect(again == picture) << at;
            different.insert(picture);
        }
        // (The plane's alone: while the sea and the figure have the stage, what moves is in the world, which world_test draws.)
        expect(different.size() * 2 > played.size()) << different.size() << " of " << played.size() << " moments differ";
    };

    "every problem, where it is"_test = [] {
        const auto broken = hanim::document::read(R"({"version": 1, "objects": [
            {"id": "a", "shape": {"circle": 10}, "fill": "#ff0000"},
            {"id": "a", "shape": {"hexagon": 3}},
            {"id": "b", "shape": {"rect": [10, 10]}, "fill": "red", "colour": "#fff"}
        ], "program": {"do": "sequence", "items": [
            {"do": "move_to", "object": "c", "to": [1, 2]},
            {"do": "twirl", "object": "a"},
            {"do": "move_by", "object": "a", "by": [1, 2], "ease": "wobbly"}
        ]}})", studio::extensions());
        expect(!broken) << "refused";
        if (broken) return;
        const auto& problems = broken.error();
        expect(says(problems, "/objects/1/id", "twice")) << hanim::document::to_text(problems);
        expect(says(problems, "/objects/1/shape/hexagon", "not a shape")) << "the unknown shape";
        expect(says(problems, "/objects/1", "a fill, a stroke or both")) << "nothing to draw";
        expect(says(problems, "/objects/2/fill", "not a colour")) << "the colour";
        expect(says(problems, "/objects/2/colour", "not a field")) << "the misspelt field";
        expect(says(problems, "/program/items/0/object", "no object `c`")) << "the missing object";
        expect(says(problems, "/program/items/1/do", "not a step")) << "the unknown step";
        expect(says(problems, "/program/items/2/ease", "not an ease")) << "the unknown ease";
        const auto syntax = hanim::document::read("{\n  \"version\": 1,\n  \"objects\": [ }", studio::extensions());
        expect(!syntax && syntax.error().size() == 1 && syntax.error()[0].where.starts_with("line 3")) << (syntax ? "" : syntax.error()[0].where);
    };

    "pointing at a moment: the steps that govern it, innermost first, each by its JSON pointer"_test = [] {
        auto opened = studio::Studio::open(*hanim::document::read(example(), studio::extensions()));
        if (!opened) return;
        // 0.3 s: the ball is dropping (the first step), inside the whole sequence.
        const auto dropping = opened->at(hanim::seconds(0.3));
        expect(dropping.size() == 2 && dropping[0].where == "/program/items/0" && dropping[1].where == "/program") << "the drop, then the sequence";
        if (dropping.empty()) return;
        expect(dropping[0].start == 0 && dropping[0].progress > 0.1 && dropping[0].progress < 0.3 && dropping[0].objects == std::vector<std::string>{"ball"}) << std::format("the drop's timing {} → {}, {}", dropping[0].start, dropping[0].end, dropping[0].progress);
        // While the ball travels the star springs: asking for the star names its step, not the ball's.
        const double travel = opened->markers()[0].time.count() + 0.2;
        const auto star = opened->at(hanim::seconds(travel), "star");
        expect(!star.empty() && star[0].where == "/program/items/2/items/1") << (star.empty() ? "nothing for the star" : star[0].where);
        const auto ball = opened->at(hanim::seconds(travel), "ball");
        expect(!ball.empty() && ball[0].where == "/program/items/2/items/0") << (ball.empty() ? "nothing for the ball" : ball[0].where);
        expect(opened->at(hanim::seconds(travel), "nobody").empty()) << "an object no step moves: nothing governs it";
    };

    "an object's opacity is the whole of it and lasts: its stroke with its fill, through a move and a morph; gone out, unseen until it comes in"_test = [] {
        const auto document = hanim::document::read(R"json({"version": 1, "size": [200, 100], "background": "#000000", "objects": [
            {"id": "ring", "shape": {"circle": 20}, "stroke": {"color": "#ffffff", "width": 8}, "at": [50, 50]},
            {"id": "star", "shape": {"star": {"points": 5, "outer": 24, "inner": 11}}, "fill": "#ffffff", "hidden": true, "at": [120, 50]}],
          "program": {"do": "sequence", "items": [
            {"do": "fade_to", "object": "ring", "opacity": 0.5, "duration": 1, "ease": "linear"}, {"do": "move_to", "object": "ring", "to": [80, 50], "duration": 1},
            {"do": "morph", "object": "ring", "into": "star", "duration": 1}, {"do": "fade_out", "object": "ring", "duration": 1},
            {"do": "move_to", "object": "ring", "to": [60, 50], "duration": 1}, {"do": "fade_in", "object": "ring", "duration": 1}]}})json", studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        const auto brightest = [&](double time) {
            mrender::raster::Surface surface(200, 100);
            expect(fatal(opened->render(hanim::seconds(time), surface).has_value()));
            int most = 0;
            for (const auto& pixel : surface.pixels()) most = std::max<int>(most, pixel.r);
            return most;
        };
        const auto opacity = [&](double time) { return find(*opened->state(hanim::seconds(time)), "ring").opacity; };
        expect(eq(brightest(0), 255) && std::abs(brightest(0.5) - 191) <= 1) << "a stroke alone fades: " << brightest(0.5);
        for (const double time : {1.0, 1.5, 2.0, 2.5, 3.0}) expect(std::abs(opacity(time) - 0.5) < 1e-9) << time << ": " << opacity(time);
        for (const double time : {1.0, 1.5, 2.0, 3.0}) expect(std::abs(brightest(time) - 128) <= 1) << time << ": " << brightest(time);
        // Halfway through the morph the stroke is half gone and the fill half come: three quarters where both are, half of it seen.
        expect(std::abs(brightest(2.5) - 0.5 * 0.75 * 255) <= 1.5) << brightest(2.5);
        for (const double time : {4.0, 4.5, 5.0}) expect(eq(opacity(time), 0.0) && eq(brightest(time), 0)) << time;
        expect(eq(opacity(6), 1.0) && eq(brightest(6), 255)) << "it came in";
        // The outline became a filled star: a morph's end is given what it lacks.
        const auto centre = find(*opened->state(hanim::seconds(2.5)), "ring").fill;
        expect(centre && centre->a > 0.2f && centre->a < 0.8f) << "its fill comes through the morph";
    };

    "steps that meet: every one in one answer, with the step it meets and until when; a fade beside a move is none"_test = [] {
        const auto open = [](std::string_view items) {
            const auto document = hanim::document::read(std::format(R"json({{"version": 1, "size": [200, 100], "objects": [
                {{"id": "a", "shape": {{"circle": 9}}, "fill": "#fff", "at": [20, 50]}}, {{"id": "b", "shape": {{"rect": [20, 20]}}, "fill": "#fff", "at": [90, 50]}}],
                "program": {{"do": "parallel", "items": [{}]}}}})json", items), studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            return studio::Studio::open(*document);
        };
        for (const std::string_view both : {R"({"do": "fade_in", "object": "a", "duration": 1})", R"({"do": "fade_out", "object": "a", "duration": 1})", R"({"do": "fade_to", "object": "a", "opacity": 0.2, "duration": 1})"}) {
            const auto beside = open(std::format(R"({}, {{"do": "move_to", "object": "a", "to": [120, 50], "duration": 2}}, {{"do": "scale_to", "object": "a", "to": 2, "duration": 1.5}})", both));
            expect(beside.has_value()) << both << (beside ? "" : hanim::document::to_text(beside.error()));
        }
        const auto met = open(R"({"do": "move_to", "object": "a", "to": [120, 50], "duration": 1}, {"do": "sequence", "items": [{"do": "wait", "duration": 0.75}, {"do": "move_by", "object": "a", "by": [9, 0], "duration": 1}]},
            {"do": "scale_to", "object": "b", "to": 2, "duration": 1}, {"do": "sequence", "items": [{"do": "wait", "duration": 0.5}, {"do": "scale_to", "object": "b", "to": 1, "duration": 1}, {"do": "morph", "object": "b", "into": "a", "duration": 1}]},
            {"do": "sequence", "items": [{"do": "wait", "duration": 2}, {"do": "move_by", "object": "b", "by": [9, 0], "duration": 1}]})");
        expect(fatal(!met.has_value()));
        const auto text = hanim::document::to_text(met.error());
        expect(eq(met.error().size(), std::size_t{3})) << text;
        expect(says(met.error(), "/program/items/1/items/1", "from 0.75 s, while /program/items/0 goes on until 1 s") || says(met.error(), "/program/items/1/items/1", "begins at 0.75 s, while /program/items/0 goes on until 1 s")) << text;
        expect(says(met.error(), "/program/items/3/items/1", "while /program/items/2 goes on until 1 s")) << text;
        expect(text.contains("a morph is all of them")) << text;
    };

    "what moves fast is a streak, not a row of itself: as many looks as it needs, unless they are counted; what stands is looked at no more"_test = [] {
        // A bar crossing 200 pixels in a frame of a 180° shutter: 100 of them exposed.
        const auto ripple = [](std::string_view shutter) {
            const auto document = hanim::document::read(std::format(R"json({{"version": 1, "size": [320, 40], "background": "#000000", "look": {{"shutter": {}, "rate": 30}},
                "objects": [{{"id": "bar", "shape": {{"rect": [6, 30]}}, "fill": "#ffffff", "at": [20, 20]}}], "program": {{"do": "move_to", "object": "bar", "to": [270, 20], "duration": 0.041666667, "ease": "linear"}}}})json", shutter), studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            auto opened = studio::Studio::open(*document);
            expect(fatal(opened.has_value()));
            mrender::raster::Surface surface(320, 40);
            expect(fatal(opened->render(hanim::seconds(0), surface).has_value()));
            // Within the streak, how far one column is from the next.
            int most = 0;
            for (int x = 35; x < 105; ++x) most = std::max(most, std::abs(int(surface.at(x, 20).r) - int(surface.at(x + 1, 20).r)));
            int brightest = 0;
            for (int x = 35; x < 105; ++x) brightest = std::max<int>(brightest, surface.at(x, 20).r);
            expect(brightest > 40) << "it is there: " << brightest;
            return most;
        };
        const int needed = ripple(R"({"angle": 180})"), eight = ripple(R"({"angle": 180, "samples": 8})");
        expect(needed <= 12) << "columns " << needed << " levels apart";
        expect(eight > 60) << "counted, as written: " << eight;
    };

    "a cloud's points that move fast are lines of light however few the looks: as bright all told, no row of dots; and from a jump there is no line"_test = [] {
        // Grains thrown out from the middle of a still picture, a couple of pixels wide: in a frame's exposure each goes some
        // twenty pixels, three between two of eight looks.
        const auto exposed = [](std::string_view shutter, std::string_view program, double time) {
            const auto document = hanim::document::read(std::format(R"json({{"version": 1, "size": [320, 180], "background": "#000000", "look": {{"shutter": {}, "rate": 24}},
                "objects": [], "world": {{"camera": {{"at": [0, 0, 4], "look": [0, 0, 0], "fov": 40}}, "nodes": [{{"id": "dust", "mesh": {{"cloud": {{"count": 400, "size": 0.03, "light": 0.9, "color": ["#ffb27a", "#ffd9b0"], "along": [0, 1, 0], "form": {{"sphere": 0.2}}}}}}}}]}},
                "program": {}}})json", shutter, program), studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            auto opened = studio::Studio::open(*document);
            expect(fatal(opened.has_value()));
            mrender::raster::Surface surface(320, 180);
            expect(fatal(opened->render(hanim::seconds(time), surface).has_value()));
            const auto bytes = surface.bytes();
            return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
        };
        constexpr std::string_view thrown = R"({"do": "burst", "node": "dust", "from": [0, 0, 0], "speed": [16, 4], "gravity": 0, "color": "#ffffff", "duration": 1})";
        const auto apart = [](const std::vector<std::uint8_t>& one, const std::vector<std::uint8_t>& other) {
            std::uint64_t sum = 0;
            for (std::size_t index = 0; index < one.size(); ++index)
                if (index % 4 != 3) sum += static_cast<std::uint64_t>(std::abs(int(one[index]) - int(other[index])));
            return sum;
        };
        // Against the exposure looked at as often as it ever is, by how much light it has at all.
        const auto whole = exposed(R"({"angle": 180, "samples": 64})", thrown, 0.3), dark = std::vector<std::uint8_t>(whole.size(), 0);
        const auto light = apart(whole, dark);
        for (const int looks : {4, 8, 16}) {
            const auto fewer = apart(exposed(std::format(R"({{"angle": 180, "samples": {}}})", looks), thrown, 0.3), whole);
            std::println("a burst of grains, {} looks: {:.3f} of its light is elsewhere than in 64", looks, static_cast<double>(fewer) / static_cast<double>(light));
            expect(fewer * 10 < light) << looks << " looks: " << fewer << " of " << light;
        }
        // A node put elsewhere in no time did not go there: its points are at the one place, then at the other.
        const auto put = exposed(R"({"angle": 180, "samples": 8})", R"({"do": "sequence", "items": [{"do": "wait", "duration": 0.01}, {"do": "place_to", "node": "dust", "to": [1.3, 0, 0], "duration": 0}, {"do": "wait", "duration": 1}]})", 0);
        std::uint64_t between = 0;
        for (int y = 0; y < 180; ++y)
            for (int x = 195; x < 215; ++x) between += put[static_cast<std::size_t>(y * 320 + x) * 4];
        expect(between == 0) << "light on the way it did not go: " << between;
    };

    "variants: one value set several ways, each read again; a wrong one carries its problem, a pointer to nowhere refuses all"_test = [] {
        const std::string text = example();
        const std::vector<std::string> values{"0", "4", "\"x\""};
        const auto variants = hanim::document::vary(text, "/program/items/0/bounces", values, studio::extensions());
        expect(variants.has_value() && variants->size() == 4) << "as written, then three";
        if (!variants || variants->size() != 4) return;
        expect((*variants)[0].value.empty() && (*variants)[0].text == text && (*variants)[0].document.has_value()) << "the first is the document as written";
        expect((*variants)[1].document && (*variants)[2].document) << "0 and 4 bounces read";
        expect(!(*variants)[3].document && says((*variants)[3].document.error(), "/program/items/0/bounces", "number")) << "\"x\" is not a count";
        // The variants differ where the value acts: the bounces drawn differ part-way and agree at the start.
        auto fewer = studio::Studio::open(*(*variants)[1].document);
        auto more = studio::Studio::open(*(*variants)[2].document);
        if (!fewer || !more) return;
        mrender::raster::Surface first(static_cast<int>(fewer->document().width), static_cast<int>(fewer->document().height)), second(first.width(), first.height());
        expect(fewer->render(hanim::seconds(0), first) && more->render(hanim::seconds(0), second) && first.hash() == second.hash()) << "the same start";
        expect(fewer->render(hanim::seconds(0.7), first) && more->render(hanim::seconds(0.7), second) && first.hash() != second.hash()) << "different bounces";
        // A key the step does not have yet is added; a pointer to nowhere, or not JSON, refuses them all.
        const auto eased = hanim::document::vary(text, "/program/items/0/ease", std::vector<std::string>{"\"out_cubic\""}, studio::extensions());
        expect(eased.has_value() && eased->size() == 2) << "a new key of an existing step";
        expect(!hanim::document::vary(text, "/program/items/9/x", values, studio::extensions()).has_value()) << "nowhere";
        expect(!hanim::document::vary(text, "program", values, studio::extensions()).has_value()) << "not a pointer";
        expect(!hanim::document::vary(text, "/program/items/0/bounces", std::vector<std::string>{"four"}, studio::extensions()).has_value()) << "not JSON";
    };

    "an example to begin from: listed with what each uses, found by a word, given whole; every one carried reads and opens"_test = [] {
        studio::Documents documents(std::filesystem::temp_directory_path());
        meng::agent::SubjectSession session({&documents});
        const auto asked = [&](std::string_view line) {
            std::vector<mlibs::json::Document> records;
            session.request(line, [&](std::string_view record) { records.push_back(*mlibs::json::Document::parse(record, "record")); });
            return records;
        };
        const auto listed = asked(R"({"op":"document.example"})");
        const auto examples = listed.front().root()["data"]["examples"].items();
        expect(examples.size() >= 20u) << examples.size();
        for (const auto& each : examples) {
            const std::string name = each["name"].text().value_or("");
            const auto given = asked(std::format(R"({{"op":"document.example","name":"{}"}})", name));
            const auto text = given.front().root()["data"]["text"].text();
            expect(fatal(text.has_value())) << name;
            auto read = hanim::document::read(*text, studio::extensions());
            expect(fatal(read.has_value())) << name;
            // One that names a file says so: it stands beside the document, here the examples' own.
            read->directory = std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path() / "examples";
            expect(eq(each["needs"].size() > 0u, name == "character-reach" || name == "character-walk" || name == "following-camera" || name == "throw-and-catch")) << name;
            expect(studio::Studio::open(*read).has_value() && each["uses"].size() > 0u) << name;
        }
        const auto staggered = asked(R"({"op":"document.example","uses":"stagger"})").front().root()["data"]["examples"].items();
        expect(!staggered.empty() && staggered.size() < examples.size());
        const auto mistyped = asked(R"({"op":"document.example","name":"bounse"})");
        expect(mistyped.front().root()["kind"].text() == "error" && mistyped.front().root()["text"].text().value_or("").contains("bounce")) << mistyped.front().root().dump();
    };

    "the format a part at a time: each part's example reads and opens, and between them they name every step there is"_test = [] {
        studio::Documents documents(std::filesystem::path{});
        meng::agent::SubjectSession session({&documents});
        const auto asked = [&](const std::string& request) {
            std::string answer;
            session.request(request, [&](std::string_view record) { if (answer.empty()) answer = record; });
            return mlibs::json::Document::parse(answer, "record").value();
        };
        const auto listed = asked(R"({"op":"document.format"})");
        const auto parts = listed.root()["data"]["parts"].items();
        expect(parts.size() >= 14u && listed.root().dump().size() < 2000u) << "a first reading: " << listed.root().dump().size();
        std::string told;
        for (const auto& each : parts) {
            const std::string name = each["part"].text().value_or("");
            const auto whole = asked(std::format(R"({{"op":"document.format","part":"{}"}})", name));
            const auto data = whole.root()["data"];
            told += data.dump();
            expect(data["told"].text().value_or("").size() > 80u && data.dump().size() < 3600u) << name << ": " << data.dump().size();
            const auto example = data["example"].text();
            if (!example) continue;
            const auto document = hanim::document::read(*example, studio::extensions());
            expect(fatal(document.has_value())) << name << ": " << (document ? "" : hanim::document::to_text(document.error()));
            const auto opened = studio::Studio::open(*document);
            expect(opened.has_value()) << name << ": " << (opened ? "" : hanim::document::to_text(opened.error()));
        }
        for (int kind = 0; kind <= static_cast<int>(hanim::document::StepKind::rewind); ++kind) {
            const std::string_view step = hanim::document::step_name(static_cast<hanim::document::StepKind>(kind));
            expect(told.contains(step)) << step << " is told nowhere";
        }
        const auto mistyped = asked(R"({"op":"document.format","part":"shape"})");
        expect(mistyped.root()["kind"].text() == "error" && mistyped.root()["text"].text().value_or("").contains("shapes")) << mistyped.root().dump();
        // What an agent that knows nothing reads before it writes: the subject, the format's parts and an example — two screens.
        const auto first = asked(R"({"op":"describe","subject":"document"})"), example = asked(R"({"op":"document.example","name":"bounce"})");
        expect(first.root().dump().size() + listed.root().dump().size() + example.root().dump().size() < 11000u)
            << first.root().dump().size() << " + " << listed.root().dump().size() << " + " << example.root().dump().size();
    };

    "at a rate, the frames of its length: two seconds at 30 are 60, one each 1/30 from the start"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "hanim-render-rate";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        { std::ofstream(directory / "slide.animation.xdef.json", std::ios::binary) << R"({"version":1,"size":[120,60],"background":"#ffffff","objects":[{"id":"disc","shape":{"circle":10},"fill":"#ff6600","at":[20,30]}],"program":{"do":"move_to","object":"disc","to":[100,30],"duration":2,"ease":"linear"}})"; }
        studio::Documents documents(directory);
        meng::agent::SubjectSession session({&documents});
        std::string answer;
        session.request(std::format(R"({{"op":"document.render","file":"slide.animation.xdef.json","out":{},"to":"apng","fps":30}})", mlibs::quote::json((directory / "slide").string())),
                        [&](std::string_view record) { answer += record; });
        const auto played = mlibs::image::load_apng(directory / "slide.png");
        expect(fatal(played.has_value())) << answer;
        std::uint32_t length = 0;
        for (const auto& frame : played->frames) length += frame.delay_ms;
        expect(eq(played->frames.size(), std::size_t{60}) && length >= 1980u && length <= 2020u) << length << " ms";
        const std::string report = mcpplibs::os::fs::read(directory / "slide.report.xdef.json").value_or("");
        expect(report.contains(R"("time": 1.967)") && !report.contains(R"("time": 2.0)")) << "the last begins a thirtieth before the end";
        // What was made is said, not sixty frames of it.
        expect(answer.contains(R"("animations":[{"file":)") && answer.contains(R"("fps":30,"frames":60,"held":0,"seconds":2.0,"size":[120,60])")) << answer;
        expect(!answer.contains(R"("pixels")") && answer.contains("slide.report.xdef.json")) << answer.size();
        // A part of it: the whole's own frames, under their own numbers, the same bytes.
        const std::string whole = mcpplibs::os::fs::read(directory / "slide-030.png").value_or("");
        std::filesystem::remove(directory / "slide-029.png");
        std::filesystem::remove(directory / "slide-030.png");
        std::filesystem::remove(directory / "slide-045.png");
        answer.clear();
        session.request(std::format(R"({{"op":"document.render","file":"slide.animation.xdef.json","out":{},"fps":30,"from":1,"until":1.5}})", mlibs::quote::json((directory / "slide").string())),
                        [&](std::string_view record) { answer += record; });
        expect(!whole.empty() && mcpplibs::os::fs::read(directory / "slide-030.png").value_or("") == whole && std::filesystem::exists(directory / "slide-044.png")) << answer;
        expect(!std::filesystem::exists(directory / "slide-029.png") && !std::filesystem::exists(directory / "slide-045.png")) << "those before and after are not drawn";
    };

    "a strip that can be looked at whole: frames of a film on a sheet no wider than 1920, each made smaller; a small stage's as large as they are"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "hanim-render-strip";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        studio::Documents documents(directory);
        meng::agent::SubjectSession session({&documents});
        for (const auto& [width, height, count, across, down] : {std::array{1280, 720, 12, 1920, 1440}, std::array{120, 60, 9, 960, 120}}) {
            const std::string name = std::format("s{}", width);
            { std::ofstream(directory / (name + ".animation.xdef.json"), std::ios::binary) << std::format(R"({{"version":1,"size":[{},{}],"background":"#204060","objects":[{{"id":"dot","shape":{{"circle":1}},"fill":"#204060","at":[60,30]}}],"program":{{"do":"wait","duration":1}}}})", width, height); }
            std::string answer;
            session.request(std::format(R"({{"op":"document.render","file":"{}.animation.xdef.json","out":{},"frames":{}}})", name, mlibs::quote::json((directory / name).string()), count),
                            [&](std::string_view record) { answer += record; });
            const auto strip = mlibs::image::load(directory / (name + ".strip.png"));
            expect(fatal(strip.has_value())) << answer;
            expect(eq(strip->width, across) && eq(strip->height, down)) << strip->width << " " << strip->height;
            const auto last = strip->row(5).subspan(8, 4);
            expect(last[0] == 0x20 && last[1] == 0x40 && last[2] == 0x60 && last[3] == 255) << "its colours as they are";
        }
    };

    "rendered to animations: the WebP's and the PNG's frames decode to the pixels drawn; the GIF is the same bytes each time"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "hanim-render-to";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        { std::ofstream(directory / "bounce.animation.xdef.json", std::ios::binary) << example(); }
        studio::Documents documents(directory);
        meng::agent::SubjectSession session({&documents});
        const auto render = [&](std::string_view name) {
            std::string answer;
            session.request(std::format(R"({{"op":"document.render","file":"bounce.animation.xdef.json","out":{},"frames":16,"to":["webp","apng","gif"],"fps":24}})",
                                        mlibs::quote::json((directory / name).string())),
                            [&](std::string_view record) { answer += record; });
            return answer;
        };
        const std::string answer = render("bounce");
        expect(fatal(answer.contains("bounce.webp") && answer.contains("bounce.png") && answer.contains("bounce.gif"))) << answer;
        // The frames as the stage draws them at the moments the command chose (the same arithmetic), equal ones
        // merged as the encoders merge them: an animation shows a frame that does not change as one, longer.
        auto opened = studio::Studio::open(*hanim::document::read(example(), studio::extensions()));
        expect(fatal(opened.has_value()));
        std::vector<std::vector<std::uint8_t>> drawn;
        for (int index = 0; index < 16; ++index) {
            mrender::raster::Surface surface(480, 320);
            expect(fatal(opened->render(hanim::seconds(opened->duration().count() * index / 15), surface).has_value()));
            const auto bytes = std::as_bytes(surface.pixels());
            std::vector<std::uint8_t> pixels(bytes.size());
            std::ranges::transform(bytes, pixels.begin(), [](std::byte one) { return std::to_integer<std::uint8_t>(one); });
            expect(fatal(std::ranges::all_of(std::views::drop(pixels, 3) | std::views::stride(4), [](std::uint8_t alpha) { return alpha == 255; })))
                << "the stage is opaque: its premultiplied pixels are the file's straight ones";
            if (drawn.empty() || drawn.back() != pixels) drawn.push_back(std::move(pixels));
        }
        expect(fatal(drawn.size() > 4)) << "the ball moves through the frames";
        expect(answer.contains(std::format(R"("held":{})", 16 - drawn.size())) && answer.contains(R"("pixels")")) << answer;
        for (const auto& [format, played] : {std::pair{"webp", mlibs::image::load_animated_webp(directory / "bounce.webp")},
                                             std::pair{"apng", mlibs::image::load_apng(directory / "bounce.png")}}) {
            expect(fatal(played.has_value())) << format << ": " << (played ? "" : played.error());
            expect(eq(played->frames.size(), drawn.size())) << format;
            for (std::size_t index = 0; index < std::min(drawn.size(), played->frames.size()); ++index)
                expect(played->frames[index].image.rgba == drawn[index]) << std::format("{} frame {} is the pixels drawn", format, index);
            std::uint32_t length = 0;
            for (const auto& frame : played->frames) length += frame.delay_ms;
            // 16 frames at 24 a second: WebP rounds each start to the millisecond, PNG keeps each delay exact (its
            // milliseconds rounded once a frame as read).
            expect(std::abs(static_cast<int>(length) - 16 * 1000 / 24) <= static_cast<int>(played->frames.size())) << std::format("{}: {} ms", format, length);
        }
        // GIF holds 256 colours: every frame written, on one palette; written again, the same bytes.
        const auto gif = mlibs::image::load_gif(directory / "bounce.gif");
        expect(fatal(gif.has_value())) << (gif ? "" : gif.error());
        expect(eq(gif->frames.size(), std::size_t{16}));
        const auto first = mcpplibs::os::fs::read(directory / "bounce.gif").value_or("");
        expect(fatal(render("again").contains("again.gif")));
        expect(!first.empty() && mcpplibs::os::fs::read(directory / "again.gif").value_or("") == first) << "the same GIF twice";
        // A format it does not write is refused, with the ones it does.
        std::string refused;
        session.request(R"({"op":"document.render","file":"bounce.animation.xdef.json","out":"x","frames":2,"to":"avif"})", [&](std::string_view record) { refused += record; });
        expect(refused.contains("webp, apng or gif")) << refused;
    };

    "exported as Lottie and played by hanim.lottie: every baked frame the stage's own pixels, within a tenth of a level's error"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "hanim-export";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        { std::ofstream(directory / "bounce.animation.xdef.json", std::ios::binary) << example(); }
        studio::Documents documents(directory);
        meng::agent::SubjectSession session({&documents});
        std::string answer;
        session.request(std::format(R"({{"op":"document.export","file":"bounce.animation.xdef.json","out":{},"fps":30}})", mlibs::quote::json((directory / "bounce.json").string())),
                        [&](std::string_view record) { answer += record; });
        expect(fatal(answer.contains("\"keyframes\"") && answer.contains("\"growth\""))) << answer;
        const std::string text = mcpplibs::os::fs::read(directory / "bounce.json").value_or("");
        const auto model = mlibs::lottie::read(text, "bounce.json");
        expect(fatal(model.has_value())) << (model ? "" : model.error().front().text());
        const auto problems = mlibs::lottie::validate(text, "bounce.json");
        std::string said;
        for (std::size_t index = 0; index < std::min<std::size_t>(problems.size(), 6); ++index) said += problems[index].text() + "\n";
        expect(problems.empty()) << "within the specification's schema: " << said;
        const auto scene = hanim::lottie::import(*model);
        expect(scene.refused.empty());
        auto opened = studio::Studio::open(*hanim::document::read(example(), studio::extensions()));
        expect(fatal(opened.has_value()));
        const int frames = static_cast<int>(scene.out_point);
        expect(eq(frames, static_cast<int>(std::floor(opened->duration().count() * 30 + 1e-9)) + 1));
        std::size_t worst = 0;
        for (int frame = 0; frame < frames; frame += 7) {
            mrender::raster::Surface stage(480, 320), played(480, 320);
            expect(fatal(opened->render(hanim::seconds(frame / 30.0), stage).has_value()));
            mrender::DisplayList list;
            scene.draw_frame(frame, list);
            mrender::CpuRenderer renderer;
            (void)renderer.render(list, played, {}, {.scale = 1});
            std::size_t apart = 0;
            for (int y = 0; y < 320; ++y)
                for (int x = 0; x < 480; ++x) {
                    const auto a = stage.at(x, y), b = played.at(x, y);
                    apart += std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b), std::abs(a.a - b.a)}) > 8;
                }
            worst = std::max(worst, apart);
        }
        // The same shapes through two routes (hanim's prepared program, and Lottie's keys of its baked parts): edges
        // where a float rounds the other way.
        expect(worst * 1000 <= std::size_t{480 * 320}) << std::format("at most {} pixels more than 8 levels apart", worst);
    };

    "a letter's weight: from the thinnest through nine others to the heaviest, and halfway between two weights is the weight halfway"_test = [] {
        const auto of = [](std::string_view objects, std::string_view program) {
            return hanim::document::read(std::format(R"({{"version": 1, "size": [400, 200], "background": "#000000", "objects": [{}], "program": {}}})", objects, program), studio::extensions());
        };
        const auto letter = [](std::string_view id, int weight, bool hidden) {
            return std::format(R"({{"id": "{}", "shape": {{"text": {{"text": "Ham", "size": 120, "weight": {}}}}}, "fill": "#ffffff", "at": [200, 100], "hidden": {}}})", id, weight, hidden);
        };
        std::string objects = letter("w0", 100, false), steps;
        for (int step = 1; step <= 9; ++step) {
            objects += "," + letter(std::format("w{}", step), 100 + step * 88, true);
            steps += std::format(R"({}{{"do": "morph", "object": "w0", "into": "w{}", "duration": 0.1}})", steps.empty() ? "" : ",", step);
        }
        const auto chain = of(objects, std::format(R"({{"do": "sequence", "items": [{}]}})", steps));
        expect(fatal(chain.has_value())) << (chain ? "" : hanim::document::to_text(chain.error()));
        const auto opened = studio::Studio::open(*chain);
        expect(opened.has_value()) << (opened ? "" : hanim::document::to_text(opened.error()));

        const auto between = of(letter("from", 500, false) + "," + letter("into", 700, true), R"({"do": "morph", "object": "from", "into": "into", "duration": 1, "ease": "linear"})");
        const auto weight = of(letter("own", 600, false), R"({"do": "wait", "duration": 1})");
        expect(fatal(between.has_value() && weight.has_value()));
        auto moving = studio::Studio::open(*between), still = studio::Studio::open(*weight);
        expect(fatal(moving.has_value() && still.has_value()));
        mrender::raster::Surface halfway(400, 200), own(400, 200);
        expect(fatal(moving->render(hanim::seconds(0.5), halfway).has_value() && still->render(hanim::seconds(0.5), own).has_value()));
        int worst = 0;
        const auto one = std::as_bytes(halfway.pixels()), other = std::as_bytes(own.pixels());
        for (std::size_t at = 0; at < one.size(); ++at) worst = std::max(worst, std::abs(std::to_integer<int>(one[at]) - std::to_integer<int>(other[at])));
        expect(worst <= 48) << "of 255, at the antialiased edges: " << worst;
    };

    "a window cut live: each way's picture at five moments is the exact coverage of the shapes, at one pixel a unit and at eight"_test = [] {
        for (const std::string_view how : {"unite", "subtract", "intersect", "exclude"}) {
            const auto document = hanim::document::read(live_window(how), studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            auto opened = studio::Studio::open(*document);
            expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
            for (const int scale : {1, 8}) {
                double worst = 0, total = 0;
                std::size_t edges = 0;
                for (const double time : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                    mrender::raster::Surface surface(320 * scale, 200 * scale);
                    expect(fatal(opened->render(hanim::seconds(time), surface, {.scale = static_cast<float>(scale)}).has_value()));
                    for (int y = 0; y < surface.height(); ++y)
                        for (int x = 0; x < surface.width(); ++x) {
                            // A pixel away from every edge is all in or all out; the others are looked at 256 times.
                            const double middle = outside(how, time, (x + 0.5) / scale, (y + 0.5) / scale) * scale;
                            double cover = middle < 0 ? 1 : 0;
                            if (std::abs(middle) < 1) {
                                int in = 0;
                                for (int down = 0; down < 16; ++down)
                                    for (int across = 0; across < 16; ++across)
                                        in += outside(how, time, (x + (across + 0.5) / 16) / scale, (y + (down + 0.5) / 16) / scale) < 0;
                                cover = in / 256.0;
                            }
                            const double apart = std::abs(surface.row(y)[x].r / 255.0 - cover);
                            worst = std::max(worst, apart);
                            if (cover > 0 && cover < 1) total += apart, ++edges;
                        }
                }
                std::println("{} at {}x: coverage apart at most {:.3f}, on {} edge pixels {:.4f} a pixel", how, scale, worst, edges, total / static_cast<double>(edges));
                // A boundary a tenth of a pixel out changes a pixel by a tenth; where two edges cross in one pixel their
                // coverages are multiplied, not intersected, by any rasteriser that takes them one outline at a time.
                expect(worst < 0.3 && total / static_cast<double>(edges) < 0.04) << how << " at " << scale << "x";
            }
            // The outline itself, exactly: every point of its curves on the shapes' boundary.
            double farthest = 0;
            for (const double time : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                const auto parts = opened->baked(hanim::seconds(time));
                expect(fatal(parts.has_value() && parts->size() == 1u)) << "the window alone is drawn";
                const auto& window = parts->front();
                for (const auto& contour : window.contours) {
                    hanim::Vec2 from = contour.start;
                    for (const auto& segment : contour.segments) {
                        for (int step = 0; step <= 32; ++step) {
                            const double t = step / 32.0, u = 1 - t;
                            const double x = u * u * u * from.x + 3 * u * u * t * segment.control1.x + 3 * u * t * t * segment.control2.x + t * t * t * segment.end.x;
                            const double y = u * u * u * from.y + 3 * u * u * t * segment.control1.y + 3 * u * t * t * segment.control2.y + t * t * t * segment.end.y;
                            farthest = std::max(farthest, std::abs(outside(how, time, x + window.local.tx, y + window.local.ty)));
                        }
                        from = segment.end;
                    }
                }
            }
            std::println("{}: the outline's curves are at most {:.4f} units from the shapes' edges", how, farthest);
            expect(farthest < 0.025) << how << ": " << farthest;
        }
    };

    "letters knock out of a card, a view zooms on the cut, and the file says which steps govern it, exported and designed"_test = [] {
        const auto document = hanim::document::read(R"json({"version": 1, "size": [480, 270], "background": "#000000", "objects": [
            {"id": "card", "shape": {"rect": {"size": [360, 160], "radius": 20}}, "fill": "#ffffff", "at": [240, 135]},
            {"id": "word", "shape": {"text": {"text": "cut", "size": 120, "weight": 800, "split": "letters"}}, "fill": "#ffffff", "at": [240, 175]},
            {"id": "knock", "shape": {"combine": {"how": "subtract", "of": ["card", "word"]}}, "fill": "#ffffff"}],
          "program": {"do": "sequence", "items": [{"do": "wait", "duration": 0.5}, {"do": "move_by", "object": "word", "by": [0, 140], "duration": 1, "each": 0.1},
                                                  {"do": "view_to", "at": [240, 135], "zoom": 3, "duration": 0.5}]}})json", studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        const auto white = [&](double time) {
            mrender::raster::Surface surface(480, 270);
            expect(opened->render(hanim::seconds(time), surface).has_value());
            std::size_t count = 0;
            for (const auto& pixel : surface.pixels()) count += pixel.r > 127;
            return count;
        };
        const std::size_t cut = white(0), whole = white(opened->duration().count() - 0.5);
        expect(cut + 4000 < whole) << "the letters are holes, then gone: " << cut << ", " << whole;
        const auto states = *opened->state(hanim::seconds(0));
        const auto letter = find(states, "word.0");
        expect(!letter.drawn && letter.outline && letter.high.x > letter.low.x) << "not drawn itself, its place told";
        expect(find(states, "knock").drawn && find(states, "knock").high.x - find(states, "knock").low.x > 359);
        const auto governing = opened->at(hanim::seconds(1), "knock");
        expect(!governing.empty() && std::ranges::any_of(governing, [](const auto& step) { return step.where.starts_with("/program/items/1"); }))
            << "a step that moves a letter governs what the card shows";
        // Its course baked into Lottie: the outline keyed where it changes.
        const auto directory = std::filesystem::temp_directory_path() / "hanim-combine";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        { std::ofstream(directory / "cut.animation.xdef.json", std::ios::binary) << live_window("subtract"); }
        studio::Documents documents(directory);
        meng::agent::SubjectSession session({&documents});
        const auto asked = [&](const std::string& request) {
            std::string answer;
            session.request(request, [&](std::string_view record) { answer += record; });
            return answer;
        };
        const auto lottie = asked(std::format(R"({{"op":"document.export","file":"cut.animation.xdef.json","out":{}}})", mlibs::quote::json((directory / "cut.json").string())));
        expect(lottie.contains(R"("ok":true)") && lottie.contains(R"("layers":2)")) << lottie;
        const auto props = asked(R"({"op":"props","subject":"document","at":"cut/objects/window"})");
        expect(props.contains("shape/combine/how") && props.contains("shape/combine/of")) << props;
        const auto set = asked(R"({"op":"document.set","node":"cut/objects/window","property":"shape/combine/how","value":"exclude"})");
        expect(set.contains("subtract")) << "changed, the value before told: " << set;
        const auto ring = asked(R"({"op":"document.set","node":"cut/objects/window","property":"shape/combine/of","value":["card","window"]})");
        expect(ring.contains("a ring")) << ring;
    };

    "an object stands where a node is seen through the camera, as near as it is, and carries its particles there"_test = [] {
        const auto document = hanim::document::read(linked_example("spark-and-label"), studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        const double width = document->width, height = document->height;
        const double first = std::sqrt(std::pow(0.0, 2) + std::pow(1.0, 2) + std::pow(6.0, 2));  // the camera's eye to what it first looks at
        std::map<double, hanim::Vec2> played;
        for (const double time : {0.0, 0.7, 1.4, 2.6, 4.2}) {
            // Where the camera of that moment sees the node, worked out here from its pose.
            const auto nodes = opened->world_nodes(hanim::seconds(time));
            expect(fatal(nodes.has_value()));
            const auto spark = std::ranges::find(*nodes, "spark", &studio::Studio::NodePlace::node);
            const hanim::CameraPose pose = opened->camera(hanim::seconds(time));
            const auto view = pose.view();
            const auto in = mlibs::math::point(view, {static_cast<float>(spark->world.translation.x), static_cast<float>(spark->world.translation.y), static_cast<float>(spark->world.translation.z)});
            const double tangent = std::tan(pose.field_of_view / 2), depth = -in.z;
            const double x = (in.x / depth / (tangent * width / height) + 1) / 2 * width, y = (1 - in.y / depth / tangent) / 2 * height;
            const auto states = *opened->state(hanim::seconds(time));
            const auto& halo = find(states, "halo");
            const auto& tag = find(states, "tag");
            expect(std::abs(halo.position.x - x) < 0.01 && std::abs(halo.position.y - y) < 0.01) << time << ": " << halo.position.x << ", " << halo.position.y << " against " << x << ", " << y;
            expect(std::abs(tag.position.y - (y - 40)) < 0.01) << "forty above it";
            expect(std::abs(halo.scale.x - first / depth) < 1e-3) << "as near as it is: " << halo.scale.x << " against " << first / depth;
            expect(std::abs(tag.scale.x - std::pow(first / depth, 0.4)) < 1e-3) << "two fifths as near";
            played[time] = halo.position;
        }
        for (const double time : {4.2, 0.7, 2.6, 0.0, 1.4}) {
            const auto states = *opened->state(hanim::seconds(time));
            expect(find(states, "halo").position.x == played[time].x && find(states, "halo").position.y == played[time].y) << "sought as played: " << time;
        }
        // The grains born as it goes are where it was when each was born: some near where it is now.
        const auto list = opened->display(hanim::seconds(2.6));
        expect(fatal(list.has_value()));
        std::size_t near = 0;
        for (const mrender::Command& command : (*list)->commands())
            if (const auto* grain = std::get_if<mrender::FillRoundRect>(&command))
                near += std::abs(grain->rect.x + grain->rect.width / 2 - played[2.6].x) < 60 && std::abs(grain->rect.y + grain->rect.height / 2 - played[2.6].y) < 60;
        expect(near > 10u) << near << " grains by it";
    };

    "a node's way is its way in the world, seen by the camera as it is, as wide as each place is near, and it can glow"_test = [] {
        const auto of = [](std::string_view more) {
            // (Bloom above white: only what gives off light of its own spreads.)
            return hanim::document::read(std::format(R"json({{"version": 1, "size": [400, 300], "background": "#000000", "look": {{"bloom": {{"threshold": 1.2, "radius": 12, "strength": 0.8}}}}, "objects": [
                {{"id": "way", "shape": {{"trace": {{"of": "spark"}}}}, "stroke": {{"color": "#ffffff", "width": 10}}{}}}],
              "world": {{"camera": {{"at": [0, 0, 5], "look": [0, 0, 0], "fov": 40}}, "nodes": [{{"id": "spark", "mesh": {{"sphere": 0.001}}, "color": "#000000", "at": [-1.5, -0.6, 0.5]}}]}},
              "program": {{"do": "sequence", "items": [{{"do": "place_to", "node": "spark", "to": [1.2, 0.6, -2], "duration": 1, "ease": "linear"}},
                                                      {{"do": "camera_to", "at": [-3.5, 2.5, 3.5], "look": [0, 0, -0.5], "duration": 1, "ease": "linear"}}]}}}})json", more), studio::extensions());
        };
        const auto document = of("");
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        // Where the camera of `time` sees the place the node was at `then`, and how far ahead of it.
        const auto seen = [&](double then, double time) {
            const auto nodes = opened->world_nodes(hanim::seconds(then));
            expect(fatal(nodes.has_value()));
            const auto& at = nodes->front().world.translation;
            const hanim::CameraPose pose = opened->camera(hanim::seconds(time));
            const auto in = mlibs::math::point(pose.view(), {static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z)});
            const double tangent = std::tan(pose.field_of_view / 2), depth = -in.z;
            return std::pair{hanim::Vec2{(in.x / depth / (tangent * 4 / 3) + 1) / 2 * 400, (1 - in.y / depth / tangent) / 2 * 300}, depth};
        };
        const auto picture = [](studio::Studio& of_one, double time) {
            mrender::raster::Surface surface(400, 300);
            expect(of_one.render(hanim::seconds(time), surface).has_value());
            return surface;
        };
        const auto red = [](const mrender::raster::Surface& surface, hanim::Vec2 at) { return static_cast<int>(surface.row(static_cast<int>(at.y))[static_cast<int>(at.x)].r); };
        for (const double time : {1.0, 1.5, 2.0}) {
            const auto frame = picture(*opened, time);
            for (const double then : {0.2, 0.5, 0.8}) {
                const auto [place, depth] = seen(then, time);
                const auto [before, near] = seen(then - 0.02, time);
                const auto [after, far] = seen(then + 0.02, time);
                const double dx = after.x - before.x, dy = after.y - before.y, length = std::sqrt(dx * dx + dy * dy), half = 10.0 * 5 / depth / 2;
                const auto aside = [&](double by) { return hanim::Vec2{place.x - dy / length * by, place.y + dx / length * by}; };
                expect(red(frame, place) > 230) << "on the way (white, as the picture is developed), at " << then << " seen from " << time << ": " << red(frame, place);
                for (const double side : {-1.0, 1.0}) {
                    expect(red(frame, aside(side * (half - 1.2))) > 200) << "as wide as it is near: " << 2 * half << " at " << then << " from " << time;
                    expect(red(frame, aside(side * (half + 1.5))) < 40) << "and no wider: " << 2 * half << " at " << then << " from " << time;
                }
            }
        }
        const auto [early, one] = seen(0.05, 1.0);
        const auto [late, other] = seen(0.05, 2.0);
        expect(std::abs(early.x - late.x) + std::abs(early.y - late.y) > 20) << "the camera moved: the same place of the way is seen elsewhere";
        // Where it was on the screen is unlit, unless the way as it is seen now passes there.
        double nearest = 1e9;
        for (int step = 0; step <= 400; ++step) {
            const auto [place, depth] = seen(step / 400.0, 2.0);
            nearest = std::min(nearest, std::sqrt((place.x - early.x) * (place.x - early.x) + (place.y - early.y) * (place.y - early.y)) - 10.0 * 5 / depth / 2);
        }
        expect(nearest > 2 && red(picture(*opened, 2.0), early) < 40) << "where it was on the screen: " << nearest << " off the way now, " << red(picture(*opened, 2.0), early);
        const auto list = [&](double time) {
            const auto drawn = opened->display(hanim::seconds(time));
            expect(fatal(drawn.has_value()));
            return mrender::encode(**drawn);
        };
        const std::string middle = list(1.5), end = list(2.0);
        expect(list(1.5) == middle && list(2.0) == end) << "sought in any order";
        auto again = studio::Studio::open(*document);
        expect(fatal(again.has_value()));
        const auto straight = again->display(hanim::seconds(1.5));
        expect(straight.has_value() && mrender::encode(**straight) == middle) << "sought at once";
        const auto lit = of(R"(, "glow": 3)");
        expect(fatal(lit.has_value())) << (lit ? "" : hanim::document::to_text(lit.error()));
        auto glowing = studio::Studio::open(*lit);
        expect(fatal(glowing.has_value()));
        const auto [place, depth] = seen(0.5, 1.0);
        const hanim::Vec2 beside{place.x, place.y + 10.0 * 5 / depth + 3};
        expect(red(picture(*glowing, 1.0), beside) > red(picture(*opened, 1.0), beside) + 8) << "its light spreads about it";
        expect(says(of(R"(, "fill": "#fff")").error_or({}), "/objects/0", "no `fill`"));
    };

    "a dot going round draws its sine by itself, exported and said"_test = [] {
        const auto document = hanim::document::read(linked_example("sine-draws-itself"), studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        auto opened = studio::Studio::open(*document);
        expect(fatal(opened.has_value())) << (opened ? "" : hanim::document::to_text(opened.error()));
        const double start = opened->markers()[0].time.count(), drawn = opened->markers()[1].time.count();
        // The pen's height is the dot's at every moment, and the way it has gone is that height against its way across.
        for (const double part : {0.1, 0.35, 0.6, 0.9}) {
            const double time = start + (drawn - start) * part;
            const auto states = *opened->state(hanim::seconds(time));
            expect(std::abs(find(states, "pen").position.y - find(states, "dot").position.y) < 1e-9) << part;
        }
        const auto whole = *opened->state(hanim::seconds(drawn));
        const auto& wave = find(whole, "wave");
        expect(std::abs(wave.low.x - 280) < 0.5 && std::abs(wave.high.x - 600) < 0.5 && std::abs(wave.low.y - 100) < 0.5 && std::abs(wave.high.y - 280) < 0.5)
            << wave.low.x << ", " << wave.low.y << " to " << wave.high.x << ", " << wave.high.y;
        // Every point of its curves against the orbit itself, found by sampling the pen finely.
        const auto parts = opened->baked(hanim::seconds(drawn));
        expect(fatal(parts.has_value()));
        const auto part = std::ranges::find(*parts, "wave/shape", &hanim::lottie::BakedPart::id);
        expect(fatal(part != parts->end() && part->contours.size() == 1u)) << "one way, unbroken";
        std::vector<hanim::Vec2> gone;
        for (int step = 0; step <= 6000; ++step) gone.push_back(find(*opened->state(hanim::seconds(start + (drawn - start) * step / 6000.0)), "pen").position);
        double farthest = 0;
        hanim::Vec2 from = part->contours.front().start;
        for (const auto& segment : part->contours.front().segments) {
            for (const double u : {0.2, 0.5, 0.8}) {
                const double v = 1 - u;
                const hanim::Vec2 on{v * v * v * from.x + 3 * v * v * u * segment.control1.x + 3 * v * u * u * segment.control2.x + u * u * u * segment.end.x,
                                     v * v * v * from.y + 3 * v * v * u * segment.control1.y + 3 * v * u * u * segment.control2.y + u * u * u * segment.end.y};
                double nearest = 1e9;
                for (std::size_t index = 0; index + 1 < gone.size(); ++index) {
                    const hanim::Vec2 a = gone[index], b = gone[index + 1];
                    const double dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy;
                    const double t = length > 0 ? std::clamp(((on.x - a.x) * dx + (on.y - a.y) * dy) / length, 0.0, 1.0) : 0.0;
                    nearest = std::min(nearest, std::sqrt((on.x - a.x - dx * t) * (on.x - a.x - dx * t) + (on.y - a.y - dy * t) * (on.y - a.y - dy * t)));
                }
                farthest = std::max(farthest, nearest);
            }
            from = segment.end;
        }
        std::println("the trace's curves are at most {:.4f} units from the way gone ({} curves)", farthest, part->contours.front().segments.size());
        expect(farthest < 0.1) << farthest;
        const auto directory = std::filesystem::temp_directory_path() / "hanim-links";
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory);
        { std::ofstream(directory / "sine.animation.xdef.json", std::ios::binary) << linked_example("sine-draws-itself"); }
        studio::Documents documents(directory);
        meng::agent::SubjectSession session({&documents});
        std::string answer;
        session.request(std::format(R"({{"op":"document.export","file":"sine.animation.xdef.json","out":{}}})", mlibs::quote::json((directory / "sine.json").string())),
                        [&](std::string_view record) { answer += record; });
        expect(answer.contains(R"("ok":true)") && answer.contains("written as its first colour")) << answer;
    };

    "a sharp picture is the shutter's one look at its middle: a still scene's but for edges, a moving disc where its blur's middle is"_test = [] {
        const auto opened = [](std::string_view program) {
            auto document = hanim::document::read(std::format(R"json({{"version": 1, "size": [200, 80], "background": "#ffffff", "look": {{"shutter": {{"angle": 180}}, "rate": 30}},
                "objects": [{{"id": "disc", "shape": {{"circle": 16}}, "fill": "#000000", "at": [40, 40]}}], "program": {}}})json", program), studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            auto studio = studio::Studio::open(*document);
            expect(fatal(studio.has_value())) << (studio ? "" : hanim::document::to_text(studio.error()));
            return std::move(*studio);
        };
        const auto drawn = [](studio::Studio& studio, double time, bool sharp) {
            mrender::raster::Surface surface(200, 80);
            expect(studio.render(hanim::seconds(time), surface, {.sharp = sharp}).has_value());
            return surface;
        };
        auto still = opened(R"({"do": "wait", "duration": 1})");
        const auto whole = drawn(still, 0.5, false), quick = drawn(still, 0.5, true);
        double worst_inside = 0, worst_edge = 0;
        for (int y = 0; y < 80; ++y)
            for (int x = 0; x < 200; ++x) {
                const double edge = std::abs(std::hypot(x + 0.5 - 40, y + 0.5 - 40) - 16), apart = std::abs(int(whole.at(x, y).r) - int(quick.at(x, y).r));
                (edge > 1.5 ? worst_inside : worst_edge) = std::max(edge > 1.5 ? worst_inside : worst_edge, apart);
            }
        std::println("    a still disc, sharp against whole: {} levels away from its edge, {} on it", worst_inside, worst_edge);
        expect(worst_inside <= 1) << "colour and light are the whole picture's";
        // 1200 units a second: a shutter of half a frame at 30 a second sees 20 of them go by.
        auto moving = opened(R"({"do": "move_by", "object": "disc", "by": [120, 0], "duration": 0.1, "ease": "linear"})");
        const auto blurred = drawn(moving, 0.04, false), sharp = drawn(moving, 0.04, true);
        const auto measured = [](const mrender::raster::Surface& picture) {
            double mass = 0, weighted = 0;
            int partial = 0;
            for (int x = 0; x < 200; ++x) {
                const int dark = 255 - picture.at(x, 40).r;
                mass += dark, weighted += dark * (x + 0.5), partial += dark > 8 && dark < 247;
            }
            return std::pair{weighted / mass, partial};
        };
        const auto [blur_middle, smeared] = measured(blurred);
        const auto [sharp_middle, edges] = measured(sharp);
        std::println("    a moving disc: its middle at {:.2f} blurred ({} columns between), {:.2f} sharp ({})", blur_middle, smeared, sharp_middle, edges);
        expect(std::abs(blur_middle - sharp_middle) < 1) << "the same place";
        expect(edges <= 4 && smeared > 2 * edges) << "one is blurred, the other not";
    };
}};
