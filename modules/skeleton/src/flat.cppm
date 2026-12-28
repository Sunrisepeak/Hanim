// hanim.skeleton:flat — two-dimensional skeletons (HA7; the plan's §4.4): bones, slots and their attachments, skins,
// weighted meshes, constraints (IK of one, two and many bones, transform, path), and clips that animate them — the
// same channels, keys, eases and sampling as the rest of hanim, in the plane. It reads no vendor's file format.
//
//     auto rig = flat::Rig::make({.bones = {{"root"}, {"arm", 0, 40, {0, 0}}, {"hand", 1, 30, {40, 0}}},
//                                 .slots = {{"sleeve", 1}}, .skins = {skin}, .ik = {{"reach", {1, 2}, 3, 1.0f, +1}}});
//     flat::Pose pose(*rig);
//     clip.sample(*rig, 0.4, pose);            // the setup pose with the clip's tracks at 0.4 s, constraints applied
//     for (const flat::Draw& item : flat::drawn(*rig, pose, 0))  // meshes bent by the bones' weights, in draw order
//         list.draw_mesh(images[item.path], item.positions, item.uvs, item.triangles);     // mrender.display
//
// A mask (`Mask`, the plan's HX7) hides what the slots after its own draw outside its outline (inside, inverted), up to
// and including the slot it names: `drawn` gives it in the draw order, and the item it ends on says so; a renderer
// lays it as a track matte (mrender.display's `push_matte`, the outline, `matte_content`, the items, `pop_matte`).
//
// Conventions: x right, y up, an angle is degrees turning counter-clockwise; a bone's local place is relative to its
// parent, its world matrix is [a b; c d] and a place (x, y), a point (px, py) of its own space is at
// (a px + b py + x, c px + d py + y). A mesh vertex is a list of influences — each a bone, a place in that bone's
// own space and a weight; the weights add to 1 — and its world place is their sum: linear blend skinning, the
// picture bent by the bones. A pose and what it draws are a pure function of the rig, the clip and the time: the
// same bits for the same arguments (double arithmetic through mlibs.math's deterministic sine, cosine, arctangent
// and arccosine, in a fixed order).
export module hanim.skeleton:flat;

import std;
import mlibs.math;
import hanim.core;

export namespace hanim::skeleton::flat {

using mlibs::math::Vec2;

struct Error {
    std::string text;
};

// What a bone takes of its parent's world matrix.
enum class Inherit : std::uint8_t {
    normal,                      // all of it
    only_translation,            // its place only: not the turn, the size or the mirroring
    no_rotation_or_reflection,   // the size (never mirrored), not the turn
    no_scale,                    // the turn and the mirroring, not the size
    no_scale_or_reflection,      // the turn only
};

struct Bone {
    std::string   name;
    std::int32_t  parent = -1;   // an earlier bone, or -1: a root
    float         length = 0;    // along its x axis
    Vec2          position;      // in its parent's space
    float         rotation = 0;  // degrees
    Vec2          scale{1, 1};
    Vec2          shear;         // degrees, x and y
    Inherit       inherit = Inherit::normal;
};

enum class Blend : std::uint8_t { normal, additive, multiply, screen };
struct Colour {
    float r = 1, g = 1, b = 1, a = 1;
    friend constexpr bool operator==(const Colour& one, const Colour& other) noexcept { return one.r == other.r && one.g == other.g && one.b == other.b && one.a == other.a; }
};
struct Slot {
    std::string  name;
    std::uint32_t bone = 0;
    Colour       colour;
    std::string  attachment;     // what it shows at setup (empty: nothing)
    Blend        blend = Blend::normal;
};

// A weighted vertex: where it is in each bone's own space, and how much of each.
struct Influence {
    std::uint32_t bone = 0;
    Vec2          at;
    float         weight = 1;
};
struct Vertex {
    std::vector<Influence> influences;
};
// A picture's pixels (uv) on a mesh of triangles; each vertex a weighted place.
struct Mesh {
    std::string                path;       // the picture the owner draws it with
    std::vector<Vec2>          uvs;        // a place of the picture, in its pixels, a vertex each
    std::vector<Vertex>        vertices;
    std::vector<std::uint16_t> triangles;  // three indices each
    Colour                     colour;
};
// A quad of a picture, placed in a bone's space: a mesh of two triangles.
struct Region {
    std::string path;
    Vec2        position;
    float       rotation = 0;
    Vec2        scale{1, 1};
    float       width = 0, height = 0;  // in the picture's pixels
    Colour      colour;
};
// A mask: what the slots drawn after its own show is cut to its outline — weighted vertices in order, bent by the
// bones as a mesh's are — or, `inverted`, to what is outside it; up to and including the slot `until` names (empty:
// to the end of the draw order). A mask met while one is open ends the open one first: masks do not nest.
struct Mask {
    std::vector<Vertex> vertices;  // three at least
    std::string         until;
    bool                inverted = false;
};
using Attachment = std::variant<Region, Mesh, Mask>;

struct Skin {
    std::string name;
    struct Entry {
        std::uint32_t slot = 0;
        std::string   name;
        Attachment    attachment;
    };
    std::vector<Entry> entries;
    [[nodiscard]] const Entry* find(std::uint32_t slot, std::string_view name) const noexcept;
};

// IK: the bones (one, or two with the second the first's child, or a chain of children) are turned so that the last one's
// tip reaches the target bone. `mix` 0 … 1 is how much of the way; `bend` +1 or −1 is the side a two-bone elbow
// takes; `stretch` and `compress` let a bone's length follow the distance.
struct Ik {
    std::string                name;
    std::vector<std::uint32_t> bones;
    std::uint32_t              target = 0;
    float                      mix = 1;
    std::int32_t               bend = 1;
    bool                       stretch = false, compress = false;
    std::int32_t               order = 0;
};
// A bone follows another's world turn, place and scale, each by its own mix, with offsets.
struct Transform {
    std::string                name;
    std::vector<std::uint32_t> bones;
    std::uint32_t              target = 0;
    float                      mix_rotate = 1, mix_x = 1, mix_y = 1, mix_scale_x = 0, mix_scale_y = 0;
    float                      offset_rotation = 0;
    Vec2                       offset;                      // a place in the target's space
    Vec2                       offset_scale;                // added to the target's world scale
    std::int32_t               order = 0;
};
// Bones laid along a path — points in the space of `bone`, joined by straight lines (a curve is flattened by the
// caller: `flatten`) — each at its distance along it, turned to the line's direction.
struct Path {
    std::string                name;
    std::vector<std::uint32_t> bones;
    std::uint32_t              bone = 0;                    // the path's own bone
    std::vector<Vec2>          points;
    float                      position = 0;                // distance along the path of the first bone, as a share of its length
    float                      spacing = 0;                 // 0: each bone's own length; else this, as a share of the path's length
    float                      mix_rotate = 1, mix_x = 1, mix_y = 1;
    float                      offset_rotation = 0;
    std::int32_t               order = 0;
};
// A cubic Bézier chain (points: p0 c1 c2 p1 c1 c2 p2 …) as the straight pieces `segments` to each curve.
[[nodiscard]] std::vector<Vec2> flatten(std::span<const Vec2> cubics, std::size_t segments = 24);

struct Definition {
    std::vector<Bone>      bones;
    std::vector<Slot>      slots;
    std::vector<Skin>      skins;           // the first is the default
    std::vector<Ik>        ik;
    std::vector<Transform> transforms;
    std::vector<Path>      paths;
};

// A checked rig: bones' parents first, every index in range, weights adding to 1, triangles of vertices that exist,
// a two-bone IK's second the first's child, a chain's each the child of the one before, a mask's outline three
// vertices at least and its `until` a slot.
class Rig {
public:
    [[nodiscard]] static std::expected<Rig, Error> make(Definition definition);
    [[nodiscard]] const Definition& definition() const noexcept { return definition_; }
    [[nodiscard]] std::optional<std::uint32_t> bone(std::string_view name) const noexcept;
    [[nodiscard]] std::optional<std::uint32_t> slot(std::string_view name) const noexcept;
    // The order the constraints apply in: (kind: 0 ik, 1 transform, 2 path; index), by `order` then kind then place.
    [[nodiscard]] std::span<const std::pair<std::uint8_t, std::uint32_t>> steps() const noexcept { return steps_; }

private:
    Definition                                          definition_;
    std::vector<std::pair<std::uint8_t, std::uint32_t>> steps_;
};

struct Affine {
    float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
    [[nodiscard]] Vec2 apply(Vec2 point) const noexcept { return {a * point.x + b * point.y + x, c * point.x + d * point.y + y}; }
    friend constexpr bool operator==(const Affine& one, const Affine& other) noexcept {
        return one.a == other.a && one.b == other.b && one.c == other.c && one.d == other.d && one.x == other.x && one.y == other.y;
    }
};

// A bone's local place at a moment: what the clip's tracks make of its setup.
struct Local {
    Vec2  position, scale{1, 1}, shear;
    float rotation = 0;
};

// A pose: every bone's local and world, each slot's attachment and colour, the deformations, the constraints' mixes.
class Pose {
public:
    explicit Pose(const Rig& rig);
    // Back to the setup pose (the constraints' mixes, the attachments, the deformations too).
    void reset(const Rig& rig);
    // The world matrices from the locals, then the constraints applied in order, on a copy of them: a pure function
    // of the locals and the constraints' mixes, however often it is asked.
    void update(const Rig& rig);

    [[nodiscard]] std::span<const Local> locals() const noexcept { return local_; }
    [[nodiscard]] std::span<Local> locals() noexcept { return local_; }
    // Every bone's place after the constraints (what the worlds are made from); `locals` are the animation's own.
    [[nodiscard]] std::span<const Local> solved() const noexcept { return solved_; }
    [[nodiscard]] std::span<const Affine> worlds() const noexcept { return world_; }
    [[nodiscard]] const std::string& attachment(std::uint32_t slot) const { return attachment_[slot]; }
    void attach(std::uint32_t slot, std::string name) { attachment_[slot] = std::move(name); }
    [[nodiscard]] Colour colour(std::uint32_t slot) const { return colour_[slot]; }
    void colour(std::uint32_t slot, Colour value) { colour_[slot] = value; }
    // Offsets added to a mesh's influences' places (a flat list, vertex after vertex, influence after influence).
    [[nodiscard]] std::span<const Vec2> deform(std::uint32_t slot) const noexcept { return deform_[slot]; }
    void deform(std::uint32_t slot, std::vector<Vec2> offsets) { deform_[slot] = std::move(offsets); }
    // The constraints' mixes and bends at this moment (what a clip's tracks set).
    [[nodiscard]] std::span<float> ik_mix() noexcept { return ik_mix_; }
    [[nodiscard]] std::span<std::int32_t> ik_bend() noexcept { return ik_bend_; }
    [[nodiscard]] std::span<const float> ik_mix() const noexcept { return ik_mix_; }
    [[nodiscard]] std::span<const std::int32_t> ik_bend() const noexcept { return ik_bend_; }
    [[nodiscard]] std::span<const std::uint32_t> draw_order() const noexcept { return draw_order_; }
    void draw_order(std::vector<std::uint32_t> order) { draw_order_ = std::move(order); }

private:
    friend struct Applier;
    std::vector<Local>         local_, solved_;
    std::vector<Affine>        world_;
    std::vector<std::string>   attachment_;
    std::vector<Colour>        colour_;
    std::vector<std::vector<Vec2>> deform_;
    std::vector<float>         ik_mix_;
    std::vector<std::int32_t>  ik_bend_;
    std::vector<std::uint32_t> draw_order_;
};

// One slot's attachment, bent: where each vertex is in the world, the picture's places and the triangles — what a
// renderer's 2D mesh command takes (mrender.display's `draw_mesh`).
// A mask's item: `positions` its outline (no uvs, no triangles), `inverted` which side shows; the items after it are
// cut by it, through the one whose `closes` counts it.
struct Draw {
    enum class Kind : std::uint8_t { picture, mask };
    std::uint32_t              slot = 0;
    Kind                       kind = Kind::picture;
    std::string                path;
    std::vector<Vec2>          positions, uvs;
    std::vector<std::uint16_t> triangles;
    Colour                     colour;   // the slot's × the attachment's
    Blend                      blend = Blend::normal;
    bool                       inverted = false;  // a mask's
    std::uint8_t               closes = 0;        // the masks that end after this item (0 or 1)
};
// Everything the pose shows, slot by slot in the pose's draw order, from skin `skin` (the default skin fills what
// it has not).
[[nodiscard]] std::vector<Draw> drawn(const Rig& rig, const Pose& pose, std::size_t skin = 0);
// A mesh's vertices in the world under `pose`, with the slot's own bone for a region; `deform` adds to the places.
[[nodiscard]] std::vector<Vec2> bent(const Rig& rig, const Pose& pose, const Mesh& mesh, std::span<const Vec2> deform = {});
// The same for weighted vertices alone (a mask's outline).
[[nodiscard]] std::vector<Vec2> bent(const Pose& pose, std::span<const Vertex> vertices, std::span<const Vec2> deform = {});

// A brush of one bone's weight on weighted vertices (the plan's DS5): each vertex within `radius` of the stroke (in
// the world of the pose given, the setup pose for painting) takes `strength` × (1 − distance / radius) more of `bone`, its
// other influences scaled down to keep the sum 1 — or, `erase`, that much less of `bone`, the others scaled up. A new
// influence's place is the vertex's world place in the bone's own space, so the vertex stays where it is in that pose;
// an influence left below 1/10000 is taken out. Vertices outside the brush are unchanged.
struct Brush {
    std::uint32_t     bone = 0;
    std::vector<Vec2> stroke;  // the places it goes through, a line between two; one: a dab
    float             radius = 10;
    float             strength = 0.5f;
    bool              erase = false;
};
// The vertices painted, each once: by how near the stroke's line comes to it, so a stroke heard as many places or as
// few paints the same. Error: the stroke goes nowhere, the bone is not one of the pose's, its world does not invert, the
// radius is not above 0, or the strength is not within 0 … 1.
[[nodiscard]] std::expected<std::vector<Vertex>, Error> painted(const Pose& pose, std::span<const Vertex> vertices, const Brush& brush);

// ---- Clips ----

enum class Channel : std::uint8_t { translate, scale, shear, rotate };
struct Key {
    float time = 0;
    Vec2  value;       // rotate: x, degrees
    Ease  ease;        // from this key to the next
};
// A bone's channel: translation and shear are added to the setup, rotation added, the scale multiplied.
struct BoneTrack {
    std::uint32_t    bone = 0;
    Channel          channel = Channel::translate;
    std::vector<Key> keys;
    // Its value at a time: the first key's before it, the last one's after; of no keys, 0.
    [[nodiscard]] Vec2 at(double time) const noexcept;
};
struct AttachmentKey {
    float       time = 0;
    std::string name;  // stepped
};
struct ColourKey {
    float  time = 0;
    Colour value;
    Ease   ease;
};
struct SlotTrack {
    std::uint32_t              slot = 0;
    std::vector<AttachmentKey> attachment;
    std::vector<ColourKey>     colour;
};
struct DeformKey {
    float             time = 0;
    std::vector<Vec2> offsets;
    Ease              ease;
};
struct DeformTrack {
    std::uint32_t          slot = 0;
    std::string            attachment;
    std::vector<DeformKey> keys;
};
struct IkKey {
    float         time = 0;
    float         mix = 1;
    std::int32_t  bend = 1;
    Ease          ease;
};
struct IkTrack {
    std::uint32_t      ik = 0;
    std::vector<IkKey> keys;
};

class Clip {
public:
    std::string              name;
    float                    duration = 0;
    std::vector<BoneTrack>   bones;
    std::vector<SlotTrack>   slots;
    std::vector<DeformTrack> deforms;
    std::vector<IkTrack>     iks;
    // The pose at `time` seconds (looped over the duration when `loop`): the setup, the tracks, the world, the
    // constraints. `weight` below 1 mixes the clip's pose with what the pose held.
    void sample(const Rig& rig, double time, Pose& pose, bool loop = false) const;
};

}  // namespace hanim::skeleton::flat
