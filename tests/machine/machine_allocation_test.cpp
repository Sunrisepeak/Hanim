// hanim.machine's budget (HA1): a machine advanced frame by frame allocates nothing (a program of its own: it counts
// every allocation through operator new).
import std;
import hanim.core;
import hanim.machine;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace hm = hanim::machine;
namespace sc = mlibs::statechart;
using hanim::seconds;

namespace {
std::atomic<std::size_t> allocations{0};
}
void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    if (auto* p = std::malloc(size ? size : 1)) return p;
    std::abort();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

static UTest cases{"hanim machine allocation", [] {
    "advancing a machine allocates nothing, dwells and crossfades on the way"_test = [] {
        sc::Builder b;
        const auto a = b.state("a"), c = b.state("c"), d = b.state("d");
        b.transition({.from = a, .to = c, .after = sc::flicks(0.3)});
        b.transition({.from = c, .to = d, .after = sc::flicks(0.2)});
        b.transition({.from = d, .to = a, .after = sc::flicks(0.25)});
        auto chart = b.build();
        expect(chart.has_value());
        if (!chart) return;
        auto description = std::make_shared<hm::Description>();
        description->chart = std::move(*chart);
        description->plays = {std::nullopt, hm::Play{.source = 1, .length = seconds{0.5}}, hm::Play{.source = 2}, hm::Play{.source = 3, .length = seconds{0.1}, .loop = false}};
        description->blend = {.fade = seconds{0.15}};
        auto machine = *hm::Machine::start(description);
        machine.advance(seconds{1.0 / 120});
        const std::size_t before = allocations.load();
        double mixed = 0;
        for (int frame = 0; frame < 2400; ++frame) {
            machine.advance(seconds{1.0 / 120});
            for (const auto& source : machine.sources()) mixed += source.weight * source.time.count();
        }
        const std::size_t made = allocations.load() - before;
        expect(eq(made, std::size_t{0})) << mixed;
        expect(machine.run().active(a) || machine.run().active(c) || machine.run().active(d)) << "it went round";
    };
}};
