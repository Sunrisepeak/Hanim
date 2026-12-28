// hanim.scene — hanim's bridge to mrender's scenes in three dimensions (design 2026-12-20 §25.3, D-353): a frame
// of an animation written onto a scene's nodes and materials, and a camera's pose as the scene's view.
//
//     const auto binding = *hanim::scene::Binding::make({{.part = "crate", .node = 17, .material = 0}});
//     const auto applied = *binding.apply(frame, world, materials);   // the nodes moved, the materials set
//     applied.source(17);   // part "crate" and the channels that placed and coloured it this frame
//
// A bound part's placement is its node channels where it has them and the binding's rest where it has not; a
// part under a bound parent is placed in its parent's placement. Everything is checked before anything is
// written: a refused frame leaves the scene and the materials as they were.
export module hanim.scene;

import std;
import mlibs.error;
export import hanim.library;
export import mrender.mesh;

export namespace hanim::scene {

using NodeId = ::mrender::scene::Id;

// Which part of the animated object drives which node of the scene.
struct NodeBinding {
    std::string                  part;          // the part's id in the object
    NodeId                       node = 0;      // the scene instance it places
    Placement                    rest{};        // where the node is where no channel writes
    std::optional<std::uint32_t> material;      // the material its material channels write, of those `apply` is given
};

enum class SceneError : std::uint8_t { no_nodes, duplicate_part, duplicate_node, unknown_part, unknown_node, material_out_of_range, not_finite };
// The codes as the error contract describes them (mlibs.error).
[[nodiscard]] constexpr mlibs::error::Description describe(SceneError error) noexcept {
    using Kind = mlibs::error::Kind;
    switch (error) {
        case SceneError::no_nodes: return {"hanim.scene.no-nodes", Kind::invalid_argument, "a binding of no nodes", "bind at least one part to a node"};
        case SceneError::duplicate_part: return {"hanim.scene.duplicate-part", Kind::invalid_argument, "a part bound to two nodes", "bind each part once; a second node is a second part"};
        case SceneError::duplicate_node: return {"hanim.scene.duplicate-node", Kind::invalid_argument, "a node bound to two parts", "bind each node once: one writer a node"};
        case SceneError::unknown_part: return {"hanim.scene.unknown-part", Kind::not_found, "a bound part the frame does not have", "bind a part of the animated object (its id), or sample the animation of the object the binding names"};
        case SceneError::unknown_node: return {"hanim.scene.unknown-node", Kind::not_found, "a bound node the scene does not have", "add the instance to the scene first, or bind the id the scene has"};
        case SceneError::material_out_of_range: return {"hanim.scene.material-out-of-range", Kind::invalid_argument, "a bound material outside the materials given", "give apply the materials the binding names, or bind a material within them"};
        case SceneError::not_finite: return {"hanim.scene.not-finite", Kind::invalid_argument, "a placement or a material that is not finite", "find the channel that wrote it (the failure's part) and give it finite values"};
    }
    return {"hanim.scene.?", Kind::internal};
}
struct SceneWhere {
    std::string part;
    NodeId      node = 0;
};
[[nodiscard]] std::string describe_where(const SceneWhere& where);
using SceneFailure = mlibs::error::Error<SceneError, SceneWhere>;

// What a frame did to one node: who, with which channels, where it put it.
struct NodeState {
    NodeId                                node = 0;
    std::string                           part;
    std::vector<std::string>              channels;  // the part's channels in this frame that reached the scene, in the frame's order
    Placement                             local{}, world{};
    std::optional<std::uint32_t>          material;
    std::optional<std::array<double, 8>>  weights;   // its morph weights, for the host to apply
};
struct Applied {
    std::vector<NodeState> nodes;  // in the binding's order
    // Which part and channels placed and coloured `node` (a pixel's instance): none for a node not bound.
    [[nodiscard]] const NodeState* source(NodeId node) const noexcept;
    // The same as members of a JSON object, appended (`,"part":"crate","channels":["node.rotation"]`): what a
    // picture layer's `describe` adds to `frame.at`'s answer.
    void describe(NodeId node, std::string& members) const;
};

class Binding {
public:
    [[nodiscard]] static std::expected<Binding, SceneFailure> make(std::vector<NodeBinding> nodes);
    // The frame's placements onto the scene's nodes (Scene::move) and its material channels into `materials`.
    [[nodiscard]] std::expected<Applied, SceneFailure> apply(const FrameView& frame, ::mrender::scene::Scene& scene,
                                                             std::span<::mrender::mesh::Material> materials = {}) const;
    [[nodiscard]] std::span<const NodeBinding> nodes() const noexcept { return nodes_; }

private:
    std::vector<NodeBinding> nodes_;
};

// A camera's pose as a scene's view: its view matrix and a perspective of its field of view (depth 0 … 1).
[[nodiscard]] ::mrender::scene::View view_of(const CameraPose& pose, float aspect, float nearest, float farthest) noexcept;

}  // namespace hanim::scene
