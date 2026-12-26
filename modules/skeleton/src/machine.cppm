// hanim.skeleton:machine — the stage built in: a state machine by parameters, whose states play clips or blend spaces and
// whose transitions fade or go over by inertia; and the characters that run a stage, one or a crowd.
export module hanim.skeleton:machine;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.core;
import hanim.machine;
import mcpplibs.os;
import :clip;
import :standing;
import :player;

export namespace hanim::skeleton {

// ── blend spaces ─────────────────────────────────────────────────────────

// Clips placed along a line or over a plane of a machine's parameters (how fast; how fast and which way), mixed by
// where the parameters are: on a line the two either side, on a plane the three about it, past their edge the nearest
// of it. They go round together — each is at the same stretch between its markers of `sync`, so a foot is down in all
// of them at once — and what they move by together over a lap is what the parameters ask, exactly, when each stands at
// what its own clip moves by: no foot slides to make up a difference.
struct BlendSpace {
    struct Sample {
        std::uint32_t     clip = 0;
        mlibs::math::Vec2 at{};  // where its parameters are (a line's: x): a walk of 1.4 m/s stands at 1.4
        float             speed = 1;
    };
    std::string                  name;
    std::vector<Sample>          samples;
    std::uint32_t                across = 0;  // the machine's parameter x is
    std::optional<std::uint32_t> along;       // … and y; none: a line
    std::vector<std::string>     sync;        // the names of the markers the clips meet at; a clip that has none of them is cut evenly
    float                        settle = 0.1f;  // seconds to come half of the way to a parameter written, so a jump of it is none of the pose; 0: at once
};

// A blend space ready for a rig: a pure function of where its parameters are and how far round it is.
class Space {
public:
    // Refused: no sample, a clip the rig has not or of no length, two samples at one place, a speed not above 0, clips
    // whose markers come in another order.
    [[nodiscard]] static std::expected<Space, Error> make(const BlendSpace& space, const Rig& rig);

    // What is mixed at a place: at most three samples, their weights above 0 and adding to 1; at a sample's own place it
    // alone. They change without a jump as the place moves.
    struct Shares {
        std::array<std::uint32_t, 3> samples{};
        std::array<float, 3>         weights{};
        std::uint32_t                count = 0;
    };
    [[nodiscard]] Shares at(mlibs::math::Vec2 place) const noexcept;

    // How far round: whole numbers at the markers, `round()` of them to a lap.
    [[nodiscard]] double round() const noexcept { return static_cast<double>(stretches_); }
    // `seconds` on from `phase` with these shares (not taken back into a lap).
    [[nodiscard]] double advanced(double phase, const Shares& shares, double seconds) const noexcept;
    // Where a sample's clip is at a phase, in its own seconds from the start of its first lap.
    [[nodiscard]] double seconds(std::uint32_t sample, double phase) const noexcept;
    [[nodiscard]] double duration(std::uint32_t sample) const noexcept { return clips_[sample].duration; }

private:
    struct Placed {
        double              duration = 0, speed = 1;
        std::vector<double> starts;  // each stretch's start, in the clip's seconds, and the last one's end
    };
    std::vector<Placed>    clips_;
    std::size_t            stretches_ = 1;
    mlibs::geom::Delaunay  joined_;
};

// ── the state machine ────────────────────────────────────────────────────

struct State {
    std::string   name;
    std::uint32_t clip = 0;
    float         speed = 1;
    bool          loop = true;
    std::optional<std::uint32_t> space;  // one of the machine's blend spaces, played instead of `clip` (round and round)
};
// What lets a transition happen: a parameter above or below a value, a trigger set, the state's clip played through.
struct Condition {
    enum class Kind : std::uint8_t { above, below, trigger, ended } kind = Kind::above;
    std::uint32_t parameter = 0;
    float         value = 0;
};
inline constexpr std::uint32_t any_state = 0xffffffffu;
struct Transition {
    std::uint32_t          from = any_state;  // a state, or any (not into itself)
    std::uint32_t          to = 0;
    float                  fade = 0.2f;  // seconds the next state fades in over
    Ease                   ease = ease::smoothstep;
    std::vector<Condition> when;  // every one
    bool                   inertial = false;  // the next state at once, the pose gone over to it by its own inertia in `fade` seconds (no ease); else the two mixed
};
struct Machine {
    std::vector<State>       states;
    std::vector<Transition>  transitions;  // the first whose conditions hold, in order
    std::vector<std::string> parameters;   // a trigger is a parameter set to 1 and cleared when a transition takes it
    std::uint32_t            initial = 0;
    std::vector<BlendSpace>  spaces;
    // Refused: a clip the rig has not, a state, parameter, space or transition that names what is not there.
    [[nodiscard]] std::expected<void, Error> check(const Rig& rig) const;
    [[nodiscard]] bool inertial() const noexcept;  // a transition of it is
    [[nodiscard]] std::optional<std::uint32_t> state(std::string_view name) const noexcept;
    [[nodiscard]] std::optional<std::uint32_t> parameter(std::string_view name) const noexcept;
};

// A machine ready for a rig (`compile`): its chart (mlibs.statechart's, states in a tree under the root) and what its
// states play, on hanim's machine; made once and shared by the characters that run it.
struct Compiled;
[[nodiscard]] std::expected<std::shared_ptr<const Compiled>, Error> compile(const Machine& machine, const Rig& rig);

// The machine as a stage, run on hanim's machine over mlibs.statechart: one state plays; a transition fades the next
// one in over its time and the ones before out, nested (a fade interrupted carries on from the mix as it was
// going: no jump). A transition is taken as soon as its conditions hold — at the write that makes them hold, or at the
// instant a clip's end falls due — and a chain of them in one instant is taken in that instant.
class MachineStage {
public:
    static constexpr std::size_t sources = 8;  // the states that can play at once: hanim's machine keeps as many

    MachineStage(std::shared_ptr<const Machine> machine, std::shared_ptr<const Compiled> compiled);

    void advance(const Rig& rig, float seconds, Choice& choice);
    void save(Image& image) const;
    [[nodiscard]] bool restore(Reading& reading);
    // Room for what a step takes, which a copy does not keep: none is asked for while it steps.
    void reserve();

    // A parameter's value (a trigger: 1 sets it); refused: a name the machine has not.
    std::expected<void, Error> set(std::string_view parameter, float value);
    // To a state now, over `fade` seconds (an agent's or a game's own choice: no condition asked), mixed or `inertial`;
    // refused: inertial where no transition of the machine is (its characters keep no pose to go on from).
    std::expected<void, Error> go(std::string_view state, float fade = 0.2f, bool inertial = false);
    [[nodiscard]] bool inertial() const noexcept { return machine_->inertial(); }

    [[nodiscard]] const Machine& machine() const noexcept { return *machine_; }
    [[nodiscard]] std::uint32_t current() const noexcept;
    [[nodiscard]] std::span<const float> parameters() const noexcept { return values_; }
    // Seconds the current state has played, and how far its fade in is (1: done, as an inertial one is at once).
    [[nodiscard]] float played() const noexcept;
    [[nodiscard]] float faded() const noexcept;
    // The last transition taken (its index; any_state: none yet, or `go`), and the step count when.
    struct Taken {
        std::uint32_t transition = any_state, from = any_state, to = any_state;
        std::uint64_t step = 0;
    };
    [[nodiscard]] const Taken& last() const noexcept { return last_; }
    // The machine under it, for what it knows (its run, the sources and their weights, its digest).
    [[nodiscard]] const hanim::machine::Machine& running() const noexcept { return *run_; }

private:
    // A source of the last step: whose it was and how long it had played, for what a lap and a step back are.
    struct Seen {
        std::uint32_t     state = 0;
        std::int64_t      entered = 0;
        double            elapsed = 0;
        float             time = 0;
        double            phase = 0;  // a blend space's: how far round it is, and where its parameters have settled to
        mlibs::math::Vec2 place{};
    };
    // What the writes and the time since took: the last of them is `last_`, a trigger's condition is cleared.
    void took(std::uint64_t step);
    // A blend space's clips at a source's moment, each by its share of `weight`; `now` keeps where it is.
    void mixed(const BlendSpace& space, const Space& made, const Seen* before, double speed, float weight, Seen& now, Choice& choice) const;
    // A parameter's value into the machine's input.
    void write(std::uint32_t parameter, float value);

    std::shared_ptr<const Machine>           machine_;
    std::shared_ptr<const Compiled>          compiled_;
    std::optional<hanim::machine::Machine>   run_;
    std::vector<float>                       values_;
    std::array<Seen, sources>                seen_{};
    std::uint32_t                            seen_count_ = 0;
    std::uint64_t                            steps_ = 0;
    Taken                                    last_;
    float                                    cut_ = 0;  // an inertial transition taken since the last step: its seconds
};

// A character: a stage and a player.
template <PoseStage Stage>
struct Actor {
    Stage  stage;
    Player player;
    Actor(std::shared_ptr<const Rig> rig, Stage chooser) : stage(std::move(chooser)), player(std::move(rig), cuts(stage)) {}
    [[nodiscard]] static bool cuts(const Stage& stage) noexcept {
        if constexpr (requires { { stage.inertial() } -> std::same_as<bool>; }) return stage.inertial();
        else return false;
    }
    void step(float seconds) {
        Choice choice;
        if constexpr (requires { stage.placed(player.placed()); }) stage.placed(player.placed());
        stage.advance(player.rig(), seconds, choice);
        player.apply(choice, seconds);
    }
    void save(Image& image) const {
        stage.save(image);
        player.save(image);
    }
    [[nodiscard]] bool restore(Reading& reading) { return stage.restore(reading) && player.restore(reading); }
};
using Character = Actor<MachineStage>;

// Every actor stepped, on `workers` threads (0 or 1, or the Web, built without threads: this one): each actor is
// its own, so the bits are the same for any number.
template <PoseStage Stage>
void step_all(std::span<Actor<Stage>> actors, float seconds, unsigned workers = 0) {
    if (workers <= 1 || actors.size() < 2 || mcpplibs::os::is_emscripten) {
        for (auto& actor : actors) actor.step(seconds);
        return;
    }
    const std::size_t share = (actors.size() + workers - 1) / workers;
    std::vector<std::jthread> threads;
    threads.reserve(workers);
    for (std::size_t first = 0; first < actors.size(); first += share)
        threads.emplace_back([=] {
            for (std::size_t index = first; index < std::min(actors.size(), first + share); ++index) actors[index].step(seconds);
        });
}

// The fingerprint of a crowd: its image, and every joint's skin matrix as a renderer is given it.
class Fingerprint {
public:
    explicit Fingerprint(std::span<const std::uint8_t> image);
    void add(const Player& player);
    [[nodiscard]] std::uint64_t value() const noexcept { return value_; }

private:
    std::uint64_t value_;
};

// Characters of one rig stepped together at a fixed step, each run by a stage of its own, begun as `stage`.
template <PoseStage Stage>
class CrowdOf {
public:
    CrowdOf(std::shared_ptr<const Rig> rig, Stage stage, float step = 1.0f / 60, unsigned workers = 0) : rig_(std::move(rig)), stage_(std::move(stage)), step_(step), workers_(workers) {}
    // A character added, standing at `at`; its index.
    std::uint32_t add(const Motion& at = {}) {
        characters_.push_back(made());
        characters_.back().player.place(at);
        return static_cast<std::uint32_t>(characters_.size() - 1);
    }
    // Every character's feet stand on the ground (`Player::stand`), one added later too; refused: another rig's.
    std::expected<void, Error> stand(std::shared_ptr<const Standing> standing) {
        if (auto fits = Player(rig_).stand(standing); !fits) return fits;
        standing_ = std::move(standing);
        for (auto& character : characters_) (void)character.player.stand(standing_);
        return {};
    }
    void step() {
        step_all<Stage>(characters_, step_, workers_);
        ++steps_;
    }
    [[nodiscard]] std::uint64_t steps() const noexcept { return steps_; }
    [[nodiscard]] float seconds() const noexcept { return step_; }
    void workers(unsigned count) noexcept { workers_ = count; }
    [[nodiscard]] std::span<Actor<Stage>> characters() noexcept { return characters_; }
    [[nodiscard]] std::span<const Actor<Stage>> characters() const noexcept { return characters_; }
    [[nodiscard]] const std::shared_ptr<const Rig>& rig() const noexcept { return rig_; }

    [[nodiscard]] std::vector<std::uint8_t> save() const {
        Image image;
        image.put(steps_), image.put(static_cast<std::uint32_t>(characters_.size()));
        for (const auto& character : characters_) character.save(image);
        return std::move(image.bytes);
    }
    [[nodiscard]] std::expected<void, Error> restore(std::span<const std::uint8_t> bytes) {
        Reading reading{bytes};
        std::uint64_t steps = 0;
        std::uint32_t count = 0;
        if (!reading.take(steps) || !reading.take(count) || count > (1u << 20)) return std::unexpected(Error{"not a crowd's image"});
        std::vector<Actor<Stage>> characters;
        characters.reserve(std::min<std::size_t>(count, bytes.size()));
        for (std::uint32_t index = 0; index < count; ++index) {
            characters.push_back(made());
            if (!characters.back().restore(reading)) return std::unexpected(Error{std::format("character {}: not a character's image of this rig and stage", index)});
        }
        if (reading.at != bytes.size()) return std::unexpected(Error{"bytes past the crowd's image"});
        steps_ = steps;
        characters_ = std::move(characters);
        return {};
    }
    [[nodiscard]] std::uint64_t state_hash() const {
        Fingerprint print(save());
        for (const auto& character : characters_) print.add(character.player);
        return print.value();
    }

private:
    [[nodiscard]] Actor<Stage> made() const {
        Actor<Stage> character(rig_, stage_);
        if constexpr (requires { character.stage.reserve(); }) character.stage.reserve();
        if (standing_) (void)character.player.stand(standing_);  // `stand` checked it
        return character;
    }
    std::shared_ptr<const Rig>      rig_;
    Stage                           stage_;
    float                           step_;
    unsigned                        workers_;
    std::uint64_t                   steps_ = 0;
    std::shared_ptr<const Standing> standing_;
    std::vector<Actor<Stage>>       characters_;
};

// … each run by one state machine: what the world contract and an agent's subject hold.
class Crowd : public CrowdOf<MachineStage> {
public:
    Crowd(std::shared_ptr<const Rig> rig, std::shared_ptr<const Machine> machine, float step = 1.0f / 60, unsigned workers = 0);
    [[nodiscard]] const std::shared_ptr<const Machine>& machine() const noexcept { return machine_; }
    // Why the machine did not run on this rig (`compile` refused it: its characters hold still), or nothing.
    [[nodiscard]] const std::optional<Error>& refused() const noexcept { return refused_; }

private:
    using Ready = std::expected<std::shared_ptr<const Compiled>, Error>;
    Crowd(std::shared_ptr<const Rig> rig, std::shared_ptr<const Machine> machine, float step, unsigned workers, Ready ready);
    std::shared_ptr<const Machine> machine_;
    std::optional<Error>           refused_;
};

}  // namespace hanim::skeleton
