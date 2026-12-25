// hanim.core:travel — going to a place as a hand goes there, and what of its way stays to be seen behind it.
//
// The way is the one of least jerk (Flash and Hogan, 1985: what people's hands do between two places), slow at both
// ends and quick between, bowed a little to one side; how long it takes is Fitts's law, by how far the place is and
// how large what stands there is. Taken over on its way it goes on from where it is with the speed it has, so nothing
// jumps and nothing stops dead; told where it goes next, it passes a place without stopping. Its end may move while it
// is on its way (what it goes to scrolls): the end is asked for with the moment.
//
//     auto pointer = hanim::Travel::standing({40, 40});
//     pointer = pointer.onward(at, {700, 320});          // from where it is then, with the speed it has then
//     draw(pointer.at(clock.now()));
//     std::array<hanim::TrailPoint, 16> behind;          // a line behind it, gone once it rests
//     const auto count = hanim::trail([&](hanim::seconds t) { return pointer.at(t); }, clock.now(), {}, behind);
//
// A function of time like everything here: any moment in any order, the same bits.
export module hanim.core:travel;

import std;
import :math;
import :time;
import :value;

export namespace hanim {

struct TravelRules {
    double  bend = 0.08;  // how far the way bows out, as a share of its length (0: straight), towards −y, the screen's top
    double  bow = 48;     // … and no further than this
    double  size = 24;    // how large what it goes to is, its shorter side: the smaller, the longer the last of the way takes
    seconds least{0.12}, most{0.6};
    double  pace = 1;     // so many times as fast
};

// How long the way to a place `distance` away takes: 0.05 s and 0.1 s for each doubling of distance over size, within
// the rules' bounds, over their pace. Nothing for no distance.
[[nodiscard]] seconds travel_time(double distance, const TravelRules& rules = {}) noexcept;

class Travel {
public:
    // At the origin, at rest.
    Travel() = default;
    [[nodiscard]] static Travel standing(Vec2 place) noexcept;
    // From where this has it at `start`, with the speed it has there, to `to`; there at rest, or passing it at `passing`
    // (units a second) where it goes on at once.
    [[nodiscard]] Travel onward(seconds start, Vec2 to, const TravelRules& rules = {}, Vec2 passing = {}) const noexcept;

    // The same way to where its end is now: what is taken over from here on sets out from there.
    [[nodiscard]] Travel ending(Vec2 to) const noexcept {
        Travel out = *this;
        out.to_ = to;
        return out;
    }

    // Where it is: from its start to its arrival, before that where it set out, after it there. With `to`, its end is
    // there now, not where it was as it set out.
    [[nodiscard]] Vec2 at(seconds time) const noexcept { return at(time, to_); }
    [[nodiscard]] Vec2 at(seconds time, Vec2 to) const noexcept;
    // Units a second; nothing before and after.
    [[nodiscard]] Vec2 velocity(seconds time) const noexcept;
    [[nodiscard]] seconds starts() const noexcept { return start_; }
    [[nodiscard]] seconds arrives() const noexcept { return start_ + length_; }
    [[nodiscard]] Vec2 from() const noexcept { return from_; }
    [[nodiscard]] Vec2 to() const noexcept { return to_; }

private:
    Vec2    from_{}, to_{}, speed_{}, passing_{}, bow_{};
    seconds start_{0}, length_{0};
};

// ── what stays behind it ───────────────────────────────────────────────────

struct Trail {
    seconds lasts{0.28};  // how far back it is seen
};
struct TrailPoint {
    Vec2   at{};
    double left = 1;  // 1 where it is now, 0 where the trail ends: a line's width or a shadow's strength by it
};

// Where it was at `out.size()` moments evenly over the last of its way, now first. `where` answers a moment's place.
// How many were written: none where it has not moved in all that time (a thing at rest leaves no trail).
template <class Where>
    requires std::invocable<Where&, seconds>
std::size_t trail(Where&& where, seconds now, const Trail& rules, std::span<TrailPoint> out) {
    if (out.size() < 2 || !(rules.lasts.count() > 0)) return 0;
    bool moved = false;
    for (std::size_t index = 0; index < out.size(); ++index) {
        const double back = static_cast<double>(index) / static_cast<double>(out.size() - 1);
        out[index] = {std::invoke(where, now - rules.lasts * back), 1 - back};
        moved = moved || !(out[index].at == out.front().at);
    }
    return moved ? out.size() : 0;
}

}  // namespace hanim
