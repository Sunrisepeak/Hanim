// hanim.core:camera — a camera's course: where it is, which way it looks and how wide, for every time.
//
//     auto turn = anim::camera::orbit({0, 1, 0}, 6, {.height = 2, .duration = seconds(8)});
//     auto push = anim::camera::dolly(turn.value(seconds(8)), {0, 1, 0}, 3, {.keep_framing = true});   // a dolly zoom
//     auto chase = anim::camera::follow(runner_track, {.offset = {0, 2, 6}, .lag = seconds(0.3)});
//     CameraPose pose = chase.value(seconds(1.5));     // any time, any order
//
// The recipes are data (their kind and parameters) and each value a pure function of time: a video renders
// a frame in any order, an agent seeks any moment and gets the same bits. A camera looks along its −Z with
// +Y up (mlibs.math's convention); `view()` is the world-to-camera matrix a renderer's view takes.
export module hanim.core:camera;

import std;
import :math;
import :time;
import :ease;
import :value;
import :motion;

export namespace hanim {

struct CameraPose {
    Vec3     eye;
    Rotation orientation{};
    double   field_of_view = 0.8;  // vertical, radians

    // The camera's placement in the world (unit scale) and its inverse, the view.
    [[nodiscard]] Placement placement() const noexcept;
    [[nodiscard]] ::mlibs::math::Mat4 view() const noexcept;
    // Which way it looks (its −Z in the world), of length 1.
    [[nodiscard]] Vec3 forward() const noexcept;
};

// The orientation that looks from `eye` at `target`, `up` roughly up; where there is none (the two at one
// place, or up along the line of sight), the identity.
[[nodiscard]] Rotation facing(Vec3 eye, Vec3 target, Vec3 up = {0, 1, 0}) noexcept;

// Where a camera's subject is over time: positions keyed in time (one key: it stands still).
using Aim = Track<Vec3>;
[[nodiscard]] Aim still(Vec3 at);

namespace anim::camera {

// Round a centre on a circle about +Y: from the angle `from` (0: on the centre's +Z side) by `turn` radians,
// `height` above the centre, always looking at it.
struct OrbitOptions {
    double  from = 0;
    double  turn = 6.283185307179586;
    double  height = 0;
    seconds duration{6};
    Ease    ease = ease::in_out_sine;
    double  field_of_view = 0.8;
};
// Toward `subject` along the line from the eye by `distance` (below 0: away), the orientation kept. With
// `keep_framing`, a dolly zoom: the field of view widens as the camera nears, so what stands at the subject's
// distance keeps its size on the screen while what is behind it grows away.
struct DollyOptions {
    seconds duration{1.5};
    Ease    ease = ease::in_out_cubic;
    bool    keep_framing = false;
};
// Behind a moving subject: at `offset` from where it was `lag` before, looking at where it is now.
struct FollowOptions {
    Vec3    offset{0, 2, 6};
    seconds lag{0.25};
    double  field_of_view = 0.8;
    Vec3    up{0, 1, 0};
};
// Turning in place from the pose it has to face a subject (which may move), then keeping it in the middle.
struct LookOptions {
    seconds duration{0.8};
    Ease    ease = ease::in_out_cubic;
    Vec3    up{0, 1, 0};
};

}  // namespace anim::camera
class CameraCourse;
namespace anim::camera {
[[nodiscard]] CameraCourse orbit(Vec3 centre, double radius, OrbitOptions options = {});
[[nodiscard]] CameraCourse dolly(const CameraPose& from, Vec3 subject, double distance, DollyOptions options = {});
[[nodiscard]] CameraCourse follow(Aim subject, FollowOptions options = {});
[[nodiscard]] CameraCourse look_at(const CameraPose& from, Aim subject, LookOptions options = {});

}  // namespace anim::camera

class CameraCourse {
public:
    enum class Kind : std::uint8_t { orbit, dolly, follow, look };

    [[nodiscard]] CameraPose value(seconds t) const;
    // When it reaches its end (a follow has none of its own: its subject's last key and the lag).
    [[nodiscard]] seconds duration() const noexcept;
    [[nodiscard]] Kind kind() const noexcept { return kind_; }

private:
    friend CameraCourse anim::camera::orbit(Vec3, double, anim::camera::OrbitOptions);
    friend CameraCourse anim::camera::dolly(const CameraPose&, Vec3, double, anim::camera::DollyOptions);
    friend CameraCourse anim::camera::follow(Aim, anim::camera::FollowOptions);
    friend CameraCourse anim::camera::look_at(const CameraPose&, Aim, anim::camera::LookOptions);
    [[nodiscard]] double progress(seconds t) const noexcept;

    Kind       kind_ = Kind::orbit;
    CameraPose start_{};
    Vec3       centre_{}, up_{0, 1, 0}, offset_{};
    double     radius_ = 0, from_ = 0, turn_ = 0, height_ = 0, distance_ = 0;
    seconds    duration_{0}, lag_{0};
    Ease       ease_ = ease::linear;
    bool       keep_framing_ = false;
    Aim        aim_;
};

}  // namespace hanim
