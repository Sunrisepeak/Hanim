// hanim.core:path — motion along a curve, parameterised by distance.
//
// Animating "progress along a path" from 0 to 1 should move at the speed the
// ease says, not faster on long control-point spans; so the path is sampled
// into an arc-length table once, and a position is looked up by length.
export module hanim.core:path;

import std;
import mlibs.geom;
import :math;
import :time;
import :ease;
import :value;

export namespace hanim {

// A displacement along the way by a coherent noise field (convergence plan
// §6.8 ⑤), in the points' own units: each point samples the field where it
// starts (so a contour's shared vertices move alike), the field drifts
// `speed` features over the course, and an envelope 16s²(1−s)² holds both
// ends and their speeds exactly. Pure in (point, progress, seed): any seek
// order gives the same frame. mlibs.math's gradient or curl noise.
struct PathNoise {
    enum class Field : std::uint8_t { gradient, curl };
    Field         field = Field::gradient;
    double        amplitude = 0;  // the largest displacement, halfway
    double        scale = 1;      // the field's feature size
    double        speed = 1;      // features drifted over the whole course
    std::uint64_t seed = 0;
    friend constexpr bool operator==(const PathNoise&, const PathNoise&) noexcept = default;
};

// A point-to-point interpolation modifier, not a route in world space.
// Each control is an offset from the straight cubic's control in the
// endpoint chord frame: x along (to-from), y along its left normal (-dy,dx).
// Thus the same data works on vertices, translations or any other Vec2
// channel, independent of position, orientation and scale. Zero is linear.
struct PointPath {
    Vec2 control1{}, control2{};
    PathNoise noise{};  // added to the curve; absolute, not in the chord frame
    friend constexpr bool operator==(const PointPath& a, const PointPath& b) noexcept {
        return a.control1 == b.control1 && a.control2 == b.control2 && a.noise == b.noise;
    }
    // Bounded dimensionless controls; consumers validate once at prepare.
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] constexpr bool linear() const noexcept {
        return control1 == Vec2{} && control2 == Vec2{} && noise.amplitude == 0;
    }
    // Jitter (gradient noise) and swirl (curl noise) along the way.
    [[nodiscard]] static constexpr PointPath jitter(double amplitude, double scale, std::uint64_t seed = 0, double speed = 1) noexcept {
        return {{}, {}, {PathNoise::Field::gradient, amplitude, scale, speed, seed}};
    }
    [[nodiscard]] static constexpr PointPath swirl(double amplitude, double scale, std::uint64_t seed = 0, double speed = 1) noexcept {
        return {{}, {}, {PathNoise::Field::curl, amplitude, scale, speed, seed}};
    }
    // Midpoint displacement as a signed fraction of chord length. Positive
    // follows (-dy,dx); with screen coordinates positive y points down.
    [[nodiscard]] static constexpr PointPath bend(double amount) noexcept {
        return {{0, amount * (4.0 / 3.0)}, {0, amount * (4.0 / 3.0)}};
    }
    // Additive displacement in the SAME endpoint frame. This is not ordered
    // function composition; render effects have their separate ordered chain.
    // A path has one noise: the other's, when it has one.
    [[nodiscard]] constexpr PointPath added(PointPath other) const noexcept {
        return {{control1.x + other.control1.x, control1.y + other.control1.y},
                {control2.x + other.control2.x, control2.y + other.control2.y},
                other.noise.amplitude != 0 ? other.noise : noise};
    }
    // Pure, allocation-free point evaluation. Requires valid controls and
    // finite inputs. Like lerp, the baseline extrapolates outside [0,1]; the
    // modifier is zero outside that interval, including the exact endpoints.
    // A checked consumer also validates the resulting numerical range.
    [[nodiscard]] Vec2 interpolate(Vec2 from, Vec2 to, double progress) const noexcept;
};

// A similarity of the plane in complex form: x ↦ a·x + b, a = scale·(cos θ, sin θ). It carries a Bézier's control
// points to the carried curve's exactly.
struct Similarity {
    Vec2 a{1, 0}, b{};
    [[nodiscard]] constexpr Vec2 operator()(Vec2 x) const noexcept { return {a.x * x.x - a.y * x.y + b.x, a.y * x.x + a.x * x.y + b.y}; }
    [[nodiscard]] Similarity inverse() const noexcept;
};

// A turn between two ends (D-360): a similarity — a turn and a uniform scale about a centre, or a shift when nothing
// turns or grows — and the way along it, the similarity raised to the power t (the one-parameter group through it).
// Every point moves along a spiral about the centre: a circle when the size is kept, its distance to the centre the
// same all the way; a line when nothing turns or grows. Whole turns more spin about the pivot as it is carried. In
// complex form, with a = e^(log_scale + i·angle):
//     T(x)   = a·(x − pivot) + pivot + shift
//     T^t(x) = a^t·(x − pivot) + pivot + shift·(a^t − 1)/(a − 1)
// A shape between two drawings moves as T^t(lerp(p0, T⁻¹(p1), t)): the turn carries it, the rest of the difference
// goes along lines, and both ends are exact.
struct Turn {
    double angle = 0;      // radians, in (−π, π]: the shorter way
    double log_scale = 0;  // the size's logarithm
    int    turns = 0;      // whole turns more, signed
    Vec2   pivot{};        // the start's centroid
    Vec2   shift{};        // where the pivot goes

    // The similarity that best carries `from`'s points onto `to`'s, paired by index: the turn is the rotation nearest
    // their cross-covariance about their centroids (its polar factor), the scale the ratio of their spreads. Points
    // that do not spread, or no turn to read between them: the centroid's shift alone.
    [[nodiscard]] static Turn fit(std::span<const Vec2> from, std::span<const Vec2> to, int turns = 0) noexcept;
    [[nodiscard]] constexpr bool shift_only() const noexcept { return angle == 0 && log_scale == 0 && turns == 0; }
    // T^t: the identity at 0, the whole turn at 1.
    [[nodiscard]] Similarity at(double t) const noexcept;
    // The fixed point, when something turns or grows.
    [[nodiscard]] std::optional<Vec2> centre() const noexcept;

    // One instant of the way, worked out once for every point at it.
    struct Frame {
        Similarity carry;  // T^t
        Similarity back;   // T⁻¹
        double     t = 0;
        // A point between its two ends: the far one brought back, the difference along `path` (straight when
        // linear), then carried; the ends exactly.
        [[nodiscard]] Vec2 interpolate(Vec2 from, Vec2 to, const PointPath& path = {}) const noexcept;
    };
    [[nodiscard]] Frame frame(double t) const noexcept;
};

class MotionPath {
public:
    MotionPath& move_to(Vec2 p);
    MotionPath& line_to(Vec2 p);
    MotionPath& quad_to(Vec2 control, Vec2 p);
    MotionPath& cubic_to(Vec2 c1, Vec2 c2, Vec2 p);
    MotionPath& close();

    [[nodiscard]] double length() const noexcept { return total_; }
    [[nodiscard]] bool empty() const noexcept { return segments_.empty(); }
    [[nodiscard]] std::size_t segment_count() const noexcept { return segments_.size(); }
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] bool continuous() const noexcept;
    static constexpr int arc_samples_per_segment = 32;

    // Where the path is after the fraction u ∈ [0, 1] of its length, and the
    // direction of travel there (radians, atan2 of the tangent).
    struct Pose {
        Vec2   position;
        double angle = 0;
    };
    [[nodiscard]] Pose at(double u) const noexcept;
    [[nodiscard]] Vec2 point(double u) const noexcept;

private:
    static constexpr int samples = arc_samples_per_segment;  // per segment; enough for UI-scale curves
    struct Segment {
        Vec2 p0, c1, c2, p1;            // a line or quadratic is stored as a cubic
        mlibs::geom::ArcTable lengths;  // arc length at parameter i/samples (mlibs.geom's table)
        double start = 0;               // arc length before this segment
    };
    void append(Vec2 c1, Vec2 c2, Vec2 p1);
    [[nodiscard]] std::pair<std::size_t,double> locate(double u) const noexcept;

    std::vector<Segment> segments_;
    Vec2   cursor_{};
    Vec2   subpath_start_{};
    double total_ = 0;
};

// ── paths in space ─────────────────────────────────────────────────────────
//
// A path through space of lines and Béziers, sampled by arc length as the
// plane's is, with an orientation carried along it by parallel transport (a
// rotation-minimising frame: Wang, Jüttler, Zheng and Liu's double reflection,
// 2008): what follows the path turns only as much as the path does, without
// the Frenet frame's flips at inflections and straight stretches. A placement's
// −Z points along the way, +Y is the transported up (mlibs.math's camera
// convention: a camera following the path looks along it).
class MotionPath3D {
public:
    // The first frame's up (any vector not along the first tangent); +Y unless said.
    explicit MotionPath3D(Vec3 up = {0, 1, 0}) : up_(up) {}
    MotionPath3D& move_to(Vec3 p);
    MotionPath3D& line_to(Vec3 p);
    MotionPath3D& quad_to(Vec3 control, Vec3 p);
    MotionPath3D& cubic_to(Vec3 c1, Vec3 c2, Vec3 p);
    MotionPath3D& close();

    [[nodiscard]] double length() const noexcept { return total_; }
    [[nodiscard]] bool empty() const noexcept { return segments_.empty(); }
    [[nodiscard]] std::size_t segment_count() const noexcept { return segments_.size(); }
    static constexpr int arc_samples_per_segment = 32;

    // After the fraction u ∈ [0, 1] of its length: where, the unit direction of
    // travel, and the transported orientation (slerp between the frames at the
    // samples on either side).
    struct Pose {
        Vec3     position;
        Vec3     tangent;
        Rotation orientation;
    };
    [[nodiscard]] Pose at(double u) const noexcept;
    [[nodiscard]] Vec3 point(double u) const noexcept;
    // The pose as a placement (unit scale).
    [[nodiscard]] Placement placement(double u) const noexcept;

private:
    static constexpr int samples = arc_samples_per_segment;
    struct Segment {
        Vec3 p0, c1, c2, p1;
        mlibs::geom::ArcTable lengths;
        std::array<Rotation, samples + 1> frames{};  // the transported frame at parameter i/samples
        double start = 0;
    };
    void append(Vec3 c1, Vec3 c2, Vec3 p1);
    [[nodiscard]] std::pair<std::size_t, double> locate(double u) const noexcept;

    std::vector<Segment> segments_;
    Vec3   cursor_{};
    Vec3   subpath_start_{};
    Vec3   up_{0, 1, 0};
    double total_ = 0;
    // The last sample's frame, carried into the next segment.
    Vec3   carried_tangent_{}, carried_up_{};
    bool   carrying_ = false;
};

// A course along a path in space: progress 0 → 1 by arc length over
// `duration` through `ease`, after `delay`; its value is the placement there.
struct PathCourse {
    std::shared_ptr<const MotionPath3D> path;
    seconds duration{1};
    Ease    ease = ease::linear;
    seconds delay{0};

    [[nodiscard]] seconds total() const noexcept { return delay + duration; }
    [[nodiscard]] double progress(seconds t) const noexcept;
    [[nodiscard]] Placement value(seconds t) const noexcept;
};

}  // namespace hanim
