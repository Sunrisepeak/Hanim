// hanim.machine — animation state machines (D-358): a statechart (mlibs.statechart) whose states play what hanim
// plays — a program, a recipe, a clip, another machine, each named by a number the host resolves — and whose
// transitions hand one state to the next by an eased crossfade. A machine is a function of its input timeline: any
// kept instant is sought again exactly, the run and what each layer plays with it.
//
//     auto description = std::make_shared<hanim::machine::Description>();
//     description->chart = std::move(*chart);                         // mlibs::statechart::Builder's
//     description->plays = {std::nullopt, Play{.source = 0}, Play{.source = 1, .length = seconds{0.4}, .loop = false}};
//     description->blends = {Blend{.fade = seconds{0.25}}};
//     auto machine = hanim::machine::Machine::start(description);
//     machine->set(hovered, 1);
//     machine->advance(seconds{1.0 / 120});
//     for (const auto& s : machine->sources()) …                   // s.source at s.time, weighted s.weight
//
// Layers: each is a compound state (the chart's root when none is named) that crossfades its active child. A child
// the run's effects say a step entered adds an entry to that layer; a transition inside the child, or an internal one,
// leaves it alone. The weights are nested crossfades — the entry k weighs w_k · Π_{j>k} (1 − w_j), w_j = ease((t − at_j) /
// fade_j) — so an interrupted fade blends on from the mix as it was going (continuous, and with an ease that starts
// flat, its rate too), and the whole is a function of the entries' instants and t alone.
export module hanim.machine;

import std;
import hanim.core;
import mlibs.time;
import mlibs.error;
export import mlibs.statechart;

export namespace hanim::machine {

namespace sc = mlibs::statechart;

// What a state plays: a source the host knows by number, at a speed; with a length, looped or held at its end.
struct Play {
    std::uint32_t          source = 0;
    double                 speed = 1;
    std::optional<seconds> length;
    bool                   loop = true;
};

// How a transition hands its layer's child to the next: a crossfade over `fade`, eased.
//
// `fade_input`: the fade is a number input's value (seconds) at the instant the transition is taken — what a
// caller who chooses the fade at the moment of the write (a cut to a state over this long) writes before it. A value
// that is negative or not a number gives `fade`.
struct Blend {
    seconds                     fade{0.2};
    Ease                        ease = ease::smoothstep;
    std::optional<sc::InputId>  fade_input;
};


// A value mapped from an input to a property: as it is, by a range (linear, clamped or not), or by a range through a
// curve (an eased stretch). Its inverse maps a property's value back to the input (a two-way binding): a range
// always has one; a curve has one when it only rises (a monotone ease), else a two-way binding over it is refused.
struct Map {
    enum class Kind : std::uint8_t { identity, range, curve };
    Kind   kind = Kind::identity;
    double from0 = 0, from1 = 1;  // the input's stretch
    double to0 = 0, to1 = 1;      // the property's
    Ease   ease{};                // the curve's (kind `curve`)
    bool   clamp = true;          // outside the input's stretch: held at its ends, or extended (a range)

    [[nodiscard]] double apply(double input) const noexcept;
    [[nodiscard]] std::optional<double> invert(double property) const noexcept;
};

// A property bound to an input (D-358): the property takes the mapped value at each safe point (a frame's boundary,
// after the machine has advanced); bound both ways, a change to the property writes the input back.
struct Binding {
    std::string property;  // the host's name for it (a channel, a node's property, a signal)
    sc::InputId input{};
    Map         map{};
    bool        both_ways = false;
};

struct Description {
    sc::Chart                        chart;
    std::vector<std::optional<Play>> plays;   // by state (its index); a state without one plays nothing itself
    std::vector<Blend>               blends;  // by transition (its index); one not given takes `blend`
    std::vector<sc::StateId>         layers;  // compound states, each crossfading its active child; the root when empty
    Blend                            blend;
    std::vector<Binding>             bindings;
};

enum class Errc : std::uint8_t { layer, table, blend, binding, format };

constexpr mlibs::error::Description describe(Errc code) noexcept {
    using Kind = mlibs::error::Kind;
    switch (code) {
        case Errc::layer: return {"machine.layer", Kind::invalid_argument, "a layer that is not a compound state of the chart", "name compound states (with children, not parallel) as layers"};
        case Errc::table: return {"machine.table", Kind::invalid_argument, "more plays or blends than the chart has states or transitions", "give one per state and one per transition at most"};
        case Errc::blend: return {"machine.blend", Kind::invalid_argument, "a negative or not finite fade, or a play's speed or length not finite", "give a fade of 0 or more seconds, a finite speed and length"};
        case Errc::binding:
            return {"machine.binding", Kind::invalid_argument, "a binding over an input the chart has not, a trigger, an empty stretch, or both ways over a curve that does not only rise",
                    "bind a number or a boolean; give the input's stretch two different ends; bind both ways only over a range or a monotone ease"};
        case Errc::format: return {"machine.format", Kind::invalid_argument, "a machine document that does not read", "write what the message names at its pointer (the shape: { \"$format\": \"machine@1\", \"machine\": { … } })"};
    }
    return {"machine.?", Kind::internal};
}

using Error = mlibs::error::Error<Errc>;

// A description held to its chart: refused with its way out.
[[nodiscard]] std::expected<void, Error> check(const Description& description);

// ── machine documents (kind `machine@1`, D-209) ──
//
//     { "$format": "machine@1", "machine": {
//         "sources": ["idle", "hover", "press"],                       // what states play, by name; the host resolves them
//         "inputs": [{ "name": "hovered", "type": "boolean" }, { "name": "press", "type": "trigger" }],
//         "states": [{ "name": "idle", "play": { "source": "idle" } },
//                    { "name": "hover", "play": { "source": "hover", "length": 1 } },
//                    { "name": "pressed", "play": { "source": "press", "length": 0.4, "loop": false } }],
//         "transitions": [{ "from": "idle", "to": "hover", "when": { "input": "hovered", "is": true }, "fade": 0.25 },
//                         { "from": "hover", "to": "pressed", "when": { "input": "press", "fired": true }, "fade": 0 },
//                         { "from": "pressed", "to": "hover", "after": 0.4, "ease": "out_cubic" }],
//         "layers": [], "blend": { "fade": 0.2, "ease": "smoothstep" },
//         "bindings": [{ "property": "glow", "input": "hovered", "map": { "from": [0, 1], "to": [0, 8] } }],
//         "trial": [{ "at": 0.5, "set": "hovered", "value": true }, { "at": 1.2, "fire": "press" }], "length": 2.5 } }
//
// The chart is mlibs.statechart's section; hanim adds a state's `play` (`source` by name, `speed`, `length`, `loop`)
// and `at` (where a designer draws it, [x, y]: no meaning to the machine),
// a transition's `fade` (seconds) and `ease`, the `layers` (compound states by name), the default `blend`, the
// `bindings` (a `map`'s `from` and `to` stretches, an `ease` making it a curve, `clamp`; `both_ways`) and a `trial`:
// writes at instants to try it by — what an editor plays and seeks.
struct Write {
    enum class Kind : std::uint8_t { set, fire, send };
    seconds       at{0};
    Kind          kind = Kind::set;
    std::uint16_t index = 0;  // the input's, or the event's
    double        value = 0;  // set's
};
struct File {
    std::shared_ptr<const Description> description;
    std::vector<std::string>           sources;  // by Play::source
    std::vector<Write>                 trial;    // in time order
    seconds                            length{0};  // the trial's course: `length`, else a second past its last write
};
// A document read and its description checked; each problem a `machine.format` at its JSON pointer, line and column.
[[nodiscard]] std::expected<File, Error> read(std::string_view text, std::string_view file = "machine.json");

// One source a layer plays at the present.
struct Source {
    std::uint16_t layer = 0;
    sc::StateId   state{};
    std::uint32_t source = 0;
    seconds       time{0};  // where in the source, its speed and length applied
    double        weight = 0;
    // How long the source has played since its entry, the speed applied and the length not (a loop's laps are
    // `elapsed / length`), and the instant it was entered at: with it, a source is the same one from one frame to the next.
    seconds       elapsed{0};
    sc::Flicks    entered = 0;
};

// The newest entry of a layer: the state a transition last handed it to, when, and how far its fade has gone (1: done).
struct Head {
    sc::StateId state{};
    sc::Flicks  at = 0;
    double      progress = 1;  // the fade's, before the ease
    double      eased = 1;     // after it
};

// A machine's state as plain data, to keep outside the process and start again from (`resume`): the run, and the
// entries each layer holds. Nothing of the history before it: it is the earliest instant kept.
struct Fade {
    sc::StateId state{};
    sc::Flicks  at = 0, fade = 0;
    Ease        ease{};
};
struct Image {
    sc::Run::Image                run;
    std::vector<std::vector<Fade>> layers;  // by layer, oldest first
    sc::Flicks                    now = 0;
};

class Machine {
public:
    // The most entries a layer keeps: beyond it the oldest goes (its weight to the one after it).
    static constexpr std::size_t most = 8;

    // A machine at instant 0 in its chart's initial configuration; refused when the description does not hold.
    // `seekable` false: no marks are kept along the run (a mark is a copy of the layers, which allocates every few
    // writes): a seek back reaches only as far as the start of the run, or of the image it was resumed from.
    [[nodiscard]] static std::expected<Machine, Error> start(std::shared_ptr<const Description> description, sc::Retention retention = {}, bool seekable = true);
    // A machine from an image of one of the same description's (refused when its tables are not the description's).
    [[nodiscard]] static std::expected<Machine, Error> resume(std::shared_ptr<const Description> description, const Image& image, sc::Retention retention = {}, bool seekable = true);
    // Room for `changes` writes now, and for every fade a layer keeps: what is within it does not allocate. A copy has
    // what the machine it was made from holds, not its room: give a copy its own.
    void reserve(std::size_t changes) {
        recording_.reserve(changes);
        sources_.reserve(layers_.size() * most);
    }

    // Writes at the present: what they take is played from this instant.
    std::expected<void, sc::Error> set(sc::InputId input, double value);
    std::expected<void, sc::Error> fire(sc::InputId trigger);
    std::expected<void, sc::Error> send(sc::EventId event);
    // A batch at the present (a host's one event with its data): every input written, then one step with the event,
    // then the steps after it; kept as one change of the recording.
    std::expected<void, sc::Error> apply(std::span<const sc::Write> writes, std::optional<sc::EventId> event = std::nullopt);
    // Time on: the dwells that fall due taken at their own instants; nothing allocates.
    void advance(seconds by);
    // The same to an instant (no earlier than now).
    void advance_to(sc::Flicks to);
    // Any kept instant, before or after the present: the run, the layers and their sources as they were there.
    std::expected<void, sc::Error> seek(seconds at);

    // The bound properties' values at the present (the safe point after a write or an advance), in the bindings'
    // order: `out` holds one per binding.
    void bound(std::span<double> out) const noexcept;
    // A bound property changed by someone else (a person's drag, another driver): its input written back at the
    // present through the map's inverse. Refused for a one-way binding.
    std::expected<void, Error> property_changed(std::size_t binding, double value);

    [[nodiscard]] seconds now() const noexcept { return seconds{mlibs::time::to_seconds(now_)}; }
    [[nodiscard]] sc::Flicks instant() const noexcept { return now_; }
    // The newest entry of a layer (none for a layer that is not active) and the machine as data.
    [[nodiscard]] std::optional<Head> head(std::size_t layer = 0) const noexcept;
    [[nodiscard]] Image image() const;
    [[nodiscard]] std::span<const Source> sources() const noexcept { return sources_; }
    [[nodiscard]] const sc::Run& run() const noexcept { return recording_.run(); }
    [[nodiscard]] const Description& description() const noexcept { return *description_; }
    // The run's state and every source's place and weight, as one number.
    [[nodiscard]] std::uint64_t digest() const noexcept;

private:
    struct Entry {
        sc::StateId state{};
        sc::Flicks  at = 0;
        sc::Flicks  fade = 0;
        Ease        ease{};
    };
    struct Layer {
        sc::StateId                state{};
        std::array<Entry, most>    entries{};
        std::uint8_t               count = 0;
        bool                       leaving = false;  // within a step's effects: its state exited, not yet entered again
    };
    struct Mark {
        sc::Flicks         at = 0;
        std::size_t        changes = 0;
        std::vector<Layer> layers;
    };

    Machine(std::shared_ptr<const Description> description, sc::Retention retention, bool seekable);
    Machine(std::shared_ptr<const Description> description, sc::Retention retention, bool seekable, const sc::Run& from, const Image& image);
    [[nodiscard]] sc::Flicks fade_of(const Blend& blend, sc::Flicks at) const noexcept;
    void enter_initial();
    void take(std::span<const sc::Effect> effects);
    void follow_run();
    void hand(Layer& layer, sc::StateId child, sc::Flicks at, const Blend& blend);
    void sample();
    [[nodiscard]] double progress(const Entry& entry, sc::Flicks at) const noexcept;
    std::expected<void, sc::Error> written(std::expected<void, sc::Error> wrote);

    std::shared_ptr<const Description> description_;
    sc::Recording                      recording_;
    std::vector<Layer>                 layers_;
    std::vector<Source>                sources_;
    std::vector<Mark>                  marks_;
    sc::Flicks                         now_ = 0;
    std::size_t                        writes_ = 0;
    bool                               seekable_ = true;
};

// A trial played on a machine started from the file's description: writes due at or before `to` taken at their
// instants, then time to `to` (the machine at `to`, as an editor's time facet shows it).
[[nodiscard]] std::expected<Machine, Error> tried(const File& file, seconds to);
// When each state is active over the trial's course, from the instants its transitions are taken at (a dwell's too):
// spans in order of their start, each state's in its own order. A state entered and left at one instant has none.
struct Span {
    sc::StateId state{};
    seconds     from{0}, to{0};
};
[[nodiscard]] std::expected<std::vector<Span>, Error> spans(const File& file);

}  // namespace hanim::machine
