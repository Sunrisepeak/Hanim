// hanim.core:recipe — an entrance, an exit or a cue by its name and one number, for what draws itself: how the thing is
// at each moment of it — moved, grown, turned, how opaque, how much of its line there is. A table of motions written as
// data names them (omui's acts of participants); what each one is stays defined where it is (:presence, :cue). On an
// object of the library the same names are programs (hanim.program's `recipe`).
//
//     const auto writes = hanim::Recipe::named("write_in", 0, seconds(0.3));
//     const hanim::RecipePose pose = writes->at(elapsed);    // any moment, in any order; before and after it too
//     stroke(outline, pose.from, pose.to, pose.opacity);
export module hanim.core:recipe;

import std;
import :time;
import :ease;
import :value;
import :presence;
import :cue;

export namespace hanim {

// How a thing playing a recipe is at a moment, from how it is at rest.
struct RecipePose {
    PresencePose pose;              // moved, grown and turned about its middle
    double       opacity = 1;
    double       from = 0, to = 1;  // the part of its line that is drawn, fractions of its length
};

class Recipe {
public:
    // Nothing plays: at rest throughout.
    Recipe() = default;
    // `amount` is the recipe's own number (0: its default): how far (rise, sink, slide, nudge, shake, bounce, bob, drop),
    // how large (settle, pop, zoom, pulse, heartbeat, breathe), how many radians (spin_in, spin_out, wobble, swing, sway),
    // how often (flash). `lasts`: its length, a loop's round (0: its own).
    [[nodiscard]] static std::expected<Recipe, PresenceError> named(std::string_view name, double amount = 0, seconds lasts = seconds{0});

    [[nodiscard]] seconds duration() const noexcept;  // a loop's: of one round
    [[nodiscard]] bool comes() const noexcept;        // an entrance: not there before it
    [[nodiscard]] bool goes() const noexcept;         // an exit: gone after it
    [[nodiscard]] bool loops() const noexcept;        // it goes on until it is ended
    // `elapsed` since it began: before that as it begins, after its end as it ends.
    [[nodiscard]] RecipePose at(seconds elapsed) const noexcept;

private:
    std::variant<std::monostate, Presence, Cue> plays_;
};

}  // namespace hanim
