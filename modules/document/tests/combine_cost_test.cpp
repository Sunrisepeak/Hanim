// What a combination costs a frame (a program of its own: it counts allocations with an operator new of its own). A
// frame where nothing it is made of has changed allocates nothing more than one of a document without it, and combines
// nothing; one where something has, two outlines of 200 curves each, is timed and printed (read it from a release build:
// `mcpp test --profile release`).
import std;
import hanim.document;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace document = hanim::document;
using hanim::seconds;

namespace {
std::atomic<std::size_t> allocations{0};
void* allocate(std::size_t size) noexcept {
    allocations.fetch_add(1, std::memory_order_relaxed);
    void* memory = std::malloc(size ? size : 1);
    if (!memory) std::abort();
    return memory;
}
void* allocate(std::size_t size, std::align_val_t alignment) noexcept {
    allocations.fetch_add(1, std::memory_order_relaxed);
    // Where it begins is kept before it: Windows' C library has no `aligned_alloc`.
    const auto align = std::max(static_cast<std::size_t>(alignment), sizeof(void*));
    void* const whole = std::malloc(size + align + sizeof(void*));
    if (!whole) std::abort();
    const auto after = reinterpret_cast<std::uintptr_t>(whole) + sizeof(void*);
    void* const memory = reinterpret_cast<void*>((after + align - 1) / align * align);
    std::memcpy(static_cast<char*>(memory) - sizeof(void*), &whole, sizeof(void*));
    return memory;
}
void release_aligned(void* memory) noexcept {
    if (!memory) return;
    void* whole = nullptr;
    std::memcpy(&whole, static_cast<char*>(memory) - sizeof(void*), sizeof(void*));
    std::free(whole);
}
}  // namespace

void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void* operator new(std::size_t size, std::align_val_t alignment) { return allocate(size, alignment); }
void* operator new[](std::size_t size, std::align_val_t alignment) { return allocate(size, alignment); }
// The forms that may answer nothing too (a sort's spare room asks them): all of a kind or none, or what one runtime
// allocated another frees (AddressSanitizer's alloc-dealloc-mismatch).
void* operator new(std::size_t size, const std::nothrow_t&) noexcept { return allocate(size); }
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept { return allocate(size); }
void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept { return allocate(size, alignment); }
void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept { return allocate(size, alignment); }
void operator delete(void* memory, const std::nothrow_t&) noexcept { std::free(memory); }
void operator delete[](void* memory, const std::nothrow_t&) noexcept { std::free(memory); }
void operator delete(void* memory, std::align_val_t, const std::nothrow_t&) noexcept { release_aligned(memory); }
void operator delete[](void* memory, std::align_val_t, const std::nothrow_t&) noexcept { release_aligned(memory); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete(void* memory, std::align_val_t) noexcept { release_aligned(memory); }
void operator delete[](void* memory, std::align_val_t) noexcept { release_aligned(memory); }
void operator delete(void* memory, std::size_t, std::align_val_t) noexcept { release_aligned(memory); }
void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept { release_aligned(memory); }

namespace {

// A closed outline of `count` cubics about the origin, its radius rippling `waves` times.
std::string blob(int count, double radius, double ripple, int waves) {
    const auto at = [&](double turn) {
        const double r = radius + ripple * std::sin(turn * waves);
        return std::pair{r * std::cos(turn), r * std::sin(turn)};
    };
    const double step = 2 * std::numbers::pi / count;
    std::string path = std::format("M{:.4f} {:.4f}", at(0).first, at(0).second);
    for (int index = 0; index < count; ++index) {
        const auto before = at((index - 1) * step), from = at(index * step), to = at((index + 1) * step), after = at((index + 2) * step);
        path += std::format("C{:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f}", from.first + (to.first - before.first) / 6, from.second + (to.second - before.second) / 6,
                            to.first - (after.first - from.first) / 6, to.second - (after.second - from.second) / 6, to.first, to.second);
    }
    return path + "Z";
}

std::string two_blobs(bool combined) {
    return std::format(R"json({{"version": 1, "size": [640, 360], "objects": [
        {{"id": "a", "shape": {{"path": "{}"}}, "fill": "#2288ff", "at": [260, 180]}},
        {{"id": "b", "shape": {{"path": "{}"}}, "fill": "#ff8800", "at": [330, 180]}}{}],
      "program": {{"do": "sequence", "items": [{{"do": "move_to", "object": "b", "to": [400, 200], "duration": 1, "ease": "linear"}}, {{"do": "wait", "duration": 1}}]}}}})json",
                       blob(200, 120, 6, 17), blob(200, 90, 8, 11),
                       combined ? R"(, {"id": "both", "shape": {"combine": {"how": "subtract", "of": ["a", "b"]}}, "fill": "#ffffff"})" : "");
}

document::Player opened(const std::string& text) {
    const document::Extensions geometry{.formula_reads = {}, .function_reads = {}, .surface_reads = {}, .text = {}, .formula = {}, .graph = {},
                                        .formulas = {}, .world = {}, .links = document::links()};
    auto read = document::read(text, geometry);
    expect(fatal(read.has_value())) << (read ? "" : document::to_text(read.error()));
    auto player = document::Player::open(std::move(*read));
    expect(fatal(player.has_value())) << (player ? "" : document::to_text(player.error()));
    return std::move(*player);
}

// The allocations a record of a still moment makes, once it has been recorded before.
std::size_t still(document::Player& player, mrender::DisplayList& list) {
    for (int warm = 0; warm < 3; ++warm) expect(player.record(seconds(1.5), list).has_value());
    const std::size_t before = allocations.load();
    expect(player.record(seconds(1.5), list).has_value());
    return allocations.load() - before;
}

}  // namespace

UTest cases{"hanim.document.combine_cost", [] {
    "a frame where nothing it is made of changed combines nothing and allocates nothing of its own"_test = [] {
        auto with = opened(two_blobs(true)), without = opened(two_blobs(false));
        mrender::DisplayList first, second;
        const std::size_t drawn = still(with, first), plain = still(without, second);
        std::println("allocations of a still frame: {} with the combination, {} without (its two operands drawn)", drawn, plain);
        expect(drawn <= plain) << drawn << " against " << plain;
        const std::size_t combined = with.combined();
        for (const double time : {1.2, 1.7, 1.9}) expect(with.record(seconds(time), first).has_value());
        expect(eq(with.combined(), combined)) << "all of them after the move: the same outlines";
    };

    "two outlines of 200 curves, combined again at each frame of a move"_test = [] {
        auto with = opened(two_blobs(true)), without = opened(two_blobs(false));
        const auto timed = [](document::Player& player) {
            mrender::DisplayList list;
            std::vector<double> taken;
            for (int frame = 0; frame < 120; ++frame) {
                const auto begun = std::chrono::steady_clock::now();
                expect(player.record(seconds(frame / 120.0), list).has_value());
                taken.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
            }
            std::ranges::sort(taken);
            return std::pair{taken[60], taken[118]};
        };
        const std::size_t before = with.combined();
        const auto [median, tail] = timed(with);
        const auto [plain_median, plain_tail] = timed(without);
        expect(ge(with.combined() - before, std::size_t{119}));
        std::println("a frame's record: {:.3f} ms median, {:.3f} ms p99 with the combination; {:.3f} and {:.3f} without", median, tail, plain_median, plain_tail);
    };
}};
