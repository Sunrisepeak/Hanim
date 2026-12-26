// EV3: the GPU batch of shape morphs on this machine's real GPU, against hanim's own CPU sampler (the lead
// ledger's `motion.gpu.morph-1m.ms`: a morph of 1,000,000 control points). A million control points are 250,000
// cubic segments of about 21,000 prepared morphs (polygons of three to seven corners to others of four to ten). One sample of all of
// them at one progress is timed three ways, the sides alternating round by round in one job:
//
//   hanim-gpu   `ShapeBatch::record`, submit, wait: the points on the device, where a draw would read them;
//   hanim-gpu-read  the same and the points read back (8 MB), where the CPU is to have them;
//   hanim-cpu   `PreparedShapeMorph::sample` of every morph into the cubics, on one thread.
//
// Asked for by OMUI_BENCH=1 (the full size and 31 rounds, a line of JSON a series and a round on stdout for
// `lead sample`); otherwise a small batch is held to the CPU's answer and the numbers are printed, nothing judged.
// On the real GPU: `mlibs-devtools gpu --real -- mcpp test -p sunrisepeak.hanim.studio morph_gpu_bench`.
import std;
import mlibs.stats;
import mlibs.rhi;
import mrender.rhi.sdl;
import hanim.core;
import hanim.rhi;
import mlibs.testing;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace rhi = mlibs::rhi;
using namespace hanim;

namespace {

std::vector<ShapeSegment> polygon(int corners, double radius, double turn, Vec2& start) {
    std::vector<ShapeSegment> edges;
    for (int corner = 0; corner <= corners; ++corner) {
        const double angle = turn + 2 * std::numbers::pi * corner / corners;
        const Vec2 at{radius * std::cos(angle), radius * std::sin(angle)};
        if (corner == 0) start = at;
        else edges.push_back(ShapeSegment::line(at));
    }
    edges.pop_back();
    return edges;
}

// Morphs between polygons of three to seven corners and of four to ten (as hanim.rhi's suite makes them).
std::vector<PreparedShapeMorph> plans(std::size_t count) {
    std::vector<PreparedShapeMorph> result;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        Vec2 from_start{}, to_start{};
        const auto from = polygon(3 + static_cast<int>(index % 5), 20 + static_cast<double>(index % 13), 0.1 * static_cast<double>(index), from_start);
        const auto to = polygon(4 + static_cast<int>(index % 7), 30 + static_cast<double>(index % 11), -0.07 * static_cast<double>(index), to_start);
        if (auto plan = PreparedShapeMorph::prepare({from_start, from}, {to_start, to}, {})) result.push_back(std::move(*plan));
    }
    return result;
}

double milliseconds(std::chrono::steady_clock::duration span) { return std::chrono::duration<double, std::milli>(span).count(); }

}  // namespace

static UTest cases{"hanim.rhi.morph.bench", [] {
    "a million control points morphed on the device: the same points as the CPU's, and what each takes"_test = [] {
        const bool full = mcpplibs::os::env::get("OMUI_BENCH") == "1";
        mrender::rhi::sdl::Options options;
        options.formats = hanim::gpu::shader_formats();
        options = environment_options(std::move(options));
        auto device = mrender::rhi::sdl::create(options);
        if (!device) {
            if (mrender::rhi::sdl::device_required()) expect(false) << std::format("OMUI_REQUIRE_GPU=1 and no device: {}", device.error().message);
            else std::println("  no GPU device here ({}); set OMUI_REQUIRE_GPU=1 to make that a failure", device.error().message);
            return;
        }
        const auto& caps = (*device)->caps();
        const std::size_t count = full ? 21100 : 2000;
        const auto morphs = plans(count);
        if (!(expect(eq(morphs.size(), count)))) return;
        auto batch = hanim::gpu::ShapeBatch::prepare(**device, morphs);
        if (!(expect(batch.has_value()) << (batch ? "" : batch.error().message))) return;
        const std::size_t points = (*batch)->segments() * 4;
        const auto output = (*device)->create(rhi::BufferDesc{.size = static_cast<std::uint32_t>((*batch)->floats() * 4), .usage = rhi::BufferUsage::compute_write});
        if (!(expect(output.has_value()))) return;
        std::vector<float> back((*batch)->floats());
        std::vector<ShapeCubic> cubics;
        for (const auto& morph : morphs) cubics.resize(std::max(cubics.size(), morph.segment_count()));
        // Where the CPU keeps its cubics: a plan after another, so that the sampler is not timed allocating.
        std::vector<std::vector<ShapeCubic>> kept(morphs.size());
        for (std::size_t index = 0; index < morphs.size(); ++index) kept[index].resize(morphs[index].segment_count());

        const auto on_device = [&](double progress, bool read) {
            const auto begun = std::chrono::steady_clock::now();
            rhi::CommandList list;
            if (!(*batch)->record(list, progress, *output)) return -1.0;
            const auto submitted = (*device)->submit(list);
            if (!submitted) return -1.0;
            if (read) {
                if (!(*device)->read(*output, 0, std::as_writable_bytes(std::span(back)))) return -1.0;
            } else if (!(*device)->wait(*submitted)) {
                return -1.0;
            }
            return milliseconds(std::chrono::steady_clock::now() - begun);
        };
        const auto on_cpu = [&](double progress) {
            const auto begun = std::chrono::steady_clock::now();
            for (std::size_t index = 0; index < morphs.size(); ++index)
                if (!morphs[index].sample(progress, kept[index])) return -1.0;
            return milliseconds(std::chrono::steady_clock::now() - begun);
        };

        // The same points: every control point of every morph, at a progress, within the float error of the GPU.
        double largest = 0;
        if (on_device(0.37, true) < 0 || on_cpu(0.37) < 0) { expect(false) << "a sample was refused"; return; }
        for (std::size_t plan = 0; plan < morphs.size(); ++plan) {
            const auto first = (*batch)->first_segments()[plan];
            for (std::size_t segment = 0; segment < kept[plan].size(); ++segment) {
                const auto& cubic = kept[plan][segment];
                const std::array at{cubic.start, cubic.control1, cubic.control2, cubic.end};
                for (std::size_t point = 0; point < 4; ++point) {
                    const auto place = ((first + segment) * 4 + point) * 2;
                    largest = std::max({largest, std::abs(back[place] - at[point].x), std::abs(back[place + 1] - at[point].y)});
                }
            }
        }
        std::println("  {} morphs, {} control points on {}: the largest difference from the CPU's {:.2e}", morphs.size(), points, caps.device, largest);
        expect(lt(largest, 1e-4)) << "within the float error";

        const int rounds = full ? 31 : 5, warm = full ? 5 : 1;
        std::vector<double> gpu, gpu_read, cpu;
        for (int round = -warm; round < rounds; ++round) {
            const double progress = 0.05 + 0.9 * static_cast<double>((round + warm) % 19) / 19.0;  // a different progress each round
            const double a = on_device(progress, false), b = on_device(progress, true), c = on_cpu(progress);
            if (a < 0 || b < 0 || c < 0) { expect(false) << "a sample was refused"; return; }
            if (round >= 0) gpu.push_back(a), gpu_read.push_back(b), cpu.push_back(c);
        }
        std::println("  one sample of {} points, {} rounds alternating: device {:.3f} ms (p95 {:.3f}), device and read back {:.3f} ms (p95 {:.3f}), the CPU on one thread {:.3f} ms (p95 {:.3f})", points, rounds, mlibs::stats::quantile_of(gpu, 0.5),
                     mlibs::stats::quantile_of(gpu, 0.95), mlibs::stats::quantile_of(gpu_read, 0.5), mlibs::stats::quantile_of(gpu_read, 0.95), mlibs::stats::quantile_of(cpu, 0.5), mlibs::stats::quantile_of(cpu, 0.95));
        if (full) {
            const auto line = [&](std::string_view series, const std::vector<double>& values) {
                std::println("{{\"series\":\"{}\",\"scene\":\"morph-1m\",\"points\":{},\"median_ms\":{:.6f},\"p95_ms\":{:.6f},\"device\":\"{}\"}}", series, points, mlibs::stats::quantile_of(values, 0.5), mlibs::stats::quantile_of(values, 0.95), caps.device);
            };
            line("hanim-gpu", gpu);
            line("hanim-gpu-read", gpu_read);
            line("hanim-cpu", cpu);
        }
        static_cast<void>((*device)->wait_idle());
        (*device)->destroy(*output);
    };
}};
