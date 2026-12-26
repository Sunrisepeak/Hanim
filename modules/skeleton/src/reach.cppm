// hanim.skeleton:reach — joints turned after a pose is made, so that a limb's end is where it is asked to be: a limb
// bent at one joint (an arm, a leg) by the law of cosines, a chain of any length by FABRIK (Aristidou and Lasenby
// 2011), and joints turned together so the last of them looks at a place. Each works on a pose as it is — what a clip,
// a mix and layers made — in the model's space, and says how far off it ended: nothing is remembered from one pose to
// the next, so a pose sought is corrected as the same pose played.
//
//     const float off = reach(skeleton, pose, {.root = thigh, .middle = shin, .end = foot}, step);   // metres
//     const float left = look(skeleton, pose, {.joints = {neck, head}}, face);                       // radians
export module hanim.skeleton:reach;

import std;
import mlibs.math;
import :clip;

export namespace hanim::skeleton {

// A limb that bends at one joint: where it begins, where it bends, its end — each below the one before it (joints
// between them are kept as they are).
struct Limb {
    std::uint32_t root = 0, middle = 0, end = 0;
    Vec3          pole{0, 0, 1};  // which way the middle goes, in the model's space, where the limb is straight and says no side itself
};

// The end put at `target` (in the model's space), as far of the way as `weight` says; the middle bends on the side it
// is bent to. The end is turned as `turned` says (in the model), or as it was there: a foot stays level. Out of reach,
// the limb is straight toward it. How far the end is from where it was put, in metres.
float reach(const Skeleton& skeleton, std::span<Transform> pose, const Limb& limb, Vec3 target, float weight = 1, std::optional<Quat> turned = {});

// Joints one below another, the last of them the end: at most `most` of them.
struct Chain {
    static constexpr std::size_t most = 32;
    std::vector<std::uint32_t> joints;
    float                      within = 1e-4f;  // metres it stops at
    std::uint32_t              rounds = 64;     // … or after so many
};
// The same for a chain: each joint keeps its distance from the next, and the end is turned as it was in the model.
float reach(const Skeleton& skeleton, std::span<Transform> pose, const Chain& chain, Vec3 target, float weight = 1);

// Joints turned together so that the last of them looks at a place: a spine, a neck and a head share the turn evenly.
struct Look {
    std::vector<std::uint32_t> joints;           // one below another
    Vec3                       facing{0, 0, 1};  // which way the last one looks, in its own space
    float                      most = 1.2f;      // radians the look may turn from where the pose has it
};
// Turned toward `target` (in the model's space) as far of the way as `weight` says; how many radians are left past `most`.
float look(const Skeleton& skeleton, std::span<Transform> pose, const Look& look, Vec3 target, float weight = 1);

// The fingers of a hand (`hand`'s children's chains: thumb, index, middle, ring, pinky by their names, else in order),
// each curled from open (at rest, 0) to a fist (1): the joints and their rotations, the way their palm faces found from
// the hand at rest. Refused: a hand with no fingers.
struct Posed {
    std::uint32_t joint = 0;
    Quat          rotation{};
};
[[nodiscard]] std::expected<std::vector<Posed>, Error> curled(const Skeleton& skeleton, std::uint32_t hand, const std::array<float, 5>& curls);

}  // namespace hanim::skeleton
