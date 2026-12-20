module hanim.core;

import std;

namespace hanim {

namespace {

namespace linear = ::mlibs::math;

Vec3 add(Vec3 a, Vec3 b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(Vec3 a, Vec3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 times(Vec3 a, double k) noexcept { return {a.x * k, a.y * k, a.z * k}; }
double length_of(Vec3 a) noexcept { return dm::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
linear::Vec3 narrow(Vec3 a) noexcept { return {static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(a.z)}; }

// tan(angle / 2) by det's functions.
double half_tangent(double angle) noexcept { return dm::sin(angle * 0.5) / dm::cos(angle * 0.5); }

}  // namespace

Placement CameraPose::placement() const noexcept { return {narrow(eye), orientation, {1, 1, 1}}; }

linear::Mat4 CameraPose::view() const noexcept {
    // The inverse of a rigid placement: the conjugate turn, then the eye moved back.
    const Rotation back = linear::conjugate(orientation);
    const linear::Vec3 moved = linear::rotate(back, narrow(eye)) * -1.0f;
    return linear::translation(moved) * linear::rotation(back);
}

Vec3 CameraPose::forward() const noexcept {
    const linear::Vec3 ahead = linear::rotate(orientation, {0, 0, -1});
    return {ahead.x, ahead.y, ahead.z};
}

Rotation facing(Vec3 eye, Vec3 target, Vec3 up) noexcept {
    // The camera's axes in the world: +X to its right, +Y above, −Z ahead; their matrix's rotation.
    const auto unit = [](Vec3 a) {
        const double size = length_of(a);
        return size > 0 ? times(a, 1.0 / size) : Vec3{};
    };
    const auto cross = [](Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
    const Vec3 ahead = unit(sub(target, eye)), right = unit(cross(ahead, up));
    if (ahead == Vec3{} || right == Vec3{}) return {};
    const Vec3 above = cross(right, ahead);
    linear::Mat4 axes;
    const auto put = [&](std::size_t column, Vec3 axis) {
        axes.at(column, 0) = static_cast<float>(axis.x), axes.at(column, 1) = static_cast<float>(axis.y),
        axes.at(column, 2) = static_cast<float>(axis.z);
    };
    put(0, right), put(1, above), put(2, times(ahead, -1.0));
    const auto parts = linear::decompose(axes);
    return parts ? parts->rotation : Rotation{};
}

Aim still(Vec3 at) {
    Aim out;
    out.key(seconds(0), at);
    return out;
}

double CameraCourse::progress(seconds t) const noexcept {
    const double span = duration_.count(), local = t.count();
    if (local <= 0.0) return 0.0;
    if (span <= 0.0 || local >= span) return 1.0;
    return ease_(local / span);
}

seconds CameraCourse::duration() const noexcept {
    if (kind_ == Kind::follow) return aim_.end() + lag_;
    return duration_;
}

CameraPose CameraCourse::value(seconds t) const {
    switch (kind_) {
        case Kind::orbit: {
            const double angle = from_ + turn_ * progress(t);
            const Vec3 eye{centre_.x + radius_ * dm::sin(angle), centre_.y + height_, centre_.z + radius_ * dm::cos(angle)};
            return {eye, facing(eye, centre_, up_), start_.field_of_view};
        }
        case Kind::dolly: {
            const double share = progress(t);
            const Vec3 toward = sub(centre_, start_.eye);
            const double away = length_of(toward);
            const Vec3 eye = away > 0 ? add(start_.eye, times(toward, distance_ * share / away)) : start_.eye;
            CameraPose out{eye, start_.orientation, start_.field_of_view};
            if (keep_framing_ && away > 0) {
                // What stands at the subject's distance d keeps its size: tan(fov / 2) · d is held.
                const double left = std::max(away - distance_ * share, away * 1e-3);
                const double held = half_tangent(start_.field_of_view) * away / left;
                out.field_of_view = std::min(2.0 * dm::atan(held), 3.0);
            }
            return out;
        }
        case Kind::follow: {
            const Vec3 behind = aim_.value(t - lag_), now = aim_.value(t);
            const Vec3 eye = add(behind, offset_);
            return {eye, facing(eye, now, up_), start_.field_of_view};
        }
        case Kind::look: {
            const Rotation toward = facing(start_.eye, aim_.value(t), up_);
            const double share = progress(t);
            return {start_.eye, share >= 1.0 ? toward : lerp(start_.orientation, toward, share), start_.field_of_view};
        }
    }
    return start_;
}

namespace anim::camera {

CameraCourse orbit(Vec3 centre, double radius, OrbitOptions options) {
    CameraCourse out;
    out.kind_ = CameraCourse::Kind::orbit;
    out.centre_ = centre, out.radius_ = radius, out.from_ = options.from, out.turn_ = options.turn, out.height_ = options.height;
    out.duration_ = options.duration, out.ease_ = options.ease;
    out.start_.field_of_view = options.field_of_view;
    return out;
}

CameraCourse dolly(const CameraPose& from, Vec3 subject, double distance, DollyOptions options) {
    CameraCourse out;
    out.kind_ = CameraCourse::Kind::dolly;
    out.start_ = from, out.centre_ = subject, out.distance_ = distance;
    out.duration_ = options.duration, out.ease_ = options.ease, out.keep_framing_ = options.keep_framing;
    return out;
}

CameraCourse follow(Aim subject, FollowOptions options) {
    CameraCourse out;
    out.kind_ = CameraCourse::Kind::follow;
    out.aim_ = std::move(subject), out.offset_ = options.offset, out.lag_ = options.lag, out.up_ = options.up;
    out.start_.field_of_view = options.field_of_view;
    return out;
}

CameraCourse look_at(const CameraPose& from, Aim subject, LookOptions options) {
    CameraCourse out;
    out.kind_ = CameraCourse::Kind::look;
    out.start_ = from, out.aim_ = std::move(subject), out.up_ = options.up;
    out.duration_ = options.duration, out.ease_ = options.ease;
    return out;
}

}  // namespace anim::camera

}  // namespace hanim
