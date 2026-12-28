// hanim.skeleton:player — the pose a character is in: made each step from what its stage chose, gone over from the one
// before where the stage cuts, its layers on top, its feet on the ground it stands on, and where root motion takes it.
export module hanim.skeleton:player;

import std;
import mlibs.math;
import :clip;
import :standing;

export namespace hanim::skeleton {

// ── a player, a stage ────────────────────────────────────────────────────

// What plays under a character, chosen by its stage each step: clips at their times, each with a weight.
struct Playing {
    std::uint32_t clip = 0;
    float         time = 0;      // where in the clip, now
    float         before = 0;    // where it was a step ago (what root motion is taken between)
    std::uint32_t laps = 0;      // times it went through its end since
    float         weight = 0;
};
struct Choice {
    static constexpr std::size_t most = 24;  // hanim's machine fades eight states at a time; a blend space plays three
    std::array<Playing, most> playing{};
    std::uint32_t             count = 0;
    float                     turn = 0;  // radians about the way up the character turns over the step beyond what its clips turn it
    float                     inertial = 0;  // above 0: the pose is cut at this step's start, and goes over to what plays by its own inertia in so many seconds
    void push(const Playing& item) noexcept {
        if (count < most) playing[count++] = item;
    }
};

// The step that chooses the next pose: given the rig and how long a step is, it moves on and says what plays. The
// state machine below is the first; motion matching (a pose found nearest to where the character is going) and
// learned controllers implement the same, and any clip at any time is theirs to choose. A stage's state is part of
// the character's: it saves, restores and fingerprints with it. One that cuts (`Choice::inertial`) says so by a member
// `bool inertial() const`: its character then keeps the two poses last shown, to go on from. One that goes somewhere is
// told where its character is before each step by a member `void placed(const Motion&)`.
template <typename Stage>
concept PoseStage = requires(Stage& stage, const Stage& held, const Rig& rig, float seconds, Choice& choice, Image& image, Reading& reading) {
    stage.advance(rig, seconds, choice);
    held.save(image);
    { stage.restore(reading) } -> std::same_as<bool>;
};

// A layer on top of what the stage chose: a clip at its own time, mixed in (by a weight a joint) or added (its
// difference from its own first moment).
struct Layer {
    std::uint32_t                clip = 0;
    float                        weight = 0;  // 0: no layer
    float                        speed = 1;
    bool                         loop = true;
    bool                         additive = false;
    std::optional<std::uint32_t> mask;  // the joint whose subtree it plays on; none: every joint
    float                        time = 0;
};

// A pose cut from, gone over to the one that plays by its own inertia: at the cut each joint is where it was and moves
// as fast as it did, and a critically damped spring takes the difference to nothing (Bollo's inertialisation; the
// spring in its exact step, so it is the same however time is cut up). Only what plays now is sampled, and another cut
// at any moment starts from what is shown. Within 1 % of the way after the time asked when it started at rest.
class Inertia {
public:
    // What was shown at the cut and `gap` seconds before it; what plays from the cut on, at it and `step` seconds after
    // it; how long to take. Poses of one skeleton; a gap or a step of 0: that one stood still.
    void start(std::span<const Transform> earlier, std::span<const Transform> shown, float gap, std::span<const Transform> next, std::span<const Transform> after, float step, float seconds);
    void advance(float seconds) noexcept;
    // The pose that plays, moved by what is left.
    void apply(std::span<Transform> pose) const noexcept;
    [[nodiscard]] bool running() const noexcept { return running_; }
    void stop() noexcept { running_ = false; }

    void save(Image& image) const;
    [[nodiscard]] bool restore(Reading& reading, std::size_t joints);

private:
    // A joint's distance from the pose that plays and how fast it changes; a turn as half of its rotation vector.
    struct Apart {
        Vec3 moved, turned, scaled;
        Vec3 moving, turning, scaling;
    };
    std::vector<Apart> apart_;
    float              pull_ = 0;
    bool               running_ = false;
};

// The pose a character is in, made each step from what its stage chose and its layers, and where root motion has
// taken it.
class Player {
public:
    static constexpr std::size_t layers = 4;

    // `inertial`: its stage cuts between poses (`Choice::inertial`), so the two last shown are kept to go on from.
    explicit Player(std::shared_ptr<const Rig> rig, bool inertial = false);

    // Move on by `seconds`: the layers' times; the pose made of `choice` and the layers; root motion applied to
    // where the character is.
    void apply(const Choice& choice, float seconds);
    // A layer set (its weight 0: taken away); refused: a clip or joint the rig has not, a layer past the last.
    std::expected<void, Error> layer(std::size_t index, const Layer& layer);
    [[nodiscard]] const std::array<Layer, layers>& layered() const noexcept { return layers_; }

    // Feet that stand on the ground from the next step on (none: as the clips have them); refused: another rig's. The
    // ground is asked for as it steps, about where the character is: its owner keeps it no further from its height than
    // `Standing::climb` (a character controller does).
    std::expected<void, Error> stand(std::shared_ptr<const Standing> standing);
    [[nodiscard]] const Standing* standing() const noexcept { return standing_.get(); }
    [[nodiscard]] const Stance& stance() const noexcept { return stance_; }

    [[nodiscard]] const Rig& rig() const noexcept { return *rig_; }
    [[nodiscard]] std::span<const Transform> pose() const noexcept { return pose_; }
    [[nodiscard]] std::span<const Mat4> model() const noexcept { return model_; }
    [[nodiscard]] std::span<const Mat4> skin() const noexcept { return skin_; }
    // Where the character stands: moved and turned by root motion (and by its owner: feet that stand stay where they are).
    [[nodiscard]] const Motion& placed() const noexcept { return placed_; }
    void place(const Motion& at) noexcept;
    // A joint in the world: the character's place, then the joint in the model's space.
    [[nodiscard]] Mat4 world(std::uint32_t joint) const noexcept;
    [[nodiscard]] const Choice& chosen() const noexcept { return chosen_; }
    // Still going over from a pose cut from (`Choice::inertial`).
    [[nodiscard]] bool settling() const noexcept { return inertia_.running(); }

    void save(Image& image) const;
    // The pose made again from what was restored: the same bits as when it was saved.
    [[nodiscard]] bool restore(Reading& reading);

private:
    // The pose made: the mix and the layers, then the feet and the matrices.
    void compose();
    void finish() noexcept;
    void prepare(std::size_t layer);
    // What a choice's clips mix to at their times, or a step before them (`scratch_` written over).
    void mixed(const Choice& choice, float Playing::* at, std::span<Transform> out);
    // The character's own way over a step: the clips', and what is left of its speed before a cut.
    [[nodiscard]] Motion carried(const Motion& moved, float seconds) noexcept;

    std::shared_ptr<const Rig> rig_;
    std::array<Layer, layers>  layers_{};
    std::array<std::vector<float>, layers> masks_;  // a weight a joint, or none: every joint
    std::array<Pose, layers>   references_;         // an added layer's clip at its start
    Choice                     chosen_;
    Motion                     placed_;
    Pose                       pose_, scratch_, other_;
    std::vector<float>         weights_;
    std::vector<Mat4>          model_, skin_;
    // Kept for a stage that cuts: the mix last shown and the one before it, how far apart in time, how many there are;
    // the speed the character went at (a second's move, half of a second's turn), and what of it a cut left over.
    struct Speed {
        Vec3 along, turning;
    };
    bool          inertial_ = false;
    Pose          shown_, earlier_;
    float         gap_ = 0;
    std::uint32_t kept_ = 0;
    Inertia       inertia_;
    Speed         went_, left_, slowing_;
    float         braking_ = 0;  // the spring its left speed goes by; 0: none left
    std::shared_ptr<const Standing> standing_;
    Stance                          stance_;
    Pose                            asked_;  // the pose as the clips and layers have it, before its feet stand
};

}  // namespace hanim::skeleton
