module hanim.studio;

import std;
import :placing;

namespace hanim::studio {

using hanim::document::WorldPoint;
namespace linear = ::mlibs::math;

Vec3 from_node(const WorldPoint& point, const linear::Mat4& world) {
    Vec3 plus = point.plus;
    if (point.turned)
        if (const auto parts = linear::decompose(world)) {
            const linear::Vec3 turned = linear::rotate(parts->rotation, {static_cast<float>(plus.x), static_cast<float>(plus.y), static_cast<float>(plus.z)});
            plus = {turned.x, turned.y, turned.z};
        }
    return {world.at(3, 0) + plus.x, world.at(3, 1) + plus.y, world.at(3, 2) + plus.z};
}

Vec3 Mover::at(double time, const FrameOf& frame_of) const {
    std::size_t count = 0;
    while (count < steps.size() && steps[count].start <= time && (!steps[count].let_go() || steps[count].left)) ++count;
    return after(count, time, frame_of);
}

void Mover::points(const std::function<void(const WorldPoint&)>& each) const {
    each(first);
    for (const Step& step : steps)
        for (const auto& [time, point] : step.keys) each(point);
}

Vec3 Mover::after(std::size_t count, double time, const FrameOf& frame_of) const {
    const auto where = [&](const WorldPoint& point) { return point.node.empty() ? point.plus : from_node(point, frame_of(point.node, point.joint)); };
    if (count == 0) return where(first);
    const Step& step = steps[count - 1];
    const double local = time - step.start;
    if (local >= step.duration) return where(step.keys.back().second);
    // From where it was let go; else from wherever what it was after is now.
    const Vec3 from = step.left ? *step.left : after(count - 1, time, frame_of);
    if (!step.through) {
        const Vec3 to = where(step.keys.front().second);
        const double part = step.ease(std::clamp(local / step.duration, 0.0, 1.0));
        return {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part, from.z + (to.z - from.z) * part};
    }
    std::vector<double> times{0};
    std::vector<Vec3> places{from};
    for (const auto& [at, point] : step.keys) times.push_back(at), places.push_back(where(point));
    std::vector<double> lane(places.size());
    Vec3 out{};
    for (const auto axis : {&Vec3::x, &Vec3::y, &Vec3::z}) {
        for (std::size_t index = 0; index < places.size(); ++index) lane[index] = places[index].*axis;
        out.*axis = smooth_through(times, lane, local);
    }
    return out;
}

}  // namespace hanim::studio
