// hanim.studio:placing — where each node that does not only stand where its track has it is at every moment: held at a
// node or a joint, sent to a point, on a way through points. A function of the time, but for where a step let it go,
// which is found once.
module hanim.studio:placing;

import std;
import hanim;
import hanim.document;

namespace hanim::studio {

// A node's place — a joint's of its character — in the world, at the moment in hand.
using FrameOf = std::function<::mlibs::math::Mat4(const std::string& node, const std::string& joint)>;

// Where a point that follows a node is, the node (or joint) being at `world`: `plus` from there in the world's axes, or
// `turned` with it.
[[nodiscard]] Vec3 from_node(const hanim::document::WorldPoint& point, const ::mlibs::math::Mat4& world);

struct Mover {
    struct Step {
        double start = 0, duration = 0;
        Ease ease;
        std::vector<std::pair<double, hanim::document::WorldPoint>> keys;  // the goals, each at its time from the start
        bool through = false;       // a way through its keys, not straight to one
        std::optional<Vec3> left;   // where it was let go: of a step whose first goal is a place
        [[nodiscard]] bool let_go() const { return duration > 0 && keys.front().second.node.empty(); }
    };
    std::string node;
    std::size_t index = 0;              // the node's, among the world's
    hanim::document::WorldPoint first;  // where it begins
    std::vector<Step> steps;            // in the order they begin

    // Its place at a time. A step that lets it go and has not been told from where is not yet taken.
    [[nodiscard]] Vec3 at(double time, const FrameOf& frame_of) const;
    // Every point it is ever held at or goes to.
    void points(const std::function<void(const hanim::document::WorldPoint&)>& each) const;

private:
    [[nodiscard]] Vec3 after(std::size_t count, double time, const FrameOf& frame_of) const;
};

}  // namespace hanim::studio
