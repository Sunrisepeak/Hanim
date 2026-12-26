// hanim.core:trim — a path drawn on: the part of a path between two fractions of its length (After Effects' Trim
// Paths, Lottie's `tm`, SVG's stroke-dashoffset reveal), as exact curves.
//
// `start` and `end` are fractions of the length and `offset` slides the window along it (a whole 1 is a full turn); a
// closed contour's window carries across the point where the contour begins and is one open contour there, an open
// one's is two. The pieces are pieces of the curves themselves — a Bézier cut where the length says, by de Casteljau —
// not a polyline; lengths come from Gauss–Legendre quadrature of the speed, in double precision and a fixed order, so
// the same trim is the same bits everywhere and any time can be asked first. A trim is a function of its three numbers,
// which animate as any lanes do (`Motion<std::array<double, 3>>`: interrupted, the velocity carries on).
export module hanim.core:trim;

import std;
import :value;
import :shape;

export namespace hanim {

// A contour as a trim returns it: owned, since its curves are new ones.
struct PathContour {
    Vec2                      start{};
    std::vector<ShapeSegment> segments;
    bool                      closed = false;
    [[nodiscard]] ShapeContour view() const noexcept { return {start, segments, closed}; }
};

struct Trim {
    double start = 0;   // where the visible part begins, a fraction of the length
    double end = 1;     // and ends; given the other way round it is the same part
    double offset = 0;  // slid along the path by this many lengths (negative: the other way)
    // Several contours: each trimmed by its own length (simultaneously), or all as one path in order, one length.
    enum class Contours : std::uint8_t { each, chained };
    Contours contours = Contours::each;
    [[nodiscard]] bool whole() const noexcept { return std::abs(end - start) >= 1.0; }
    [[nodiscard]] static Trim from_lanes(const std::array<double, 3>& lanes, Contours how = Contours::each) noexcept {
        return {lanes[0], lanes[1], lanes[2], how};
    }
    [[nodiscard]] std::array<double, 3> lanes() const noexcept { return {start, end, offset}; }
};

// The arc length of a contour (a closed one counts its closing line).
[[nodiscard]] double arc_length(const ShapeContour& contour) noexcept;

// The visible part of `contours` under `trim`: open contours, except where the window is the whole of a closed one
// (that one is returned closed, as it was). Nothing visible, or a spec that is not finite: no contours.
[[nodiscard]] std::vector<PathContour> trim_contours(std::span<const ShapeContour> contours, const Trim& trim);

}  // namespace hanim
