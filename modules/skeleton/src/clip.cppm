// hanim.skeleton:clip — a skeleton (joints, their parents, the rest pose), clips whose channels are each joint's
// translation, rotation and scale, sampled at any time as a pure function of it and compressed by ACL within an error
// said and measured, root motion as a channel, and poses blended.
export module hanim.skeleton:clip;

import std;
import mlibs.math;

export namespace hanim::skeleton {

using mlibs::math::Mat4;
using mlibs::math::Quat;
using mlibs::math::Vec3;

struct Error {
    std::string text;
};

// A joint's place relative to its parent: scaled, then turned, then moved.
struct Transform {
    Vec3 translation{0, 0, 0};
    Quat rotation{};
    Vec3 scale{1, 1, 1};
    // Written out: GCC 16.1 crashes on a defaulted comparison here once an importer uses it (as hanim.core's Ease).
    friend constexpr bool operator==(const Transform& one, const Transform& other) noexcept {
        return one.translation == other.translation && one.rotation == other.rotation && one.scale == other.scale;
    }
};
[[nodiscard]] Mat4 matrix(const Transform& transform) noexcept;
// `inner` placed in `outer`'s space (outer × inner, for a scale that is the same each way).
[[nodiscard]] Transform compose(const Transform& outer, const Transform& inner) noexcept;

// The rotation about the way up (y) that `rotation` makes (its twist about y), of length 1; the identity where it
// has none (a half turn about a level axis).
[[nodiscard]] Quat yaw(const Quat& rotation) noexcept;

// ── the skeleton ─────────────────────────────────────────────────────────

struct JointDef {
    std::string  name;
    std::int32_t parent = -1;  // an earlier joint's index; −1: a root
    Transform    rest;
};

class Skeleton {
public:
    // Refused: a parent that is not an earlier joint, two joints of one name, a rest that is not a number.
    // `inverse_binds`: the skin's, one a joint; none: the inverse of each joint at rest in the model.
    [[nodiscard]] static std::expected<Skeleton, Error> make(std::vector<JointDef> joints, std::vector<Mat4> inverse_binds = {}, Mat4 base = {});

    [[nodiscard]] std::size_t size() const noexcept { return names_.size(); }
    [[nodiscard]] std::span<const std::string> names() const noexcept { return names_; }
    [[nodiscard]] std::span<const std::int32_t> parents() const noexcept { return parents_; }
    [[nodiscard]] std::span<const Transform> rest() const noexcept { return rest_; }
    [[nodiscard]] std::span<const Mat4> inverse_binds() const noexcept { return inverse_binds_; }
    // Where the roots' parent space is in the model (a node above the skeleton in a file, as it is at rest).
    [[nodiscard]] const Mat4& base() const noexcept { return base_; }
    [[nodiscard]] std::optional<std::uint32_t> find(std::string_view name) const noexcept;
    // The joints under `joint`, with it: one weight a joint, `weight` there and 0 elsewhere.
    [[nodiscard]] std::vector<float> mask(std::uint32_t joint, float weight = 1.0f) const;

private:
    std::vector<std::string>  names_;
    std::vector<std::int32_t> parents_;
    std::vector<Transform>    rest_;
    std::vector<Mat4>         inverse_binds_;
    Mat4                      base_;
};

// A pose: each joint relative to its parent, in the skeleton's order.
using Pose = std::vector<Transform>;

// Each joint in the model's space: its parent's, then its own (the base above the roots).
void model(const Skeleton& skeleton, std::span<const Transform> pose, std::span<Mat4> out) noexcept;
// What skins a mesh: each joint in the model's space times its inverse bind — what a vertex at rest is moved by.
void skin(const Skeleton& skeleton, std::span<const Mat4> model_space, std::span<Mat4> out) noexcept;

// ── channels and clips ──────────────────────────────────────────────────

enum class Interpolation : std::uint8_t { linear, step, cubic };

// A channel: values at rising times. Before the first time, the first value; after the last, the last. `cubic`:
// three values a key, the tangent in, the value, the tangent out (glTF's cubic spline, per second). A rotation is
// mixed along the shorter arc and made of length 1 (a normalised mix: the path of a spherical one at a speed not
// quite even; keys are close enough that the difference is below what a clip is compressed to — the glTF reading
// adds keys where they are not).
template <typename Value>
struct Keys {
    std::vector<float> times;
    std::vector<Value> values;
    Interpolation      interpolation = Interpolation::linear;
    [[nodiscard]] bool empty() const noexcept { return times.empty(); }
};
[[nodiscard]] Vec3 sample(const Keys<Vec3>& keys, float time) noexcept;
[[nodiscard]] Quat sample(const Keys<Quat>& keys, float time) noexcept;

// A joint's three channels; an empty one is the joint's rest.
struct JointChannels {
    Keys<Vec3> translation;
    Keys<Quat> rotation;
    Keys<Vec3> scale;
};

// What a clip's root moves by between two of its times, taken out of its pose and given as a channel: across the
// ground (x, z) and about the way up, in the space of the character as it was at the first.
struct RootMotion {
    std::uint32_t joint = 0;  // the joint that carries it (a root)
};
struct Motion {
    Vec3 moved{0, 0, 0};
    Quat turned{};
    // This, then `after` (each in the space the one before left the character in).
    [[nodiscard]] Motion then(const Motion& after) const noexcept;
};

// A named moment of a clip (a foot down, a hit), and the clip's tags: what a stage that chooses poses reads.
struct Marker {
    std::string name;
    float       time = 0;
};

// Within what a compressed clip is played back: ACL's measure — the distance between where points `shell` from
// each joint (on its three axes) are in the model's space, raw and compressed.
struct Compression {
    float precision = 0.0001f;  // metres: 0.1 mm
    float shell = 0.03f;        // metres: 3 cm, a finger's joint to its tip
    // Samples a second the raw channels are read at; 0: the clip's own (`Clip::key_rate`, else its keys' finest
    // spacing; at most 240), so a clip baked at a rate is read where its keys are and nothing is lost between them.
    float rate = 0;
};

// A clip compressed by ACL: its bytes, played back at any time.
class Compressed {
public:
    [[nodiscard]] std::size_t bytes() const noexcept { return size_; }
    [[nodiscard]] float duration() const noexcept { return duration_; }
    // ACL's own measure of the error, at its samples, against the channels as read at `Compression::rate`.
    [[nodiscard]] float error() const noexcept { return error_; }
    [[nodiscard]] const Compression& settings() const noexcept { return settings_; }
    // Every joint at `time` (clamped to the clip): the same bits for the same time, on every platform.
    void sample(float time, std::span<Transform> out) const noexcept;
    // The bytes' fingerprint.
    [[nodiscard]] std::uint64_t hash() const noexcept;

private:
    friend struct Compressing;
    std::shared_ptr<const std::byte> data_;  // ACL's compressed tracks, aligned to 16 bytes
    std::size_t                      size_ = 0, joints_ = 0;
    float                            duration_ = 0, error_ = 0;
    Compression                      settings_;
};

struct Clip {
    std::string                name;
    float                      duration = 0;
    std::vector<JointChannels> joints;  // one a joint of its skeleton
    float                      key_rate = 0;  // keys a second its source was made at (0: not known)
    std::optional<RootMotion>  root_motion;
    std::vector<Marker>        markers;
    std::vector<std::string>   tags;
    std::optional<Compressed>  compressed;  // played from when there

    // Compressed by ACL (`compressed` set); refused: a clip that does not fit the skeleton, or ACL's reason.
    std::expected<void, Error> compress(const Skeleton& skeleton, Compression settings = {});
    // Raw bytes: what the channels hold.
    [[nodiscard]] std::size_t bytes() const noexcept;
};

// Every joint of `clip` at `time` (clamped to it), from its compressed bytes when it has them: a pure function of
// the time. With root motion, its root is in place (what it moves by is `motion`).
void sample(const Clip& clip, const Skeleton& skeleton, float time, std::span<Transform> out) noexcept;
// The same from the channels themselves, compressed or not.
void sample_raw(const Clip& clip, const Skeleton& skeleton, float time, std::span<Transform> out) noexcept;
// What the root moves by from `from` to `to` (a later time; past the end, round again from the start: `laps`
// times through the end between them). None moved for a clip without root motion.
[[nodiscard]] Motion motion(const Clip& clip, const Skeleton& skeleton, float from, float to, std::uint32_t laps = 0) noexcept;

// How far the compressed clip is from its channels where it matters: the largest distance between points `shell`
// from each joint, raw and compressed, at `per_second` times a second — between ACL's samples too.
struct Fidelity {
    float         worst = 0;  // metres
    std::uint32_t joint = 0;
    float         time = 0;
};
[[nodiscard]] Fidelity measure(const Clip& clip, const Skeleton& skeleton, float per_second = 120) noexcept;

// A clip of another skeleton as one of `to`'s, joint by joint by name: what each joint of the other does, the joint of
// that name does. A joint of `to` the other has not stays at rest; joints of the other that `to` has not are named in
// `unmatched` (each once).
[[nodiscard]] Clip fitted(const Clip& clip, const Skeleton& from, const Skeleton& to, std::vector<std::string>& unmatched);

// ── blending ─────────────────────────────────────────────────────────────

// `from` toward `to` by `weight`, each joint.
void blend(std::span<const Transform> from, std::span<const Transform> to, float weight, std::span<Transform> out) noexcept;
// … by a weight a joint (`Skeleton::mask`).
void blend(std::span<const Transform> from, std::span<const Transform> to, std::span<const float> weights, std::span<Transform> out) noexcept;
// What takes `reference` to `pose`, each joint (to be added to another pose).
void difference(std::span<const Transform> pose, std::span<const Transform> reference, std::span<Transform> out) noexcept;
// `base` with `added` added by a weight a joint (`weight` × `weights`, or `weight` where none are given).
void add(std::span<const Transform> base, std::span<const Transform> added, float weight, std::span<const float> weights, std::span<Transform> out) noexcept;

// ── a rig, a player, a stage ─────────────────────────────────────────────

// A skeleton and its clips, shared by every character that plays them.
struct Rig {
    Skeleton          skeleton;
    std::vector<Clip> clips;
    [[nodiscard]] std::optional<std::uint32_t> clip(std::string_view name) const noexcept;
};

// A state's bytes, written and read back.
struct Image {
    std::vector<std::uint8_t> bytes;
    template <typename Value>
        requires std::is_trivially_copyable_v<Value>
    void put(const Value& value) {
        const auto* at = reinterpret_cast<const std::uint8_t*>(&value);
        bytes.insert(bytes.end(), at, at + sizeof(Value));
    }
};
struct Reading {
    std::span<const std::uint8_t> bytes;
    std::size_t                   at = 0;
    template <typename Value>
        requires std::is_trivially_copyable_v<Value>
    [[nodiscard]] bool take(Value& value) {
        if (bytes.size() - at < sizeof(Value)) return false;
        std::memcpy(&value, bytes.data() + at, sizeof(Value));
        at += sizeof(Value);
        return true;
    }
};

}  // namespace hanim::skeleton
