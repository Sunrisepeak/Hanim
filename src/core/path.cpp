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

// ── turns ─────────────────────────────────────────────────────────────

namespace {

namespace det = mlibs::math::det;

// Complex products and quotients.
Vec2 times(Vec2 one, Vec2 other) noexcept { return {one.x * other.x - one.y * other.y, one.x * other.y + one.y * other.x}; }
Vec2 over(Vec2 one, Vec2 other) noexcept {
    const double norm = other.x * other.x + other.y * other.y;
    return {(one.x * other.x + one.y * other.y) / norm, (one.y * other.x - one.x * other.y) / norm};
}
// e^x − 1 without its cancellation near 0: Kahan's (u − 1)·x / log u.
double exp_minus_one(double x) noexcept {
    if (std::abs(x) < 1e-5) return x + x * x / 2 + x * x * x / 6;
    if (std::abs(x) > 0.5) return det::exp(x) - 1;
    const double u = det::exp(x);
    return u == 1 ? x : (u - 1) * x / det::log(u);
}
// (e^z − 1) / z for a complex z, without cancellation near 0 (where it is 1 + z/2 + z²/6).
Vec2 grown(Vec2 z) noexcept {
    if (std::abs(z.x) + std::abs(z.y) < 1e-6) return {1 + z.x / 2 + (z.x * z.x - z.y * z.y) / 6, z.y / 2 + z.x * z.y / 3};
    const double half = det::sin(z.y / 2);
    return over({exp_minus_one(z.x) * det::cos(z.y) - 2 * half * half, det::exp(z.x) * det::sin(z.y)}, z);
}

}  // namespace

Similarity Similarity::inverse() const noexcept {
    const Vec2 factor = over({1, 0}, a);
    const Vec2 moved = times(factor, b);
    return {factor, {-moved.x, -moved.y}};
}

Turn Turn::fit(std::span<const Vec2> from, std::span<const Vec2> to, int turns) noexcept {
    const std::size_t count = std::min(from.size(), to.size());
    Turn out{.turns = turns};
    if (count == 0) return out;
    Vec2 start{}, end{};
    for (std::size_t index = 0; index < count; ++index) {
        start = {start.x + from[index].x, start.y + from[index].y};
        end = {end.x + to[index].x, end.y + to[index].y};
    }
    start = {start.x / static_cast<double>(count), start.y / static_cast<double>(count)};
    end = {end.x / static_cast<double>(count), end.y / static_cast<double>(count)};
    out.pivot = start;
    out.shift = {end.x - start.x, end.y - start.y};
    double spread_from = 0, spread_to = 0, dot = 0, cross = 0;
    for (std::size_t index = 0; index < count; ++index) {
        const Vec2 one{from[index].x - start.x, from[index].y - start.y}, other{to[index].x - end.x, to[index].y - end.y};
        spread_from += one.x * one.x + one.y * one.y;
        spread_to += other.x * other.x + other.y * other.y;
        dot += one.x * other.x + one.y * other.y;
        cross += one.x * other.y - one.y * other.x;
    }
    // A spread within the coordinates' rounding is none.
    const double extent = std::max({1.0, std::abs(start.x), std::abs(start.y), std::abs(end.x), std::abs(end.y)}) * 1e-12;
    const double least = static_cast<double>(count) * extent * extent;
    if (spread_from <= least || spread_to <= least) return out;
    out.log_scale = (det::log(spread_to) - det::log(spread_from)) / 2;
    if (det::sqrt(dot * dot + cross * cross) > 1e-9 * det::sqrt(spread_from * spread_to)) out.angle = det::atan2(cross, dot);
    return out;
}

Similarity Turn::at(double t) const noexcept {
    if (t == 0) return {};
    Vec2 power, along;  // a^t, and (a^t − 1)/(a − 1)
    if (t == 1) {
        const double size = det::exp(log_scale);
        power = {size * det::cos(angle), size * det::sin(angle)};
        along = {1, 0};
    } else {
        const double size = det::exp(log_scale * t);
        power = {size * det::cos(angle * t), size * det::sin(angle * t)};
        const Vec2 whole = grown({log_scale, angle});
        const Vec2 part = grown({log_scale * t, angle * t});
        along = whole.x == 0 && whole.y == 0 ? Vec2{t, 0} : over(part, whole);
        along = {along.x * t, along.y * t};
        if (turns != 0) {
            const double spin = det::two_pi * turns * t;
            power = times(power, {det::cos(spin), det::sin(spin)});
        }
    }
    const Vec2 moved = times(shift, along), turned = times(power, pivot);
    return {power, {pivot.x + moved.x - turned.x, pivot.y + moved.y - turned.y}};
}

std::optional<Vec2> Turn::centre() const noexcept {
    const double size = det::exp(log_scale);
    const Vec2 rest{1 - size * det::cos(angle), -size * det::sin(angle)};
    if (std::abs(rest.x) + std::abs(rest.y) < 1e-12) return std::nullopt;
    const Vec2 away = over(shift, rest);
    return Vec2{pivot.x + away.x, pivot.y + away.y};
}

Turn::Frame Turn::frame(double t) const noexcept { return {at(t), at(1).inverse(), t}; }

Vec2 Turn::Frame::interpolate(Vec2 from, Vec2 to, const PointPath& path) const noexcept {
    if (t <= 0) return from;
    if (t >= 1) return to;
    const Vec2 back_there = back(to);
    return carry(path.linear() ? lerp(from, back_there, t) : path.interpolate(from, back_there, t));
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

Vec3 unit(Vec3 a) noexcept {
    const double size = dm::sqrt(dot(a, a));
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
    const Vec3 side = cross(tangent, up);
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
        const Vec3 across = unit(sub(candidate, times(tangent, dot(candidate, tangent))));
        if (across != Vec3{}) return across;
    }
    return {0, 1, 0};
}

// `vector` turned by the least rotation that takes the unit `from` to the unit `to` (Rodrigues' formula
// about their cross); opposite directions leave it as it is.
Vec3 turned_between(Vec3 vector, Vec3 from, Vec3 to) noexcept {
    const Vec3 axis = cross(from, to);
    const double sine = dm::sqrt(dot(axis, axis)), cosine = dot(from, to);
    if (!(sine > 0)) return vector;
    const Vec3 unit_axis = times(axis, 1.0 / sine);
    return add(add(times(vector, cosine), times(cross(unit_axis, vector), sine)),
               times(unit_axis, dot(unit_axis, vector) * (1.0 - cosine)));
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
        const double first = dot(step, step);
        Vec3 next_up = turned_between(up, tangent, next_tangent);  // no step between them: a turn in place
        if (first > 0) {
            const Vec3 reflected_up = sub(up, times(step, 2.0 * dot(step, up) / first));
            const Vec3 reflected_tangent =
                sub(tangent, times(step, 2.0 * dot(step, tangent) / first));
            const Vec3 turn = sub(next_tangent, reflected_tangent);
            const double second = dot(turn, turn);
            next_up = second > 0
                          ? sub(reflected_up, times(turn, 2.0 * dot(turn, reflected_up) / second))
                          : reflected_up;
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
