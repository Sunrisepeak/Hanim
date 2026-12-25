// hanim.skeleton:standing — a character's feet on the ground it stands on: a foot that a clip has down stays where it
// came down while the character goes on over it, each foot is as high as the ground under it and lies along it, and the
// hips come down so that both reach. When a foot is down is the clip's own: found from how high its ankle is
// (`planted`), and mixed as the clips are. What is found is put into the pose by `reach`, after the mix and the layers.
//
//     auto standing = Standing::make(*rig, {{thigh_l, shin_l, foot_l}, {thigh_r, shin_r, foot_r}}, hips,
//                                    [&](const geom::Ray& down, float farthest) { return yard.under(down, farthest); });
//     hero.player.stand(std::make_shared<const Standing>(*standing));
export module hanim.skeleton:standing;

import std;
import mlibs.math;
import mlibs.geom;
import :clip;
import :reach;

export namespace hanim::skeleton {

// When a foot is down in a clip, and how high its ankle is then.
struct Planted {
    struct Span {
        float from = 0, to = 0;  // seconds of the clip
    };
    std::vector<Span> spans;
    float             sole = 0;  // the lowest the ankle goes, in the model
    [[nodiscard]] bool at(float time) const noexcept {
        return std::ranges::any_of(spans, [&](const Span& span) { return time >= span.from && time <= span.to; });
    }
};
// The times the ankle is within `low` metres of the lowest it goes over the clip.
[[nodiscard]] Planted planted(const Clip& clip, const Skeleton& skeleton, std::uint32_t ankle, float low = 0.02f);

// The ground a ray looking down meets first, no further than `farthest`: where, and which way is up there (of length
// 1). Asked from every thread that steps characters: a function of the ray alone while they step.
struct Ground {
    Vec3 at;
    Vec3 up{0, 1, 0};
};
using Underfoot = std::function<std::optional<Ground>(const mlibs::geom::Ray& down, float farthest)>;

// What standing needs to know of a rig, shared by its characters.
struct Standing {
    static constexpr std::size_t most = 4;  // feet
    struct Foot {
        Limb                 leg;      // its end: the ankle
        std::vector<Planted> planted;  // a clip of the rig after another
        float                sole = 0;  // the lowest of theirs
    };
    std::vector<Foot> feet;
    std::uint32_t     hips = 0;  // the joint that comes down: above every leg
    Underfoot         ground;    // none, or nothing met: level, where the character stands
    float             climb = 0.5f;   // metres above and below the character's own place the ground is looked for
    float             settle = 0.2f;  // seconds a foot let go takes back to the pose's, and one in the air to rise over an edge ahead of it
    float             sink = 0.4f;    // seconds the hips take to a new height
    float             slip = 0.3f;    // metres the pose may take a foot from where it is held; further, it is let go

    // Refused: no foot or more than `most`, joints that are not a leg under the hips, a rig without such a joint.
    [[nodiscard]] static std::expected<Standing, Error> make(const Rig& rig, std::vector<Limb> legs, std::uint32_t hips, Underfoot ground = {}, float low = 0.02f);
};

// How a character's feet stand: which are held and where, how far each still is from the pose's, how high the hips
// stand. Part of its state.
class Stance {
public:
    struct Step {
        enum class Hold : std::uint8_t { free, held, let_go } hold = Hold::free;  // let_go: too far from the pose's while it was down
        Vec3 at;              // the ankle's place in the world while it is held
        Vec3 shown;           // … where it was put last
        Vec3 up{0, 1, 0};     // the ground's there
        float clear = 0;      // how far off the ground, metres
        Vec3 moved, moving;   // how far from the pose's place, and how fast that changes
        Vec3 free;            // the pose's place in the world, last
        float ground = 0, climbing = 0;  // how high the ground under it is taken to be, and how fast that changes
    };
    // On by `seconds`: `down`, a foot after another, how much of what plays has it down.
    void step(const Standing& standing, const Skeleton& skeleton, const Motion& placed, std::span<const Transform> pose, std::span<const float> down, float seconds);
    // The hips and the legs put where the last step has them.
    void apply(const Standing& standing, const Skeleton& skeleton, const Motion& placed, std::span<Transform> pose) const;
    [[nodiscard]] const std::array<Step, Standing::most>& steps() const noexcept { return steps_; }
    // The height in the world the hips stand over: the lowest foot's ground, gone over to as it changes.
    [[nodiscard]] float floor() const noexcept { return floor_; }

    void save(Image& image, std::size_t feet) const;
    [[nodiscard]] bool restore(Reading& reading, std::size_t feet);

private:
    std::array<Step, Standing::most> steps_{};
    float                            floor_ = 0, sinking_ = 0;
    bool                             begun_ = false;
};

}  // namespace hanim::skeleton
