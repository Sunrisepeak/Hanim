// hanim.studio:filming — the camera of a document's world at every moment: what its steps ask, one after another, each from
// where the ones before have it; nodes followed as they are then; a hand's small life over all of it. A function of the time.
module hanim.studio:filming;

import std;
import hanim;
import hanim.document;

namespace hanim::studio {

// A node's place — a joint's of its character — in the world at a moment.
using PoseOf = std::function<::mlibs::math::Mat4(const std::string& node, const std::string& joint, double time)>;

// What the camera is at a moment.
struct Shot {
    CameraPose pose;
    Vec3 look;
    std::optional<double> sharp;  // how far the lens is sharp (none: where nothing says)
    double aperture = 0;
};

class Filming {
public:
    Filming() = default;
    explicit Filming(std::shared_ptr<const hanim::document::MoveWords> first);
    // A step of the camera's that begins at `start` (seconds); added in the order they begin.
    void add(double start, const hanim::document::StepSpec& step, Ease ease);
    [[nodiscard]] Shot at(double time, const PoseOf& pose_of) const;

private:
    struct Move {
        hanim::document::StepKind kind{};
        double start = 0, duration = 1;
        Ease ease;
        std::shared_ptr<const hanim::document::MoveWords> words;
        double radius = 3, from = 0, around = 0, height = 0, distance = 1;
        bool keep_framing = false;
        // What the ones before give changes with the time (a node is followed): it is read as it is now, not as it was
        // when this one began.
        bool after_followed = false;
    };
    struct State {
        Vec3 eye{0, 1.6, 4}, look{0, 0, 0};
        double field_of_view = 0.7853981633974483, roll = 0, aperture = 0;
        std::optional<Rotation> kept;  // a dolly's: it looks as it did, not at `look`
        std::optional<Vec3> focus;
    };
    [[nodiscard]] State state(std::size_t count, double time, const PoseOf& pose_of) const;
    [[nodiscard]] Vec3 point(const hanim::document::WorldPoint& point, double time, const PoseOf& pose_of) const;
    // How a hand moves the eye and what is looked at, the first `count` of its steps taken.
    [[nodiscard]] std::array<Vec3, 2> held(std::size_t count, double time) const;

    std::shared_ptr<const hanim::document::MoveWords> first_;
    std::vector<Move> moves_, hands_;
    bool followed_ = false;
};

}  // namespace hanim::studio
