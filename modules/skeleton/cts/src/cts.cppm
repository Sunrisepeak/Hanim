// hanim.skeleton.cts — a crowd of characters held to the world contract (mlibs.cts:world, `hanim.skeleton@1`), and
// the procedural biped the tests and the benchmark play: 23 joints (hips, a spine of three, neck and head, two
// arms of four, two legs of four, and a finger), five clips sampled from formulas at 30 keys a second — idle (breathing), walk
// and run (their hips carrying root motion forward), wave (the right arm, for a layer by mask) and lean (the
// spine forward, for an added layer) — and a machine: idle, walk and run by `speed`, a `halt` trigger back to idle.
//
//     mlibs::cts::against({.subject = "hanim.skeleton"}, [] { hanim::skeleton::cts::declare(hanim::skeleton::cts::Family{}); });
export module hanim.skeleton.cts;

import std;
import mlibs.cts;
export import hanim.skeleton;

export namespace hanim::skeleton::cts {

inline constexpr std::string_view contract = "hanim.skeleton@1";

// The biped's skeleton: 22 joints of the body, then chains of five under the hands up to `joints` (a finger by
// default; a benchmark's larger skeletons).
[[nodiscard]] Skeleton biped(std::size_t joints = 23);
// The biped with its five clips (idle, walk, run, wave, lean), compressed by ACL when `compressed`.
[[nodiscard]] std::shared_ptr<Rig> rig(std::size_t joints = 23, bool compressed = true);
// The biped (23 joints) with a body of round limbs its skin bends, and idle, walk, run and wave in place: a .glb's bytes,
// the same on every machine — the character the documents' examples and tests show (hanim's `examples/mannequin.glb`).
[[nodiscard]] std::vector<std::uint8_t> mannequin();
// idle, walk, run; parameters speed (m/s) and halt (a trigger); `inertial`: every transition of it is.
[[nodiscard]] std::shared_ptr<Machine> machine(const Rig& rig, bool inertial = false);
// One state, `move`: a blend space of idle, walk and run by `speed` (m/s), their feet down together.
[[nodiscard]] std::shared_ptr<Machine> strides(const Rig& rig);
// `characters` characters, in rows, each given a speed of its own (some idle, some walking, some running).
[[nodiscard]] Crowd crowd(std::size_t characters = 8, unsigned workers = 0);
// … the same characters on `strides`.
[[nodiscard]] Crowd striders(std::size_t characters = 8, unsigned workers = 0);
// … the same characters on `machine`'s inertial transitions.
[[nodiscard]] Crowd cutters(std::size_t characters = 8, unsigned workers = 0);

// … the characters of `striders`, their feet standing on hills of 10 cm.
[[nodiscard]] Crowd standers(std::size_t characters = 8, unsigned workers = 0);

// The biped with `takes` clips of `seconds` each, made from formulas: strolls that go faster and slower between standing
// and 4 m/s, turning as they go — what motion matching searches.
[[nodiscard]] std::shared_ptr<Rig> stroller(float seconds = 90, std::size_t takes = 4, bool compressed = true);
// Every clip of a `stroller` a take, by its hips and its two feet: 27 numbers a moment.
[[nodiscard]] Matching strolls(const Rig& rig);
// Characters that find their next pose in two strolls of 30 s, each asked to go its own way.
[[nodiscard]] CrowdOf<MatchingStage> wanderers(std::size_t characters = 8, unsigned workers = 0);

// The world contract's adapter: the crowd, stepped; a disturbance is every character sent to run, a wave layered on
// the even ones and a halt on every third.
struct Family {
    unsigned workers = 0;
    enum class On : std::uint8_t { fades, blends, cuts, stands } on = On::fades;  // `crowd`, `striders`, `cutters` or `standers`
    using State = Crowd;
    [[nodiscard]] std::unique_ptr<State> make() const;
    void step(State& state) const { state.step(); }
    void disturb(State& state) const;
    [[nodiscard]] std::uint64_t hash(const State& state) const { return state.state_hash(); }
    [[nodiscard]] std::vector<std::uint8_t> save(const State& state) const { return state.save(); }
    [[nodiscard]] bool restore(State& state, std::span<const std::uint8_t> image) const { return state.restore(image).has_value(); }
    [[nodiscard]] std::unique_ptr<State> branch(const State& state) const { return std::make_unique<State>(state); }
    void read(const State& state) const;
};

// … of the characters that find their next pose; a disturbance is every one asked to go another way, or to stand.
struct Seeking {
    unsigned workers = 0;
    using State = CrowdOf<MatchingStage>;
    [[nodiscard]] std::unique_ptr<State> make() const { return std::make_unique<State>(wanderers(8, workers)); }
    void step(State& state) const { state.step(); }
    void disturb(State& state) const;
    [[nodiscard]] std::uint64_t hash(const State& state) const { return state.state_hash(); }
    [[nodiscard]] std::vector<std::uint8_t> save(const State& state) const { return state.save(); }
    [[nodiscard]] bool restore(State& state, std::span<const std::uint8_t> image) const { return state.restore(image).has_value(); }
    [[nodiscard]] std::unique_ptr<State> branch(const State& state) const { return std::make_unique<State>(state); }
    void read(const State& state) const;
};

void declare(Family family, mlibs::cts::world::Run run = {.frames = 240, .at = 150});
void declare(Seeking seeking, mlibs::cts::world::Run run = {.frames = 240, .at = 150});

}  // namespace hanim::skeleton::cts
