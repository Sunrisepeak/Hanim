module hanim.core;

import std;

namespace hanim {

SpringParams SpringParams::response(double response_seconds, double bounce) noexcept {
    double r = response_seconds > 1e-6 ? response_seconds : 1e-6;
    double w0 = dm::two_pi / r;
    double b = dm::clamp(bounce, -0.999, 0.999);
    double zeta = b >= 0.0 ? 1.0 - b : 1.0 / (1.0 + b);
    return {w0 * w0, 2.0 * zeta * w0, 1.0};
}

double SpringParams::natural_frequency() const noexcept {
    return mass > 0 && stiffness > 0 ? dm::sqrt(stiffness / mass) : 0.0;
}

double SpringParams::damping_ratio() const noexcept {
    double km = stiffness * mass;
    return km > 0 ? damping / (2.0 * dm::sqrt(km)) : 0.0;
}

namespace {

// The first t ≥ 0 at which `done(t)` holds, for a predicate that stays true
// once true. Doubling to bracket, then a fixed bisection: the answer depends on
// the inputs only.
template <class F>
double first_true(F done, double scale) {
    if (done(0.0)) return 0.0;
    double hi = scale > 0 ? scale : 1.0;
    int guard = 0;
    while (!done(hi)) {
        hi *= 2.0;
        if (++guard > 200) return std::numeric_limits<double>::infinity();
    }
    double lo = 0.0;
    for (int i = 0; i < 64; ++i) {
        double mid = 0.5 * (lo + hi);
        if (done(mid)) hi = mid;
        else lo = mid;
    }
    return hi;
}

double settle_from_envelope(double amplitude, double limit, double rate) {
    // amplitude · e^(−rate·t) ≤ limit
    if (amplitude <= limit) return 0.0;
    if (rate <= 0.0) return std::numeric_limits<double>::infinity();
    return dm::log(amplitude / limit) / rate;
}

}  // namespace

Oscillator::Oscillator(double x0, double v0, double target, SpringParams p, Rest rest) noexcept
    : x0_(x0), v0_(v0), target_(target) {
    double A = x0 - target;
    double w0 = p.natural_frequency();
    if ((dm::abs(A) < rest.delta && dm::abs(v0) < rest.speed) || w0 <= 0.0) {
        regime_ = Regime::rest;
        settle_ = 0.0;
        return;
    }
    double zeta = p.damping_ratio();
    if (zeta < 1.0 - 1e-9) {
        regime_ = Regime::under;
        k_ = zeta * w0;
        w_ = w0 * dm::sqrt(1.0 - zeta * zeta);
        a_ = A;
        b_ = (v0 + k_ * A) / w_;
        double amp = dm::sqrt(a_ * a_ + b_ * b_);
        settle_ = std::max(settle_from_envelope(amp, rest.delta, k_),
                           settle_from_envelope(amp * w0, rest.speed, k_));
    } else if (zeta <= 1.0 + 1e-9) {
        regime_ = Regime::critical;
        k_ = w0;
        a_ = A;
        b_ = v0 + w0 * A;
        double pa = dm::abs(a_), pb = dm::abs(b_), k = k_;
        settle_ = first_true(
            [&](double t) {
                double e = dm::exp(-k * t);
                return e * (pa + pb * t) <= rest.delta && e * (pb + k * pa + k * pb * t) <= rest.speed;
            },
            1.0 / k);
    } else {
        regime_ = Regime::over;
        double s = dm::sqrt(zeta * zeta - 1.0);
        k_ = -w0 * (zeta - s);  // r1, the slow root
        w_ = -w0 * (zeta + s);  // r2
        a_ = (v0 - w_ * A) / (k_ - w_);
        b_ = A - a_;
        double amp = dm::abs(a_) + dm::abs(b_);
        double vamp = dm::abs(a_ * k_) + dm::abs(b_ * w_);
        settle_ = std::max(settle_from_envelope(amp, rest.delta, -k_),
                           settle_from_envelope(vamp, rest.speed, -k_));
    }
}

double Oscillator::position(double t) const noexcept {
    if (t >= settle_) return target_;
    if (t <= 0.0) return x0_;
    switch (regime_) {
        case Regime::rest: return target_;
        case Regime::under: {
            double e = dm::exp(-k_ * t);
            return target_ + e * (a_ * dm::cos(w_ * t) + b_ * dm::sin(w_ * t));
        }
        case Regime::critical: return target_ + dm::exp(-k_ * t) * (a_ + b_ * t);
        case Regime::over: return target_ + a_ * dm::exp(k_ * t) + b_ * dm::exp(w_ * t);
    }
    return target_;
}

double Oscillator::arrival_time() const noexcept {
    double at = settle_;
    switch (regime_) {
        case Regime::rest: break;
        case Regime::under: {  // a cos θ + b sin θ = 0, the first θ after 0
            const double angle = dm::atan2(-a_, b_);
            at = (angle > 0 ? angle : angle + std::numbers::pi) / w_;
            break;
        }
        case Regime::critical:  // a + b t = 0
            if (b_ != 0 && -a_ / b_ > 0) at = -a_ / b_;
            break;
        case Regime::over:  // a e^(r1 t) + b e^(r2 t) = 0
            if (a_ != 0 && -b_ / a_ > 0)
                if (const double crosses = dm::log(-b_ / a_) / (k_ - w_); crosses > 0) at = crosses;
            break;
    }
    return std::min(at, settle_);
}

double Oscillator::velocity(double t) const noexcept {
    if (t >= settle_) return 0.0;
    if (t < 0.0) return 0.0;
    switch (regime_) {
        case Regime::rest: return 0.0;
        case Regime::under: {
            double e = dm::exp(-k_ * t);
            double c = dm::cos(w_ * t), s = dm::sin(w_ * t);
            return e * ((b_ * w_ - k_ * a_) * c - (a_ * w_ + k_ * b_) * s);
        }
        case Regime::critical: return dm::exp(-k_ * t) * (b_ - k_ * (a_ + b_ * t));
        case Regime::over: return a_ * k_ * dm::exp(k_ * t) + b_ * w_ * dm::exp(w_ * t);
    }
    return 0.0;
}

Glide::Glide(double x0, double v0, DecayParams p) noexcept : x0_(x0), v0_(v0) {
    if (!(p.rate > 0.0 && p.rate < 1.0) || v0 == 0.0) {
        tau_ = 0.0;
        settle_ = 0.0;
        return;
    }
    tau_ = -1.0 / (1000.0 * dm::log(p.rate));
    double speed = dm::abs(v0);
    settle_ = std::max(settle_from_envelope(speed, p.rest.speed, 1.0 / tau_),
                       settle_from_envelope(speed * tau_, p.rest.delta, 1.0 / tau_));
}

double Glide::position(double t) const noexcept {
    if (t <= 0.0) return x0_;
    if (t >= settle_) return destination();
    return x0_ + v0_ * tau_ * (1.0 - dm::exp(-t / tau_));
}

double Glide::velocity(double t) const noexcept {
    if (t < 0.0 || t >= settle_) return 0.0;
    return v0_ * dm::exp(-t / tau_);
}

double interpolate(double x, std::span<const double> input, std::span<const double> output,
                   InterpolateOptions options) noexcept {
    std::size_t n = std::min(input.size(), output.size());
    if (n == 0) return x;
    if (n == 1) return output[0];
    auto segment = [&](std::size_t i, double u, bool eased) {
        return dm::mix(output[i], output[i + 1], eased ? options.ease(u) : u);
    };
    auto unit = [&](std::size_t i) {
        double span = input[i + 1] - input[i];
        return span > 0.0 ? (x - input[i]) / span : 1.0;
    };
    if (x < input[0]) {
        switch (options.left) {
            case Extrapolate::clamp:    return output[0];
            case Extrapolate::identity: return x;
            case Extrapolate::extend:   return segment(0, unit(0), false);
        }
    }
    if (x > input[n - 1]) {
        switch (options.right) {
            case Extrapolate::clamp:    return output[n - 1];
            case Extrapolate::identity: return x;
            case Extrapolate::extend:   return segment(n - 2, unit(n - 2), false);
        }
    }
    std::size_t i = static_cast<std::size_t>(std::ranges::upper_bound(input.first(n), x) - input.begin());
    if (i >= n) return output[n - 1];
    if (i == 0) i = 1;
    return segment(i - 1, unit(i - 1), true);
}

RotationCourse RotationCourse::through(std::span<const Rotation> keys, seconds duration) {
    RotationCourse out;
    out.duration_ = duration;
    for (const Rotation& key : keys) {
        Rotation kept = ::mlibs::math::normalized(key);
        if (!out.keys_.empty()) {
            const Rotation& before = out.keys_.back();
            if (before.x * kept.x + before.y * kept.y + before.z * kept.z + before.w * kept.w < 0) kept = {-kept.x, -kept.y, -kept.z, -kept.w};
        }
        out.keys_.push_back(kept);
    }
    const std::size_t count = out.keys_.size();
    for (std::size_t at = 0; at < count; ++at)
        out.controls_.push_back(::mlibs::math::squad_control(out.keys_[at == 0 ? 0 : at - 1], out.keys_[at], out.keys_[at + 1 < count ? at + 1 : at]));
    return out;
}

double smooth_through(std::span<const double> times, std::span<const double> values, double time) noexcept {
    const std::size_t count = std::min(times.size(), values.size());
    if (count == 0) return 0;
    if (count == 1 || time <= times[0]) return values[0];
    if (time >= times[count - 1]) return values[count - 1];
    const auto next = static_cast<std::size_t>(std::upper_bound(times.begin(), times.begin() + count, time) - times.begin());
    const std::size_t from = next - 1;
    const auto slope = [&](std::size_t of) { return (values[of + 1] - values[of]) / (times[of + 1] - times[of]); };
    // The speed it passes a value with: none at an end, none where the way turns or stands, else the two slopes' weighted
    // harmonic mean — never so fast that it goes past.
    const auto passes = [&](std::size_t at) {
        if (at == 0 || at + 1 == count) return 0.0;
        const double before = slope(at - 1), after = slope(at);
        if (before * after <= 0) return 0.0;
        const double left = times[at] - times[at - 1], right = times[at + 1] - times[at];
        const double first = 2 * right + left, second = right + 2 * left;
        return (first + second) / (first / before + second / after);
    };
    const double span = times[next] - times[from], u = (time - times[from]) / span, v = 1 - u;
    const double low = std::min(values[from], values[next]), high = std::max(values[from], values[next]);
    // (Between the two by its making; held there against the last bit of rounding, so that two alike are stood between.)
    return std::clamp(values[from] + (values[next] - values[from]) * u * u * (3 - 2 * u) + (passes(from) * v - passes(next) * u) * span * u * v, low, high);
}

std::array<Rotation, 2> RotationCourse::controls(std::size_t segment) const noexcept {
    if (segment + 1 >= keys_.size()) return {Rotation{}, Rotation{}};
    return {controls_[segment], controls_[segment + 1]};
}

Rotation RotationCourse::value(seconds t) const {
    if (keys_.empty()) return Rotation{};
    if (keys_.size() == 1 || !(duration_.count() > 0)) return t.count() <= 0 ? keys_.front() : keys_.back();
    const double segments = static_cast<double>(keys_.size() - 1);
    const double place = std::clamp(t.count() / duration_.count(), 0.0, 1.0) * segments;
    const std::size_t segment = std::min(static_cast<std::size_t>(place), keys_.size() - 2);
    const double share = place - static_cast<double>(segment);
    if (share >= 1) return keys_[segment + 1];
    return ::mlibs::math::squad(keys_[segment], controls_[segment], controls_[segment + 1], keys_[segment + 1], static_cast<float>(share));
}

}  // namespace hanim
