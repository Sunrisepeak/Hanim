// hanim.studio:character — a character in a document's world: a glTF node's file, its skeleton and clips, doing what the
// document says of it at any moment (hanim.skeleton's `Performer`), its meshes bent and what hangs on its joints
// carried. The unit the world's scene, the pictures and the design share; not exported.
module hanim.studio:character;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.document;
import hanim.skeleton;
import hanim.skeleton.gltf;
import mrender.asset;

namespace hanim::studio {

using namespace hanim::document;

class Character {
public:
    // Of a file read, held here and never changed; `base`: what its instances' ids have added in the world; `more`: the
    // other files its `clips` names, read, each with its name; `placed`: where the node stands (its goals are of the
    // world); `own`: the nodes it ever holds, each with the joints it holds them by; `where`: the node's pointer in its
    // document, for what is wrong.
    using Read = std::shared_ptr<const mrender::asset::Imported>;
    [[nodiscard]] static std::expected<Character, Problems> make(const CharacterSpec& spec, Read imported, mrender::scene::Id base,
                                                                 std::span<const std::pair<std::string, Read>> more, const mlibs::math::Mat4& placed,
                                                                 std::span<const std::pair<std::string, std::vector<std::string>>> own, const std::string& where);
    // A joint's place in the file's space at this pose, by name (nowhere: the skeleton has none).
    [[nodiscard]] std::optional<std::uint32_t> joint(std::string_view name) const noexcept { return performer_->rig().skeleton.find(name); }

    // What it looks at (its looks, in order) and then reaches for: whose places `pose` is given.
    [[nodiscard]] std::span<const CharacterSpec::Goal> goals() const noexcept { return goals_; }
    // Whether a goal is what it holds itself: its place is found on the pose (`found`), not given.
    [[nodiscard]] bool own(std::size_t goal) const noexcept { return own_[goal] != 0; }
    // Its pose at a time, the goals' places in the file's space.
    void pose(double time, std::span<const mlibs::math::Vec3> places, const skeleton::Found& found) { performer_->pose(time, places, found); }
    // Its meshes bent to the pose, for the renderer that draws from corners; a device bends by `matrices`.
    void bend() { bent_.bend(performer_->skin()); }
    // Where it has gone by a time, in the file's space (the identity where it does not go).
    [[nodiscard]] mlibs::math::Mat4 moved(double time) const noexcept;
    [[nodiscard]] bool goes() const noexcept { return performer_->way().has_value(); }
    // Joints of the other files' clips that this skeleton has not.
    [[nodiscard]] std::span<const std::string> unfitted() const noexcept { return unfitted_; }

    // The file's instances as the world has them: their ids with the node's base.
    [[nodiscard]] std::span<const mrender::scene::Instance> instances() const noexcept { return instances_; }
    [[nodiscard]] const skeleton::Performer& performer() const noexcept { return *performer_; }
    [[nodiscard]] skeleton::gltf::Bent& bent() noexcept { return bent_; }
    // A box in the file's space that holds the bent meshes at this pose.
    [[nodiscard]] mlibs::geom::Box3 bounds() const noexcept { return bent_.box(performer_->model()); }
    // The file's instances its skin bends, and those that hang on a joint, each with its place in the file's space at this pose.
    [[nodiscard]] std::span<const std::uint32_t> skinned() const noexcept { return skinned_; }
    struct Carried {
        std::uint32_t    instance = 0, joint = 0;
        mlibs::math::Mat4 from_joint;  // the instance in the joint's space
    };
    [[nodiscard]] std::span<const Carried> carried() const noexcept { return carried_; }

private:
    Read                                      file_;  // where the bent meshes find theirs at rest
    std::vector<mrender::scene::Instance>     instances_;
    std::optional<skeleton::Performer>        performer_;
    skeleton::gltf::Bent                      bent_;
    std::vector<CharacterSpec::Goal>          goals_;
    std::vector<char>                         own_;  // by goal
    std::vector<std::uint32_t>                skinned_;
    std::vector<Carried>                      carried_;
    std::vector<std::string>                  unfitted_;
};

}  // namespace hanim::studio
