// hanim.skeleton:matching — the next pose found instead of drawn as a graph: the moments of the clips in a table of
// what matters about each (where the feet are and how they go, how the hips go, where the character is over the next
// second and which way it faces), and every so often the moment nearest to the one that plays and the way that is asked
// for taken, gone over to by inertia (motion matching: Clavet, GDC 2016; the table of 27 numbers Holden's). What was
// taken is a function of what was asked and when: each choice says what it was made among, what each part of a
// moment cost, and why the one that played was left or kept.
//
//     auto moments = Moments::make(*rig, {.takes = {{strolls}, {circles}, {idle, true}}, .hips = hips, .feet = {left, right}});
//     CrowdOf<MatchingStage> crowd(rig, MatchingStage(std::make_shared<const Moments>(std::move(*moments))));
//     crowd.characters()[0].stage.go({0, 0, 1.4f});                      // metres a second, in the world
//     for (const Considered& one : crowd.characters()[0].stage.considered(5)) …   // why it plays what it plays
export module hanim.skeleton:matching;

import std;
import mlibs.math;
import mlibs.geom;
import :clip;
import :player;

export namespace hanim::skeleton {

// What is searched, and what a moment is compared by.
struct Matching {
    struct Take {
        std::uint32_t clip = 0;
        bool          loop = false;  // round and round (a cycle, an idle); else to its end, the last second of it played but not come to
    };
    std::vector<Take>          takes;
    std::uint32_t              hips = 0;
    std::vector<std::uint32_t> feet;  // 1 to 4 ankles
    std::array<float, 3>       ahead{0.33f, 0.67f, 1.0f};  // seconds ahead the way is compared at, rising
    float                      rate = 30;  // moments a second
    // How much a part counts beside the others, each first brought to its own spread over the moments.
    struct Weights {
        float feet = 0.75f, stepping = 1, hips = 1, way = 1, facing = 1.5f;
    } weights;
};
// The parts of a moment: where the feet are, how fast they go, how fast the hips go, where the character is over the
// next second, which way it faces.
enum class Part : std::uint8_t { feet, stepping, hips, way, facing };
inline constexpr std::size_t parts = 5;

// The moments of a rig's takes, each some numbers; made once and shared.
class Moments {
public:
    static constexpr std::size_t most_dimensions = 39;  // of four feet; 27 of two

    // Refused: no take, a clip or a joint the rig has not, a take shorter than the way ahead, a number out of range.
    [[nodiscard]] static std::expected<Moments, Error> make(const Rig& rig, Matching matching);

    struct Moment {
        std::uint32_t take = 0;
        float         time = 0;  // seconds of its clip
    };
    [[nodiscard]] std::size_t size() const noexcept { return runs_.size(); }
    [[nodiscard]] std::size_t dimensions() const noexcept { return runs_.dimensions(); }
    [[nodiscard]] const Matching& matching() const noexcept { return matching_; }
    [[nodiscard]] Moment at(std::uint32_t index) const noexcept;
    // The one nearest to a time of a take: past the last of a take that ends, none.
    [[nodiscard]] std::optional<std::uint32_t> index(const Moment& moment) const noexcept;
    // Its numbers as they are compared.
    [[nodiscard]] std::span<const double> numbers(std::uint32_t index) const noexcept { return runs_.point(index); }

    // Where the character is to be at each time ahead and which way it is to face then, in its own space: level.
    struct Way {
        std::array<Vec3, 3> to{}, facing{};
    };
    // What is looked for: the feet and the hips as at `from` (none: as they are on the whole), going `way`.
    void ask(std::optional<std::uint32_t> from, const Way& way, std::span<double> out) const noexcept;

    struct Found {
        std::uint32_t index = 0;
        double        cost = 0;  // the squared distance of the numbers, weighted
    };
    // The nearest, of two as near the earlier; `near`: looked at first (the answer is the same).
    [[nodiscard]] Found nearest(std::span<const double> asked, std::uint32_t near = 0) const;
    // What a moment costs, by part.
    [[nodiscard]] std::array<double, parts> costs(std::span<const double> asked, std::uint32_t index) const noexcept;
    // The `count` best, each nearer than the moments of its take a fifth of a second about it: what else there was.
    [[nodiscard]] std::vector<Found> best(std::span<const double> asked, std::size_t count) const;

private:
    struct Held {
        std::uint32_t first = 0, count = 0;  // its moments
        float         seconds = 0;
        bool          loop = false;
    };
    Matching                  matching_;
    std::vector<Held>         takes_;
    std::vector<double>       middle_, scale_;  // a number is (raw − middle) × scale
    mlibs::geom::NearestRuns  runs_;
};

// How a character goes after what it is asked.
struct Following {
    float settle = 1.2f;   // seconds in which the speed and the heading it means to have come within 1 % of the ones asked
    float every = 0.1f;    // seconds between two searches; a new wish and the end of a take are searched for at once
    float inertial = 0.3f;  // seconds a pose cut from is gone over in
    float better = 0.3f;   // how much less another moment is to cost than the one that plays, as a share of it
    float pace = 0.15f;    // how much faster or slower than it was made a take may be played, to go as fast as is meant
    float steer = 1.0f;    // radians a second it may turn beyond what its takes turn it, while it goes; 0: by them alone
};

// A moment as a choice saw it.
struct Considered {
    Moments::Moment            moment;
    double                     cost = 0;
    std::array<double, parts>  by_part{};
    bool                       played = false;  // it was playing then
    bool                       taken = false;   // it plays now
};

// The stage that finds: any clip at any time is its to play.
class MatchingStage {
public:
    explicit MatchingStage(std::shared_ptr<const Moments> moments, Following following = {});

    // To go so fast and that way (metres a second, level, in the world), facing `facing` (none: the way it goes, and
    // where it stands the way it faced last).
    void go(Vec3 velocity, std::optional<Vec3> facing = {}) noexcept;

    void advance(const Rig& rig, float seconds, Choice& choice);
    // Where its character is, before each step.
    void placed(const Motion& at) noexcept { turned_ = yaw(at.turned); }
    [[nodiscard]] bool inertial() const noexcept { return true; }
    void save(Image& image) const;
    [[nodiscard]] bool restore(Reading& reading);

    [[nodiscard]] const Moments& moments() const noexcept { return *moments_; }
    [[nodiscard]] const Following& following() const noexcept { return following_; }
    [[nodiscard]] Moments::Moment playing() const noexcept { return playing_; }
    // What it was asked for, and the speed it means to have now.
    [[nodiscard]] Vec3 wanted() const noexcept { return wanted_; }
    [[nodiscard]] Vec3 going() const noexcept { return going_; }
    // The last search: when, from which moment (none: the first, or a take at its end), what it found.
    struct Searched {
        std::uint64_t step = 0;
        std::uint32_t from = nowhere, found = nowhere;
        double        kept_for = 0, cost = 0;  // what the one that played cost, and the one found
        bool          taken = false;
    };
    static constexpr std::uint32_t nowhere = 0xffffffffu;
    [[nodiscard]] const Searched& last() const noexcept { return last_; }
    // What the last search was made among: the one that played, then the `count` best, the nearest first.
    [[nodiscard]] std::vector<Considered> considered(std::size_t count = 5) const;

private:
    [[nodiscard]] Moments::Way way() const noexcept;
    // How fast the take that plays is played, 1 as it was made.
    [[nodiscard]] float pace(const Rig& rig) const noexcept;
    void look(bool over);

    std::shared_ptr<const Moments> moments_;
    Following                      following_;
    Moments::Moment                playing_;
    bool                           started_ = false, changed_ = true;
    Vec3                           wanted_, going_, gaining_;
    Quat                           facing_, turned_;       // which way it is to face; how its character is turned
    float                          apart_ = 0, turning_ = 0;  // the heading it means to have, in radians from `facing_`, and how fast that changes
    float                          since_ = 0;
    std::uint64_t                  steps_ = 0;
    Searched                       last_;
    std::array<double, Moments::most_dimensions> asked_{};
};

}  // namespace hanim::skeleton
