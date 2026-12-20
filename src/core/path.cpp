module hanim.core;

import std;
import mlibs.geom;

namespace hanim {

namespace {

Vec2 cubic_point(const Vec2& p0, const Vec2& c1, const Vec2& c2, const Vec2& p1, double t) noexcept {
    double u = 1.0 - t;
    double a = u * u * u, b = 3.0 * u * u * t, c = 3.0 * u * t * t, d = t * t * t;
    return {a * p0.x + b * c1.x + c * c2.x + d * p1.x, a * p0.y + b * c1.y + c * c2.y + d * p1.y};
}

Vec2 cubic_tangent(const Vec2& p0, const Vec2& c1, const Vec2& c2, const Vec2& p1, double t) noexcept {
    double u = 1.0 - t;
    double a = 3.0 * u * u, b = 6.0 * u * t, c = 3.0 * t * t;
    return {a * (c1.x - p0.x) + b * (c2.x - c1.x) + c * (p1.x - c2.x),
            a * (c1.y - p0.y) + b * (c2.y - c1.y) + c * (p1.y - c2.y)};
}


}  // namespace

bool PointPath::valid() const noexcept {
    for (double value : {control1.x, control1.y, control2.x, control2.y})
        if (!std::isfinite(value) || std::abs(value) > 1e6) return false;
    return std::isfinite(noise.amplitude) && noise.amplitude >= 0 && noise.amplitude <= 1e6 && std::isfinite(noise.scale) &&
        noise.scale > 0 && noise.scale <= 1e12 && std::isfinite(noise.speed) && std::abs(noise.speed) <= 1e6 &&
        noise.field <= PathNoise::Field::curl;
}

Vec2 PointPath::interpolate(Vec2 from, Vec2 to, double progress) const noexcept {
    auto base = lerp(from, to, progress);
    if (linear() || progress <= 0 || progress >= 1) return base;
    if (noise.amplitude != 0) {
        const double envelope = 16 * progress * progress * (1 - progress) * (1 - progress);
        const double drift = noise.speed * progress;
        const double x = from.x / noise.scale + drift, y = from.y / noise.scale + drift * 0.6180339887498949;
        if (noise.field == PathNoise::Field::curl) {
            // Curl noise reaches about ±2.5; halve it towards ±amplitude.
            const auto flow = mlibs::math::curl_noise(x, y, noise.seed);
            base.x += noise.amplitude * envelope * 0.5 * flow[0];
            base.y += noise.amplitude * envelope * 0.5 * flow[1];
        } else {
            base.x += noise.amplitude * envelope * mlibs::math::gradient_noise(x, y, noise.seed).value;
            base.y += noise.amplitude * envelope * mlibs::math::gradient_noise(x, y, noise.seed ^ mlibs::math::golden).value;
        }
    }
    if (from == to || (control1 == Vec2{} && control2 == Vec2{})) return base;
    const double a = 3 * (1 - progress) * (1 - progress) * progress;
    const double b = 3 * (1 - progress) * progress * progress;
    const double along = a * control1.x + b * control2.x;
    const double normal = a * control1.y + b * control2.y;
    const double dx = to.x - from.x, dy = to.y - from.y;
    return {base.x + dx * along - dy * normal, base.y + dy * along + dx * normal};
}

MotionPath& MotionPath::move_to(Vec2 p) {
    cursor_ = p;
    subpath_start_ = p;
    return *this;
}

MotionPath& MotionPath::line_to(Vec2 p) {
    // A line as a cubic with controls at its thirds, so it is uniform in t.
    Vec2 c1{cursor_.x + (p.x - cursor_.x) / 3.0, cursor_.y + (p.y - cursor_.y) / 3.0};
    Vec2 c2{cursor_.x + 2.0 * (p.x - cursor_.x) / 3.0, cursor_.y + 2.0 * (p.y - cursor_.y) / 3.0};
    append(c1, c2, p);
    return *this;
}

MotionPath& MotionPath::quad_to(Vec2 q, Vec2 p) {
    Vec2 c1{cursor_.x + 2.0 / 3.0 * (q.x - cursor_.x), cursor_.y + 2.0 / 3.0 * (q.y - cursor_.y)};
    Vec2 c2{p.x + 2.0 / 3.0 * (q.x - p.x), p.y + 2.0 / 3.0 * (q.y - p.y)};
    append(c1, c2, p);
    return *this;
}

MotionPath& MotionPath::cubic_to(Vec2 c1, Vec2 c2, Vec2 p) {
    append(c1, c2, p);
    return *this;
}

MotionPath& MotionPath::close() {
    if (cursor_ != subpath_start_) line_to(subpath_start_);
    return *this;
}

void MotionPath::append(Vec2 c1, Vec2 c2, Vec2 p1) {
    Segment s;
    s.p0 = cursor_;
    s.c1 = c1;
    s.c2 = c2;
    s.p1 = p1;
    s.start = total_;
    s.lengths = mlibs::geom::ArcTable::measure(samples, [&](double t) { return cubic_point(s.p0, s.c1, s.c2, s.p1, t); });
    total_ += s.lengths.length();
    segments_.push_back(s);
    cursor_ = p1;
}

std::pair<std::size_t,double> MotionPath::locate(double u) const noexcept {
    double target = dm::clamp(u, 0.0, 1.0) * total_;
    auto it = std::ranges::upper_bound(segments_, target, {}, &Segment::start);
    const Segment& s = it == segments_.begin() ? segments_.front() : *(it - 1);
    return {static_cast<std::size_t>(&s - segments_.data()), s.lengths.parameter(target - s.start)};
}

MotionPath::Pose MotionPath::at(double u) const noexcept {
    if(segments_.empty())return {cursor_,0};
    const auto [index,t]=locate(u);const auto& s=segments_[index];
    const auto tangent=cubic_tangent(s.p0,s.c1,s.c2,s.p1,t);
    return {cubic_point(s.p0,s.c1,s.c2,s.p1,t),dm::atan2(tangent.y,tangent.x)};
}
Vec2 MotionPath::point(double u) const noexcept {
    if(segments_.empty())return cursor_;
    const auto [index,t]=locate(u);const auto& s=segments_[index];
    return cubic_point(s.p0,s.c1,s.c2,s.p1,t);
}
bool MotionPath::valid() const noexcept {
    auto finite=[](Vec2 p){return std::isfinite(p.x) && std::isfinite(p.y);};
    if(!finite(cursor_) || !finite(subpath_start_) || !std::isfinite(total_) || total_<0)return false;
    double end=0;
    for(const auto& s:segments_) {
        if(!finite(s.p0) || !finite(s.c1) || !finite(s.c2) || !finite(s.p1) || s.start!=end)return false;
        if(s.lengths.steps()!=static_cast<std::size_t>(samples) || !s.lengths.valid())return false;
        end+=s.lengths.length();if(!std::isfinite(end))return false;
    }
    return end==total_;
}
bool MotionPath::continuous() const noexcept {
    for(std::size_t i=1;i<segments_.size();++i)if(segments_[i-1].p1!=segments_[i].p0)return false;
    return true;
}

// ── paths in space ─────────────────────────────────────────────────────────

namespace {

Vec3 add(Vec3 a, Vec3 b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(Vec3 a, Vec3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 times(Vec3 a, double k) noexcept { return {a.x * k, a.y * k, a.z * k}; }
double dot3(Vec3 a, Vec3 b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross3(Vec3 a, Vec3 b) noexcept { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unit(Vec3 a) noexcept {
    const double size = dm::sqrt(dot3(a, a));
    return size > 0 ? times(a, 1.0 / size) : Vec3{};
}

Vec3 cubic_point3(const Vec3& p0, const Vec3& c1, const Vec3& c2, const Vec3& p1, double t) noexcept {
    double u = 1.0 - t;
    double a = u * u * u, b = 3.0 * u * u * t, c = 3.0 * u * t * t, d = t * t * t;
    return {a * p0.x + b * c1.x + c * c2.x + d * p1.x, a * p0.y + b * c1.y + c * c2.y + d * p1.y,
            a * p0.z + b * c1.z + c * c2.z + d * p1.z};
}

// The unit direction of travel at t; where the derivative vanishes (a control on its end point), the
// direction toward the next control that differs, then the chord.
Vec3 cubic_direction3(const Vec3& p0, const Vec3& c1, const Vec3& c2, const Vec3& p1, double t) noexcept {
    double u = 1.0 - t;
    double a = 3.0 * u * u, b = 6.0 * u * t, c = 3.0 * t * t;
    const Vec3 derivative = add(add(times(sub(c1, p0), a), times(sub(c2, c1), b)), times(sub(p1, c2), c));
    Vec3 direction = unit(derivative);
    if (direction == Vec3{}) direction = unit(t < 0.5 ? sub(c2, p0) : sub(p1, c1));
    if (direction == Vec3{}) direction = unit(sub(p1, p0));
    return direction;
}

// A frame's rotation: local −Z along `tangent`, +Y along `up` (unit, at right angles), +X their cross.
Rotation frame_rotation(Vec3 tangent, Vec3 up) noexcept {
    const Vec3 side = cross3(tangent, up);
    mlibs::math::Mat4 axes;
    const auto put = [&](std::size_t column, Vec3 axis) {
        axes.at(column, 0) = static_cast<float>(axis.x), axes.at(column, 1) = static_cast<float>(axis.y),
        axes.at(column, 2) = static_cast<float>(axis.z);
    };
    put(0, side), put(1, up), put(2, times(tangent, -1.0));
    const auto parts = mlibs::math::decompose(axes);
    return parts ? parts->rotation : Rotation{};
}

// An up at right angles to `tangent`: `hint` with its part along the tangent taken out; when the hint is
// along the tangent, +Z, then +X.
Vec3 upright(Vec3 tangent, Vec3 hint) noexcept {
    for (const Vec3 candidate : {hint, Vec3{0, 0, 1}, Vec3{1, 0, 0}}) {
        const Vec3 across = unit(sub(candidate, times(tangent, dot3(candidate, tangent))));
        if (across != Vec3{}) return across;
    }
    return {0, 1, 0};
}

// `vector` turned by the least rotation that takes the unit `from` to the unit `to` (Rodrigues' formula
// about their cross); opposite directions leave it as it is.
Vec3 turned_between(Vec3 vector, Vec3 from, Vec3 to) noexcept {
    const Vec3 axis = cross3(from, to);
    const double sine = dm::sqrt(dot3(axis, axis)), cosine = dot3(from, to);
    if (!(sine > 0)) return vector;
    const Vec3 unit_axis = times(axis, 1.0 / sine);
    return add(add(times(vector, cosine), times(cross3(unit_axis, vector), sine)),
               times(unit_axis, dot3(unit_axis, vector) * (1.0 - cosine)));
}

}  // namespace

MotionPath3D& MotionPath3D::move_to(Vec3 p) {
    cursor_ = p;
    subpath_start_ = p;
    return *this;
}

MotionPath3D& MotionPath3D::line_to(Vec3 p) {
    append(add(cursor_, times(sub(p, cursor_), 1.0 / 3.0)), add(cursor_, times(sub(p, cursor_), 2.0 / 3.0)), p);
    return *this;
}

MotionPath3D& MotionPath3D::quad_to(Vec3 q, Vec3 p) {
    append(add(cursor_, times(sub(q, cursor_), 2.0 / 3.0)), add(p, times(sub(q, p), 2.0 / 3.0)), p);
    return *this;
}

MotionPath3D& MotionPath3D::cubic_to(Vec3 c1, Vec3 c2, Vec3 p) {
    append(c1, c2, p);
    return *this;
}

MotionPath3D& MotionPath3D::close() {
    if (cursor_ != subpath_start_) line_to(subpath_start_);
    return *this;
}

void MotionPath3D::append(Vec3 c1, Vec3 c2, Vec3 p1) {
    Segment s;
    s.p0 = cursor_, s.c1 = c1, s.c2 = c2, s.p1 = p1;
    s.start = total_;
    s.lengths = mlibs::geom::ArcTable::measure(samples, [&](double t) { return cubic_point3(s.p0, s.c1, s.c2, s.p1, t); });
    total_ += s.lengths.length();
    // The frames: the first from the up (or carried over from the last segment), each next by double
    // reflection — the reflection taking one sample to the next, then the one taking the reflected
    // tangent to the next tangent.
    Vec3 position = s.p0, tangent = cubic_direction3(s.p0, s.c1, s.c2, s.p1, 0.0);
    // A corner between segments: the carried frame turned by the least rotation between the two tangents.
    Vec3 up = carrying_ ? upright(tangent, turned_between(carried_up_, carried_tangent_, tangent)) : upright(tangent, up_);
    s.frames[0] = frame_rotation(tangent, up);
    for (int i = 1; i <= samples; ++i) {
        const double t = static_cast<double>(i) / samples;
        const Vec3 next = cubic_point3(s.p0, s.c1, s.c2, s.p1, t), next_tangent = cubic_direction3(s.p0, s.c1, s.c2, s.p1, t);
        const Vec3 step = sub(next, position);
        const double first = dot3(step, step);
        Vec3 next_up = turned_between(up, tangent, next_tangent);  // no step between them: a turn in place
        if (first > 0) {
            const Vec3 reflected_up = sub(up, times(step, 2.0 * dot3(step, up) / first));
            const Vec3 reflected_tangent = sub(tangent, times(step, 2.0 * dot3(step, tangent) / first));
            const Vec3 turn = sub(next_tangent, reflected_tangent);
            const double second = dot3(turn, turn);
            next_up = second > 0 ? sub(reflected_up, times(turn, 2.0 * dot3(turn, reflected_up) / second)) : reflected_up;
        }
        up = upright(next_tangent, next_up);
        tangent = next_tangent, position = next;
        s.frames[static_cast<std::size_t>(i)] = frame_rotation(tangent, up);
    }
    carried_tangent_ = tangent, carried_up_ = up, carrying_ = true;
    segments_.push_back(s);
    cursor_ = p1;
}

std::pair<std::size_t, double> MotionPath3D::locate(double u) const noexcept {
    const double target = dm::clamp(u, 0.0, 1.0) * total_;
    auto it = std::ranges::upper_bound(segments_, target, {}, &Segment::start);
    const Segment& s = it == segments_.begin() ? segments_.front() : *(it - 1);
    return {static_cast<std::size_t>(&s - segments_.data()), s.lengths.parameter(target - s.start)};
}

MotionPath3D::Pose MotionPath3D::at(double u) const noexcept {
    if (segments_.empty()) return {cursor_, {0, 0, -1}, frame_rotation({0, 0, -1}, upright({0, 0, -1}, up_))};
    const auto [index, t] = locate(u);
    const Segment& s = segments_[index];
    const double scaled = t * samples;
    const auto below = std::min<std::size_t>(static_cast<std::size_t>(scaled), samples - 1);
    const double share = scaled - static_cast<double>(below);
    const Rotation turn = share == 0.0 ? s.frames[below] : mlibs::math::slerp(s.frames[below], s.frames[below + 1], static_cast<float>(share));
    return {cubic_point3(s.p0, s.c1, s.c2, s.p1, t), cubic_direction3(s.p0, s.c1, s.c2, s.p1, t), turn};
}

Vec3 MotionPath3D::point(double u) const noexcept {
    if (segments_.empty()) return cursor_;
    const auto [index, t] = locate(u);
    const Segment& s = segments_[index];
    return cubic_point3(s.p0, s.c1, s.c2, s.p1, t);
}

Placement MotionPath3D::placement(double u) const noexcept {
    const Pose pose = at(u);
    return {{static_cast<float>(pose.position.x), static_cast<float>(pose.position.y), static_cast<float>(pose.position.z)},
            pose.orientation,
            {1, 1, 1}};
}

double PathCourse::progress(seconds t) const noexcept {
    const double local = (t - delay).count(), span = duration.count();
    if (local <= 0.0) return 0.0;
    if (span <= 0.0 || local >= span) return 1.0;
    return ease(local / span);
}

Placement PathCourse::value(seconds t) const noexcept {
    if (!path) return {};
    return path->placement(progress(t));
}

}  // namespace hanim
