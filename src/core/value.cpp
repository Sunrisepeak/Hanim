module hanim.core;

import std;

namespace hanim {

double srgb_to_linear(double c) noexcept {
    if (c <= 0.04045) return c / 12.92;
    return dm::pow((c + 0.055) / 1.055, 2.4);
}

double linear_to_srgb(double c) noexcept {
    if (c <= 0.0031308) return 12.92 * c;
    return 1.055 * dm::pow(c, 1.0 / 2.4) - 0.055;
}

// Björn Ottosson's OKLab (2020), from linear sRGB through LMS.
OkLab linear_to_oklab(const LinearRgb& c) noexcept {
    double l = 0.4122214708 * c.r + 0.5363325363 * c.g + 0.0514459929 * c.b;
    double m = 0.2119034982 * c.r + 0.6806995451 * c.g + 0.1073969566 * c.b;
    double s = 0.0883024619 * c.r + 0.2817188376 * c.g + 0.6299787005 * c.b;
    double l_ = dm::cbrt(l), m_ = dm::cbrt(m), s_ = dm::cbrt(s);
    return {0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
            1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
            0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_};
}

LinearRgb oklab_to_linear(const OkLab& lab) noexcept {
    double l_ = lab.l + 0.3963377774 * lab.a + 0.2158037573 * lab.b;
    double m_ = lab.l - 0.1055613458 * lab.a - 0.0638541728 * lab.b;
    double s_ = lab.l - 0.0894841775 * lab.a - 1.2914855480 * lab.b;
    double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    return {4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
            -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s};
}

OkLab to_oklab(const Rgba& c) noexcept { return linear_to_oklab({srgb_to_linear(c.r), srgb_to_linear(c.g), srgb_to_linear(c.b)}); }

Rgba from_oklab(const OkLab& lab, float alpha) noexcept {
    const LinearRgb c = oklab_to_linear(lab);
    auto out = [](double v) { return static_cast<float>(dm::clamp(linear_to_srgb(dm::clamp(v, 0.0, 1.0)), 0.0, 1.0)); };
    return {out(c.r), out(c.g), out(c.b), alpha};
}

std::optional<Rgba> Rgba::parse_hex(std::string_view hex) noexcept {
    if (!hex.empty() && hex.front() == '#') hex.remove_prefix(1);
    auto digit = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    std::array<int, 4> v{0, 0, 0, 255};
    if (hex.size() == 3 || hex.size() == 4) {
        for (std::size_t i = 0; i < hex.size(); ++i) {
            int d = digit(hex[i]);
            if (d < 0) return std::nullopt;
            v[i] = d * 17;
        }
    } else if (hex.size() == 6 || hex.size() == 8) {
        for (std::size_t i = 0; i < hex.size() / 2; ++i) {
            int hi = digit(hex[2 * i]), lo = digit(hex[2 * i + 1]);
            if (hi < 0 || lo < 0) return std::nullopt;
            v[i] = hi * 16 + lo;
        }
    } else {
        return std::nullopt;
    }
    return bytes(v[0], v[1], v[2], v[3]);
}

namespace {
namespace linear = ::mlibs::math;
linear::Vec3 narrow3(double x, double y, double z) noexcept {
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
}
}  // namespace

Rotation geodesic<Rotation>::mix(const Rotation& from, const Rotation& to, double share) noexcept {
    return linear::slerp(from, to, static_cast<float>(share));
}

std::array<double, 3> geodesic<Rotation>::chart(const Rotation& base, const Rotation& value) noexcept {
    const linear::Vec3 half = linear::log(linear::conjugate(base) * linear::aligned(value, base));
    return {2.0 * half.x, 2.0 * half.y, 2.0 * half.z};
}

Rotation geodesic<Rotation>::place(const Rotation& base, const std::array<double, 3>& coordinates) noexcept {
    const Rotation turned = base * linear::exp(narrow3(coordinates[0] * 0.5, coordinates[1] * 0.5, coordinates[2] * 0.5));
    return linear::normalized(turned);
}

std::array<double, 3> geodesic<Rotation>::rate(const std::array<double, 3>& coordinates,
                                               const std::array<double, 3>& change) noexcept {
    const linear::Vec3 turn = linear::turn_of_change(narrow3(coordinates[0], coordinates[1], coordinates[2]),
                                                     narrow3(change[0], change[1], change[2]));
    return {turn.x, turn.y, turn.z};
}

std::array<double, 3> geodesic<Rotation>::change(const std::array<double, 3>& coordinates,
                                                 const std::array<double, 3>& rate) noexcept {
    const linear::Vec3 change = linear::change_of_turn(narrow3(coordinates[0], coordinates[1], coordinates[2]),
                                                       narrow3(rate[0], rate[1], rate[2]));
    return {change.x, change.y, change.z};
}

namespace {
// A placement's nine tangent lanes as translation, rotation and scale triples.
std::array<double, 3> part(const std::array<double, 9>& lanes, std::size_t first) noexcept {
    return {lanes[first], lanes[first + 1], lanes[first + 2]};
}
std::array<double, 9> joined(const linear::Vec3& translation, const std::array<double, 3>& rotation,
                             const linear::Vec3& scale) noexcept {
    return {translation.x, translation.y, translation.z, rotation[0], rotation[1], rotation[2], scale.x, scale.y, scale.z};
}
std::array<double, 9> joined(const std::array<double, 3>& translation, const std::array<double, 3>& rotation,
                             const std::array<double, 3>& scale) noexcept {
    return {translation[0], translation[1], translation[2], rotation[0], rotation[1], rotation[2], scale[0], scale[1], scale[2]};
}
}  // namespace

Placement geodesic<Placement>::mix(const Placement& from, const Placement& to, double share) noexcept {
    return linear::mix(from, to, static_cast<float>(share));
}

std::array<double, 9> geodesic<Placement>::chart(const Placement& base, const Placement& value) noexcept {
    return joined(value.translation - base.translation, geodesic<Rotation>::chart(base.rotation, value.rotation),
                  value.scale - base.scale);
}

Placement geodesic<Placement>::place(const Placement& base, const std::array<double, 9>& coordinates) noexcept {
    const auto moved = [&](const linear::Vec3& from, std::size_t first) {
        return narrow3(from.x + coordinates[first], from.y + coordinates[first + 1], from.z + coordinates[first + 2]);
    };
    return {moved(base.translation, 0), geodesic<Rotation>::place(base.rotation, part(coordinates, 3)), moved(base.scale, 6)};
}

std::array<double, 9> geodesic<Placement>::rate(const std::array<double, 9>& coordinates,
                                                const std::array<double, 9>& change) noexcept {
    return joined(part(change, 0), geodesic<Rotation>::rate(part(coordinates, 3), part(change, 3)), part(change, 6));
}

std::array<double, 9> geodesic<Placement>::change(const std::array<double, 9>& coordinates,
                                                  const std::array<double, 9>& rate) noexcept {
    return joined(part(rate, 0), geodesic<Rotation>::change(part(coordinates, 3), part(rate, 3)), part(rate, 6));
}

std::array<double, 6> Transform2D::matrix() const noexcept {
    // M = T · R · K · S, with K the x-skew.
    double c = dm::cos(rotate), s = dm::sin(rotate);
    double k = skew_x == 0.0 ? 0.0 : dm::sin(skew_x) / dm::cos(skew_x);
    // R·K = [c, c·k − s; s, s·k + c]
    double a = c * sx;
    double b = s * sx;
    double cc = (c * k - s) * sy;
    double d = (s * k + c) * sy;
    return {a, b, cc, d, tx, ty};
}

}  // namespace hanim
