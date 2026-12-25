// Matched parts turning (HA3, D-360): a disclosure arrow drawn pointing right, then down, turns about its centre —
// every point of it stays its distance from the centre all the way — where the straight morph cuts across; a piece's
// transform turned about a point keeps its parts on circles about it; and off, nothing changes.
import std;
import hanim.core;
import mlibs.geom;
import mrender.vector;
import hanim.visual;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace mo = hanim::visual;
namespace render = mrender;
namespace geom = mlibs::geom;

namespace {

constexpr geom::Point centre{96, 96};

// The arrow's three points turned by `angle` about the centre.
render::DisplayList arrow(double angle) {
    const auto turned = [&](double x, double y) {
        const double c = std::cos(angle), s = std::sin(angle);
        return geom::Point{static_cast<float>(centre.x + c * x - s * y), static_cast<float>(centre.y + s * x + c * y)};
    };
    render::Path path;
    path.move_to(turned(-12, -24)).line_to(turned(12, 0)).line_to(turned(-12, 24));
    render::DisplayList list;
    list.begin_node(7);
    list.stroke_path(path, {.width = 6, .cap = render::LineCap::round, .join = render::LineJoin::round}, render::Paint::solid(mlibs::geom::Color::hex(0x334155)));
    list.end_node();
    return list;
}

mo::Morph morph(bool turn) {
    mo::Options options;
    options.curve.kind = mo::Curve::Kind::tween;
    options.curve.duration = 1;
    options.curve.ease = hanim::ease::linear;
    options.turn = turn;
    const mo::Resolver resolver{.keys = [](std::uint32_t id, std::string& key, std::string&) { key = std::format("arrow/{}", id); }};
    return {mo::Matter::extract(arrow(0), resolver), mo::Matter::extract(arrow(std::numbers::pi / 2), resolver), options, 0};
}

// The stroke's points at t, their distances from the centre.
std::vector<double> distances(const mo::Morph& morph, double t) {
    render::DisplayList list;
    morph.draw(t, list);
    std::vector<double> out;
    for (const auto& command : list.commands())
        if (const auto* stroke = std::get_if<render::StrokePath>(&command))
            for (const auto point : stroke->path.points) out.push_back(std::hypot(point.x - centre.x, point.y - centre.y));
    return out;
}

}  // namespace

static UTest cases{"visual turn", [] {
    "an arrow turning a quarter keeps every point its distance from the centre; going straight it cuts across"_test = [] {
        const auto turning = morph(true), straight = morph(false);
        const auto rest = distances(turning, 0);
        expect(eq(rest.size(), std::size_t{3}));
        double worst = 0, straight_least = 1e9;
        for (int step = 0; step <= 12; ++step) {
            const auto along = distances(turning, step / 12.0), cut = distances(straight, step / 12.0);
            expect(eq(along.size(), rest.size()) && eq(cut.size(), rest.size()));
            for (std::size_t index = 0; index < std::min(along.size(), rest.size()); ++index) {
                worst = std::max(worst, std::abs(along[index] - rest[index]));
                straight_least = std::min(straight_least, cut[index] / rest[index]);
            }
        }
        expect(worst < 1e-3) << "within the float the display list keeps: " << worst;
        expect(straight_least < 0.75) << straight_least;  // a quarter turn's chord: cos 45° of the way out
    };

    "a transform turned about a point keeps its parts on circles about it, its size along log-linearly"_test = [] {
        const auto about = [](double angle, double size) {
            return geom::Affine::translate(centre.x, centre.y) * geom::Affine::rotation(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))) *
                   geom::Affine::scale(static_cast<float>(size), static_cast<float>(size)) * geom::Affine::translate(-centre.x, -centre.y);
        };
        const geom::Affine from = about(0.3, 1), to = about(2.4, 2);
        const geom::Point part{140, 70};
        for (int step = 0; step <= 10; ++step) {
            const double t = step / 10.0;
            const auto at = mo::turned(from, to, t).apply(part);
            const auto expected = about(0.3 + 2.1 * t, std::pow(2.0, t)).apply(part);
            expect(std::abs(at.x - expected.x) < 2e-3 && std::abs(at.y - expected.y) < 2e-3) << t << ": " << at.x << "," << at.y << " vs " << expected.x << "," << expected.y;
        }
        // Nothing turning: the same as going straight.
        const geom::Affine moved = geom::Affine::translate(30, -12) * from;
        for (const double t : {0.25, 0.5, 0.75}) {
            const auto one = mo::turned(from, moved, t).apply(part), other = mo::mix(from, moved, t).apply(part);
            expect(std::abs(one.x - other.x) < 1e-3 && std::abs(one.y - other.y) < 1e-3) << t;
        }
    };
}};
