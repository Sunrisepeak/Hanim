// The world of a document drawn on a device (Studio::draw), what a window shows under the plane's objects, held to the CPU
// reference that `render` composes: where a world node drew a pixel and no object of the plane covers it, the device's colour
// is the reference's within a few levels. With OMUI_REQUIRE_GPU=1 (CI) a missing device fails; otherwise it is said and the
// case passes vacuously.
import std;
import hanim.studio;
import mlibs.rhi;
import mrender.rhi.sdl;
import mrender.film;
import mlibs.testing;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace studio = hanim::studio;
namespace rhi = mlibs::rhi;
using hanim::seconds;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

}  // namespace

static UTest cases{"hanim.studio.world.device", [] {
    "the world on the device at three moments: the reference's colours where a node drew, the second call on the same film"_test = [] {
        mrender::rhi::sdl::Options options;
        options.formats = mrender::film::Film::shader_formats();
        options = environment_options(std::move(options));  // OMUI_VULKAN_LIBRARY, OMUI_GPU_VIDEO_DRIVER
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        rhi::Device& on = **device;
        std::println("device: {}{}", on.caps().device, on.caps().software ? " (software)" : "");
        // A world of shapes; and one with a character, whose corners the device moves by its joints' matrices.
        for (const std::string_view example : {"world-orbit", "character-reach"}) {
            auto document = hanim::document::read(mcpplibs::os::fs::read(examples / std::format("{}.animation.xdef.json", example)).value_or(""), studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            document->directory = examples;
            auto stage = studio::Studio::open(*document);
            expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
            const auto width = static_cast<std::uint32_t>(document->width), height = static_cast<std::uint32_t>(document->height);
            const auto colour = on.create(rhi::TextureDesc{rhi::Format::rgba8_unorm, width, height, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "world.colour"});
            expect(fatal(colour.has_value()));
            for (const double time : {0.0, 1.25, 3.0}) {
                const auto drawn = stage->draw(seconds(time), on, *colour, width, height);
                expect(fatal(drawn.has_value())) << (drawn ? "" : hanim::document::to_text(drawn.error()));
                expect(on.wait_idle().has_value());
                auto pixels = on.read(*colour, rhi::Region{0, 0, width, height});
                expect(fatal(pixels.has_value())) << (pixels ? "" : pixels.error().message);
                // The reference at the same moment, each pixel saying what drew it.
                mrender::raster::Surface reference(static_cast<int>(width), static_cast<int>(height));
                expect(fatal(stage->render(seconds(time), reference, {.scale = 1, .objects = true}).has_value()));
                std::size_t compared = 0, off = 0;
                for (std::uint32_t y = 0; y < height; ++y)
                    for (std::uint32_t x = 0; x < width; ++x) {
                        const int column = static_cast<int>(x), row = static_cast<int>(y);
                        if (!stage->world_at(column, row) || stage->object_at(column, row, static_cast<int>(width))) continue;
                        const auto& want = reference.at(column, row);
                        const auto* got = reinterpret_cast<const std::uint8_t*>(pixels->data()) + (static_cast<std::size_t>(y) * width + x) * 4;
                        const int most = std::max({std::abs(int(got[0]) - int(want.r)), std::abs(int(got[1]) - int(want.g)), std::abs(int(got[2]) - int(want.b))});
                        ++compared;
                        off += most > 6;
                    }
                std::println("{} at {} s: {} pixels of the world compared, {} past 6 levels", example, time, compared, off);
                expect(compared > 2000) << "the world's nodes are in the picture";
                expect(static_cast<double>(off) < 0.005 * static_cast<double>(compared)) << std::format("{} of {} past 6 levels", off, compared);
            }
            static_cast<void>(on.wait_idle());
            on.destroy(*colour);
        }
    };
}};
