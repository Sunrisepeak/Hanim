// hanim.core:cue — how something draws the eye where it stands, defined once (the vocabulary's attention cues and idle
// loops), as an entrance or an exit is (:presence): a few legs, each from the pose before to its own at its own ease,
// and at the end back at rest. An object recipe plays the legs as its steps (hanim.program's `shake(object)`); whatever
// draws itself asks for the pose at a progress. `orbit`, a way round a circle, is the recipe's alone.
//
//     const auto shake = hanim::cue("shake", {.offset = Vec2{4, 0}});
//     const PresencePose pose = shake->pose(0.25);   // out to one side
export module hanim.core:cue;

import std;
import :time;
import :ease;
import :value;
import :presence;

export namespace hanim {

struct CueLeg {
    double       share = 1;    // of a round's length
    PresencePose pose;         // where it is as the leg ends, relative to rest
    double       opacity = 1;  // … and how opaque
    Ease         ease = ease::in_out_sine;
};

struct Cue {
    static constexpr std::size_t most_legs = 8;

    std::string                    name;
    std::array<CueLeg, most_legs>  legs{};
    std::size_t                    count = 0;
    std::uint32_t                  rounds = 1;   // the legs so many times over
    seconds                        duration{0.4};  // of all of them; a loop's period
    bool                           loops = false;  // it goes on until it is ended
    Vec2                           anchor{0.5, 0.5};  // what it scales and turns about, a fraction of its bounds

    // `progress` through it, 0 … 1; a loop's goes on past 1, round after round. (Each leg eases by its own curve.)
    [[nodiscard]] PresencePose pose(double progress) const noexcept;
    [[nodiscard]] double opacity(double progress) const noexcept;
};

// What a cue's own number becomes (none: its default).
struct CueOptions {
    std::optional<Vec2>    offset;    // shake's amplitude, nudge's way
    std::optional<double>  distance;  // bounce's height, bob's amplitude
    std::optional<Vec2>    scale;     // pulse, heartbeat, breathe
    std::optional<double>  radians;   // wobble, swing, sway
    std::optional<std::uint32_t> times;  // flash
    std::optional<seconds> duration;
    std::optional<Ease>    ease;      // every leg's, but a cue's whose legs have their own (bounce)
};

[[nodiscard]] std::expected<Cue, PresenceError> cue(std::string_view name, const CueOptions& options = {});
// Every cue's name: those that end, then those that go on.
[[nodiscard]] std::span<const std::string_view> cue_names() noexcept;

}  // namespace hanim
