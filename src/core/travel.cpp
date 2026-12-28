module hanim.core;

import std;

namespace hanim {

namespace {

double length_of(Vec2 way) noexcept { return dm::sqrt(way.x * way.x + way.y * way.y); }
Vec2 plus(Vec2 one, Vec2 other) noexcept { return {one.x + other.x, one.y + other.y}; }
Vec2 scaled(Vec2 one, double by) noexcept { return {one.x * by, one.y * by}; }

}  // namespace

seconds travel_time(double distance, const TravelRules& rules) noexcept {
    if (!(distance > 0) || !std::isfinite(distance)) return seconds{0};
    constexpr double once = 0.05, doubling = 0.1, ln2 = std::numbers::ln2;
    const double size = std::max(1.0, rules.size);
    const double takes = once + doubling * dm::log(1 + distance / size) / ln2;
    const double pace = rules.pace > 0 ? rules.pace : 1;
    return seconds{std::clamp(takes, rules.least.count(), std::max(rules.least.count(), rules.most.count())) / pace};
}

Travel Travel::standing(Vec2 place) noexcept {
    Travel out;
    out.from_ = out.to_ = place;
    return out;
}

Travel Travel::onward(seconds start, Vec2 to, const TravelRules& rules, Vec2 passing) const noexcept {
    Travel out;
    out.from_ = at(start), out.speed_ = velocity(start);
    out.to_ = to, out.passing_ = passing;
    out.start_ = start;
    const Vec2 way{to.x - out.from_.x, to.y - out.from_.y};
    const double distance = length_of(way), speed = length_of(out.speed_);
    // On its way already, it comes back even to where it is.
    out.length_ = travel_time(std::max(distance, speed * rules.least.count()), rules);
    if (distance > 0) {
        // Towards the top; the less, the faster it already goes its own way.
        const double own = std::max(0.0, 1 - speed * out.length_.count() / distance);
        const double high = std::min(std::abs(rules.bend) * distance, rules.bow) * own * (rules.bend < 0 ? -1 : 1) / distance;
        out.bow_ = way.x < 0 ? Vec2{-way.y * high, way.x * high} : Vec2{way.y * high, -way.x * high};
    }
    return out;
}

// Between its two ends u = 0 … 1: the quintic that has their places and speeds and no acceleration at either, and the bow,
// 16 u² (1 − u)² of it, which has neither place nor speed at them.
Vec2 Travel::at(seconds time, Vec2 to) const noexcept {
    if (time >= arrives()) return to;  // asked of the moment itself: a start and a length added and taken apart need not give the length
    if (time <= start_) return from_;
    const double whole = length_.count(), u = std::min(1.0, (time - start_).count() / whole), cube = u * u * u, bump = u * (1 - u);
    const double there = cube * (10 - 15 * u + 6 * u * u);
    const double out = u - cube * (6 - 8 * u + 3 * u * u), in = -cube * (4 - 7 * u + 3 * u * u);
    Vec2 place = plus(scaled(from_, 1 - there), scaled(to, there));
    place = plus(place, plus(scaled(speed_, whole * out), scaled(passing_, whole * in)));
    return plus(place, scaled(bow_, 16 * bump * bump));
}

Vec2 Travel::velocity(seconds time) const noexcept {
    const double whole = length_.count();
    if (whole <= 0 || time < start_ || time > arrives()) return {};
    const double u = time == arrives() ? 1 : (time - start_).count() / whole, square = u * u, bump = u * (1 - u);
    const double there = 30 * bump * bump / whole;
    const double out = 1 - square * (18 - 32 * u + 15 * square), in = -square * (12 - 28 * u + 15 * square);
    Vec2 rate = scaled({to_.x - from_.x, to_.y - from_.y}, there);
    rate = plus(rate, plus(scaled(speed_, out), scaled(passing_, in)));
    return plus(rate, scaled(bow_, 32 * bump * (1 - 2 * u) / whole));
}

}  // namespace hanim
