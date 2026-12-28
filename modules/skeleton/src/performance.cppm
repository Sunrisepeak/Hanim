// hanim.skeleton:performance — what a character does over a stretch of time, written down: clips one after another,
// joints turned by keys, heads that look and limbs that reach for places. The pose at a time is a function of the time
// and the places alone, so any moment is sought as it is played — what a document, a film and a preview need, where a
// stage (a machine, motion matching) needs the steps before it.
//
//     Performance does{.plays = {{.clip = walk}, {.clip = run, .start = 2, .fade = 0.3f}}};
//     does.reaches.push_back({.joint = hand, .place = 0});
//     auto performer = Performer::make(rig, does);
//     performer->pose(1.25, std::array{ball});                 // the ball in the model's space
//     bent.bend(performer->skin());
export module hanim.skeleton:performance;

import std;
import mlibs.math;
import hanim.core;
import :clip;
import :going;
import :player;
import :reach;

export namespace hanim::skeleton {

struct Performance {
    // A clip from `start` on, gone over to from what played before by inertia within `fade` seconds (each joint goes on as
    // fast as it went, and comes to the new clip: no joint's speed jumps); before the first one's start, its first moment.
    // One `on` a joint plays on that joint and what hangs on it alone, over what the others make: as much of it as `mix`,
    // come to over `fade` seconds and left over as long from `until`.
    struct Play {
        std::uint32_t clip = 0;
        double        start = 0, speed = 1;
        bool          loop = true;  // else held at its end
        double        fade = 0.3;
        Ease          ease = ease::smoothstep;  // how a part's play is come to and left
        std::optional<std::uint32_t> on;
        float         mix = 1;
        double        until = std::numeric_limits<double>::infinity();
    };
    // A joint turned beyond what plays, in its own space: by keys, each way the shorter arc, eased from one to the next.
    struct Key {
        double time = 0;
        Quat   turn{};
        Ease   ease = ease::linear;
    };
    struct Turn {
        std::uint32_t    joint = 0;
        std::vector<Key> keys;  // rising
    };
    // When something is done: from `start`, coming to it over `fade` seconds, until `until`, leaving it over as long.
    struct When {
        double start = -std::numeric_limits<double>::infinity(), until = std::numeric_limits<double>::infinity(), fade = 0.4;
        // How much of it is done at a time, 0 to 1.
        [[nodiscard]] float share(double time) const noexcept {
            const auto along = [&](double since) { return fade > 0 ? std::clamp(since / fade, 0.0, 1.0) : since >= 0 ? 1.0 : 0.0; };
            const double come = std::isfinite(start) ? along(time - start) : 1, gone = std::isfinite(until) ? along(time - until) : 0;
            return static_cast<float>(ease::smoothstep(come) * (1 - ease::smoothstep(gone)));
        }
    };
    // A place of the character's own, found on the pose as it is made (`Found`: what a hand holds): `by` the joints it is ever
    // held by, which neither the reach for it nor a later one may move.
    struct Own {
        std::vector<std::uint32_t> by;
    };
    // A joint brought to a place by the joints above it: two, a limb; more, a chain.
    struct Reach {
        std::uint32_t joint = 0;
        std::uint32_t bends = 2;  // how many joints above it turn
        std::uint32_t place = 0;  // which of the places given
        float         mix = 1;    // how much of the way
        Vec3          pole{0, 0, 1};  // the way a straight limb bends, in the model's space
        When          when;
        std::optional<Own> own;  // the place is its own: found where the reaches before this one leave it
    };
    // A joint turned to look at a place, the joints above it sharing the turn.
    struct Look {
        std::uint32_t joint = 0;
        std::uint32_t shared = 2;  // how many joints turn, it among them
        std::uint32_t place = 0;
        float         mix = 1;
        float         most = 1.2f;       // radians it may turn from where the clip has it
        Vec3          facing{0, 0, 1};   // which way it looks at rest, in the model's space
        When          when;
        std::optional<Own> own;  // the place is its own: found where the reaches leave it
    };
    // Fingers set over what plays: each joint turned to its rotation, as much as `when` says.
    struct Grip {
        std::vector<Posed> posed;  // (`curled`)
        When               when;
    };
    // How a character stands when it does not go: it breathes (its chest) and shifts its weight (its hips, the feet
    // staying), as much as `amount` says, at its own times (`seed`).
    struct Still {
        std::optional<std::uint32_t> chest, hips;
        std::vector<Limb>            legs;  // whose ankles stay as the hips shift
        float                        amount = 1;
        std::uint64_t                seed = 1;
    };
    std::vector<Play>  plays;    // by rising start
    std::vector<Turn>  turns;    // one a joint
    std::vector<Look>  looks;    // made before the limbs reach, in order
    std::vector<Reach> reaches;  // in order
    // Where it goes and on which gaits; none: it stays where it is. What plays (not `on` a joint) is how it stands.
    std::optional<Going> going;
    std::vector<Grip>    grips;  // hands, in order
    std::optional<Still> still;
    // How many places it is given: one past the last named.
    [[nodiscard]] std::size_t places() const noexcept;
};

// Where a place of the character's own is, on a pose: asked with the place's number and each joint's place in the model's
// space.
using Found = std::function<Vec3(std::uint32_t place, std::span<const Mat4> model)>;

// A character that does what its performance says.
class Performer {
public:
    // Refused: a clip or a joint the rig has not; starts or keys that do not rise; more joints asked to turn than are above one; a number out of range.
    [[nodiscard]] static std::expected<Performer, Error> make(std::shared_ptr<const Rig> rig, Performance performance);

    // The pose at a time, `places` in the model's space (one missing: what looks or reaches for it is left out; one of its own
    // is asked of `found`, left out without it). The same for the same time and places, whatever was asked before; nothing
    // allocated.
    void pose(double time, std::span<const Vec3> places = {}, const Found& found = {});

    [[nodiscard]] const Rig& rig() const noexcept { return *rig_; }
    [[nodiscard]] const Performance& performance() const noexcept { return performance_; }
    [[nodiscard]] std::span<const Transform> local() const noexcept { return pose_; }
    [[nodiscard]] std::span<const Mat4> model() const noexcept { return model_; }
    [[nodiscard]] std::span<const Mat4> skin() const noexcept { return skin_; }
    // How far each reach ended from its place (metres), and how much each look could not turn (radians).
    [[nodiscard]] std::span<const float> apart() const noexcept { return apart_; }
    [[nodiscard]] std::span<const float> unseen() const noexcept { return unseen_; }
    // Where it has gone by a time, from where it started (nowhere, where it does not go).
    [[nodiscard]] Motion placed(double time) const noexcept { return way_ ? way_->placed(time) : Motion{}; }
    [[nodiscard]] const std::optional<Way>& way() const noexcept { return way_; }

private:
    Performer(std::shared_ptr<const Rig> rig, Performance performance);
    // The reaches, in order, on a pose: each toward its place, or its own as the ones before leave it.
    void reaching(double time, std::span<const Vec3> places, const Found& found, std::span<Transform> pose);
    // What standing does beyond what plays.
    void breathe(double time, float share, std::span<Transform> pose);
    // The plays on the whole at a time, none after the `last`-th of them.
    void whole(double time, std::size_t last, std::span<Transform> out);
    // What a play shows at a time.
    void sample(const Performance::Play& play, double time, std::span<Transform> out) const noexcept;

    std::shared_ptr<const Rig>    rig_;
    Performance                   performance_;
    std::vector<Chain>            chains_;  // by reach: its joints, from the first that turns to the one brought
    std::vector<skeleton::Look>   eyes_;    // by look
    std::optional<Way>            way_;
    std::vector<std::uint32_t>    base_, over_;  // the plays on the whole, and on a joint
    std::vector<std::vector<float>> masks_;      // by `over_`
    std::vector<Inertia>          cuts_;        // by `base_`: going over from what played before it
    Inertia                       going_over_;  // … the one of the pose in hand, run on to its time
    std::vector<float>            weights_;
    Pose                          pose_, other_, room_;
    std::vector<Mat4>             model_, skin_;
    std::vector<float>            apart_, unseen_;
    std::vector<Vec3>             held_;  // by look: where what it holds and looks at is
};

// A turn's value at a time: its first key's before it, its last one's after.
[[nodiscard]] Quat turned(const Performance::Turn& turn, double time) noexcept;

}  // namespace hanim::skeleton
