// A document seen through its look on a device: the picture the CPU draws — a shutter open on points that go, a lamp that
// moves and lights them, its shadows, the air, a glowing line of the plane — by the one film both are drawn through
// (mrender.film), its frames several at once and begun ahead (Frames), and the drawing a window shows (Documents::drawn).
// With OMUI_REQUIRE_GPU=1 (CI) a missing device fails; otherwise it is said and the case passes vacuously.
import std;
import hanim.studio;
import mlibs.rhi;
import mrender.film;
import mrender.raster;
import mrender.rhi.sdl;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace studio = hanim::studio;
namespace rhi = mlibs::rhi;
using mrender::raster::Surface;

namespace {

constexpr int width = 480, height = 270;
constexpr std::string_view film = R"({"version": 1, "size": [480, 270], "background": "#04060f",
  "look": {"bloom": {"threshold": 0.7, "radius": 9, "strength": 0.6}, "shutter": {"angle": 180, "samples": 8}, "rate": 24, "vignette": 0.3, "exposure": 1.1, "grade": {"contrast": 1.05},
           "air": {"haze": 0.12, "fade": 14}},
  "world": {"camera": {"at": [0, 1.2, 4.6], "look": [0, 0.6, 0], "fov": 42}, "light": [-0.4, -1, -0.5], "shadows": true, "reflections": true, "nodes": [
     {"id": "floor", "mesh": {"box": [12, 0.1, 12]}, "color": "#20242c", "roughness": 0.25, "at": [0, -0.05, 0]},
     {"id": "block", "mesh": {"box": [0.7, 1.1, 0.5]}, "color": "#9aa4c0", "at": [-1.1, 0.56, -0.4]},
     {"id": "lamp", "mesh": {"sphere": 0.13}, "color": "#ff8a3a", "glow": 5, "reach": 4, "at": [0.2, 0.9, 0.6]},
     {"id": "dust", "mesh": {"cloud": {"count": 6000, "size": 0.018, "light": 0.5, "color": "#ffc890", "form": {"sphere": 0.55}}}, "at": [1.1, 0.8, 0]}]},
  "objects": [{"id": "line", "shape": {"line": [[140, 236], [340, 236]]}, "stroke": {"color": "#ffb070", "width": 3}, "glow": 1.5}],
  "program": {"do": "parallel", "items": [
     {"do": "place_to", "node": "lamp", "to": [-0.4, 1.4, 0.8], "duration": 1.2},
     {"do": "sequence", "items": [{"do": "wait", "duration": 0.3}, {"do": "burst", "node": "dust", "from": [0.4, 0, 0.4], "speed": [2.5, 1], "gravity": 3, "color": "#ff7a20", "duration": 1}]}]}})";

std::unique_ptr<rhi::Device> device_here() {
    mrender::rhi::sdl::Options options;
    options.formats = mrender::film::Film::shader_formats();
    options = environment_options(std::move(options));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
    auto device = mrender::rhi::sdl::create(options);
    if (device) return std::move(*device);
    if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
    else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
    return nullptr;
}
studio::Studio opened(std::string_view of = film) {
    const auto document = hanim::document::read(of, studio::extensions());
    expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
    auto made = studio::Studio::open(*document);
    expect(fatal(made.has_value())) << (made ? "" : hanim::document::to_text(made.error()));
    return std::move(*made);
}
// How two pictures differ: the share of the pixels more than 6 levels apart, and the largest difference of the means of
// 8 × 8 pixels.
struct Apart {
    double past = 0, block = 0;
};
Apart apart(const Surface& one, const Surface& other) {
    std::size_t past = 0;
    std::vector<std::array<double, 3>> blocks(static_cast<std::size_t>((width / 8) * (height / 8)));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const auto a = one.at(x, y), b = other.at(x, y);
            const std::array<int, 3> by{a.r - b.r, a.g - b.g, a.b - b.b};
            past += std::ranges::any_of(by, [](int part) { return std::abs(part) > 6; });
            if (x / 8 < width / 8 && y / 8 < height / 8)
                for (std::size_t part = 0; part < 3; ++part) blocks[static_cast<std::size_t>(y / 8 * (width / 8) + x / 8)][part] += by[part] / 64.0;
        }
    Apart out{.past = static_cast<double>(past) / (width * height)};
    for (const auto& block : blocks)
        for (const double part : block) out.block = std::max(out.block, std::abs(part));
    return out;
}

}  // namespace

static UTest cases{"hanim.studio.light.device", [] {
    "a film of light on the device is the CPU's picture: points that go, a lamp and its shadows, the air, the plane's glow; whole and sharp"_test = [] {
        const auto device = device_here();
        if (!device) return;
        auto stage = opened();
        expect(fatal(stage.developed()));
        for (const bool sharp : {false, true})
            for (const double time : {0.1, 0.55, 1.0}) {
                Surface reference(width, height), drawn(width, height);
                expect(fatal(stage.render(hanim::seconds(time), reference, {.sharp = sharp}).has_value()));
                const auto done = stage.render(hanim::seconds(time), drawn, {.sharp = sharp, .device = device.get()});
                expect(fatal(done.has_value())) << (done ? "" : hanim::document::to_text(done.error()));
                const Apart by = apart(drawn, reference);
                std::println("at {} s{}: {:.3f} % past 6 levels, a block of 8 x 8 by {:.2f}", time, sharp ? ", sharp" : "", by.past * 100, by.block);
                expect(by.past <= 0.01) << time;
                expect(by.block <= 3) << time;
            }
    };

    "its frames, drawn several at once and begun before they are asked for, are the frames drawn one by one"_test = [] {
        const auto device = device_here();
        if (!device) return;
        rhi::SharedDevice shared(*device);
        std::vector<double> times;
        for (int index = 0; index < 20; ++index) times.push_back(index / 24.0);
        auto stage = opened();
        studio::Frames ahead(opened(), {.times = times, .device = &shared}), asked(opened(), {.times = times, .device = &shared});
        ahead.begin(6);
        for (std::size_t index = 6; index < times.size(); ++index) {
            Surface alone(width, height);
            expect(fatal(stage.render(hanim::seconds(times[index]), alone, {.device = &shared}).has_value()));
            const auto one = ahead.frame(index), other = asked.frame(index);
            expect(fatal(one.has_value() && other.has_value())) << index;
            expect(eq((*one)->hash(), alone.hash()) && eq((*other)->hash(), alone.hash())) << index;
        }
    };

    "a world seen through no look: a moment's picture is that moment's, whatever was drawn before it; a frame may be asked for again"_test = [] {
        const auto device = device_here();
        if (!device) return;
        constexpr std::string_view bare = R"({"version": 1, "size": [480, 270], "background": "#04060f",
  "world": {"camera": {"at": [0, 1.2, 4.6], "look": [0, 0.6, 0], "fov": 42}, "light": [-0.4, -1, -0.5], "shadows": true, "reflections": true, "nodes": [
     {"id": "floor", "mesh": {"box": [12, 0.1, 12]}, "color": "#20242c", "roughness": 0.25, "at": [0, -0.05, 0]},
     {"id": "block", "mesh": {"box": [0.7, 1.1, 0.5]}, "color": "#9aa4c0", "at": [-1.1, 0.56, -0.4]},
     {"id": "lamp", "mesh": {"sphere": 0.13}, "color": "#ff8a3a", "glow": 5, "reach": 4, "at": [0.2, 0.9, 0.6]}]},
  "objects": [],
  "program": {"do": "place_to", "node": "lamp", "to": [-0.4, 1.4, 0.8], "duration": 1.2}})";
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "light.colour"});
        expect(fatal(colour.has_value()));
        const auto at = [&](studio::Studio& stage, double time) {
            const auto done = stage.draw(hanim::seconds(time), *device, *colour, width, height);
            expect(fatal(done.has_value())) << (done ? "" : hanim::document::to_text(done.error()));
            Surface out(width, height);
            expect(device->read(*colour, {0, 0, width, height}, std::as_writable_bytes(out.pixels())).has_value());
            return out.hash();
        };
        auto fresh = opened(bare), used = opened(bare);
        expect(fatal(!fresh.developed()));
        Surface before(width, height);
        expect(fatal(used.render(hanim::seconds(0.9), before, {}).has_value()));
        expect(at(used, 0.5) == at(fresh, 0.5));
        fresh.device_leaves(), used.device_leaves();

        std::vector<double> times;
        for (int index = 0; index < 8; ++index) times.push_back(index / 24.0);
        studio::Frames frames(opened(bare), {.times = times, .scale = 0.25f});
        for (const std::size_t index : {0uz, 0uz, 1uz, 1uz, 2uz}) expect(frames.frame(index).has_value()) << index;
        device->destroy(*colour);
    };

    "what a window shows of it is drawn whole on the window's device, sharp while its moment moves"_test = [] {
        const auto device = device_here();
        if (!device) return;
        const auto directory = scratch_dir("light-device");
        std::ofstream(directory / "film.animation.xdef.json", std::ios::binary) << film;
        studio::Documents documents(directory);
        double now = 10;
        documents.clock([&now] { return now; });
        const auto colour = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "light.colour"});
        expect(fatal(colour.has_value()));
        const auto shown = [&](double time) {
            auto drawing = documents.drawn("film", time);
            expect(fatal(drawing.has_value())) << (drawing ? "" : drawing.error());
            expect(!drawing->list && drawing->world) << "all of it is on the device";
            const auto done = drawing->world(*device, *colour, width, height);
            expect(fatal(done.has_value())) << (done ? "" : done.error());
            Surface out(width, height);
            expect(device->read(*colour, {0, 0, width, height}, std::as_writable_bytes(out.pixels())).has_value());
            return std::pair{drawing->sharp, std::move(out)};
        };
        auto stage = opened();
        const auto alone = [&](double time, bool sharp) {
            Surface out(width, height);
            expect(fatal(stage.render(hanim::seconds(time), out, {.sharp = sharp, .device = device.get()}).has_value()));
            return out;
        };
        expect(shown(0.5).first) << "just read: sharp, at once";
        now += 1;
        const auto first = shown(0.5);
        expect(!first.first && first.second.hash() == alone(0.5, false).hash()) << "it stands: whole";
        now += 1;
        const auto moved = shown(0.6);
        expect(moved.first && moved.second.hash() == alone(0.6, true).hash()) << "it moves: sharp";
        now += 1;
        const auto stood = shown(0.6);
        expect(!stood.first && stood.second.hash() == alone(0.6, false).hash()) << "and whole once it stands";
        // The device goes, as a window's does (lost, or the window closed): nothing of the documents is left on it, and they
        // are drawn again on whatever comes.
        stage.device_leaves();
        documents.device_leaves();
        static_cast<void>(device->wait_idle());
        expect(device->live() == 1u) << "the target alone: " << device->live();
        now += 1;
        const auto anew = shown(0.6);
        expect(!anew.first && anew.second.hash() == stood.second.hash()) << "drawn anew, the same";
        documents.device_leaves();
        stage.device_leaves();
        static_cast<void>(device->wait_idle());
        device->destroy(*colour);
        expect(device->live() == 0u);
    };
}};
