// hanim.skeleton:going — a character that goes somewhere on its own gait: walking, jogging and running clips by how fast
// they go (found from the feet they keep down), one cadence between them, and each foot where it came down until it is
// lifted again: its ankle where the heel struck, and once the toe (the ankle's first child) is down, the toe, about
// which the foot then rolls. Where it is to be and when is all it is told; where it is, how it faces and what its legs do at any
// moment is a function of the time alone, planned once, so a moment sought is the moment played.
//
//     Going going{.gaits = {walk, jog, run}, .standing = idle, .goes = {{.start = 1, .to = {0, 0, 6}}}, .legs = legs, .hips = hips};
//     auto way = Way::plan(*rig, going);
//     way->placed(2.5);                       // where the character is, from where it started
export module hanim.skeleton:going;

import std;
import mlibs.math;
import :clip;
import :reach;

export namespace hanim::skeleton {

struct Going {
    // From `start` on, it goes to `to` (level; in the space of the character as it stood at first) on the gait `gait`,
    // or as fast as the gait allows while it gets there; a later one takes its place.
    struct Go {
        double        start = 0;
        Vec3          to{};
        std::uint32_t gait = 0;  // an index into `gaits`
    };
    std::vector<std::uint32_t> gaits;     // clips that loop, walk first, then faster ones (rising speeds)
    std::optional<std::uint32_t> standing;  // the clip it stands as (its feet's places); none: the rest pose
    std::vector<Go>            goes;      // by rising start
    std::array<Limb, 2>        legs{};    // left, right: thigh, shin, ankle
    std::uint32_t              hips = 0;
    float                      gaining = 1.6f;  // metres a second more each second, and less as it comes to a stop
    float                      turning = 4.0f;  // radians a second it may turn
};

// The way a character goes, planned.
class Way {
public:
    // Refused, with what to give instead: no gait, a gait whose feet are never down or that does not go forward, gaits
    // not from slow to fast, a go whose gait there is not, starts that do not rise, legs the skeleton has not.
    [[nodiscard]] static std::expected<Way, Error> plan(const Rig& rig, Going going);

    // Where the character is at a time, from where it started: moved level, turned about the way up.
    [[nodiscard]] Motion placed(double time) const noexcept;
    // How much of its gait it walks at a time: 0 standing, 1 going.
    [[nodiscard]] float moving(double time) const noexcept;
    // How fast it goes at a time, metres a second.
    [[nodiscard]] float speed(double time) const noexcept;
    // The gaits' pose at a time (at the cadence it goes), the character in place. `room`: a pose to work in.
    void sample(const Rig& rig, double time, std::span<Transform> out, std::span<Transform> room) const noexcept;
    // Each leg of a pose put where the way has its foot at the time, the hips come down as far as both need; as much of it
    // as the character is stepping (none while it stands where it came to).
    void plant(const Skeleton& skeleton, double time, std::span<Transform> pose) const noexcept;
    // What of a foot is down at a time and where it stays then (the character's start space): the ankle, or the toe.
    struct Down {
        Vec3 at{};
        bool toe = false;
    };
    [[nodiscard]] std::optional<Down> down(std::size_t foot, double time) const noexcept;
    // Each foot's toe joint (the ankle's first child; the ankle itself where it has none).
    [[nodiscard]] std::uint32_t toe(std::size_t foot) const noexcept { return toes_[foot % 2]; }
    // Each gait's own speed, metres a second.
    [[nodiscard]] std::span<const float> speeds() const noexcept { return speeds_; }
    // When it last comes to stand.
    [[nodiscard]] double arrived() const noexcept { return arrived_; }

private:
    struct Cycle {
        std::uint32_t clip = 0;
        float         duration = 0, speed = 0, stride = 0;
        float         offset = 0;       // where in the clip the left foot comes down, of its length
        float         stance = 0.6f;    // the share of a cycle a foot is down
        float         touch = 0;        // the share of a cycle after it is down that the toe is
        float         other = 0.5f;     // where in a cycle the right foot comes down after the left
    };
    // One stand of a foot: from `strike` to `lift` it is at `at`, facing `facing`; then it goes to the next one's.
    struct Stand {
        double strike = 0, lift = 0;
        Vec3   at{};
        float  facing = 0;
        double touch = std::numeric_limits<double>::infinity();  // from when its toe stays at `ball` instead
        Vec3   ball{};
        Vec3   lifted{};           // where its ankle is held as it is lifted
        Vec3   begun{}, ending{};  // where the pose had it at its strike and lift, for the swing between stands
        double down_at = std::numeric_limits<double>::quiet_NaN();  // the cycle's phase it came down at, walking
    };
    // The way at one moment, `rate` of them a second.
    struct Sample {
        Vec3                at{};
        float               facing = 0, speed = 0, moving = 0;
        double              phase = 0;
        std::array<Vec3, 2> feet{};  // where the pose the gaits make would have each foot (the character's start space)
        std::array<Vec3, 2> toes{};    // … its toe from it (the character's own space)
        std::array<Vec3, 2> thighs{};  // … and its thigh (the start space)
        float               drop = 0;  // how far the hips come down then, so that each leg reaches
    };
    [[nodiscard]] Sample sampled(double time) const noexcept;
    // Where a foot's ankle is to be at a time (the start space): held where its stand holds it — `offset`: its toe from it
    // as the foot is now — or on its way to the next, from where the gaits have it (`free`); and which way it faces.
    [[nodiscard]] std::pair<Vec3, float> aimed(std::size_t side, double time, Vec3 free, Vec3 offset, float moving) const noexcept;
    // How the cycles mix at a speed: each gait's weight.
    void mix_at(float speed, std::span<float> weights) const noexcept;
    // The gaits mixed at a phase of their cycle and a speed.
    void cycled(const Rig& rig, double phase, float speed, std::span<Transform> out, std::span<Transform> room) const noexcept;

    Going                             going_;
    std::array<std::uint32_t, 2>      toes_{};
    std::vector<Cycle>                cycles_;
    std::vector<float>                speeds_;
    std::vector<Sample>               samples_;  // `rate` a second from 0
    std::array<std::vector<Stand>, 2> stands_;
    std::vector<std::pair<double, double>> stepping_;  // from when to when its feet are put
    double                            arrived_ = 0;
    Pose                              stood_;          // the pose it stands as
};

}  // namespace hanim::skeleton
