module hanim.scene;

import std;

namespace hanim::scene {

namespace {

namespace linear = ::mlibs::math;
namespace world = ::mrender::scene;

SceneFailure failure(SceneError code, std::string part = {}, NodeId node = 0) {
    return {.code = code, .where = {std::move(part), node}};
}

bool finite(const linear::Vec3& vector) noexcept { return std::isfinite(vector.x) && std::isfinite(vector.y) && std::isfinite(vector.z); }
bool finite(const Placement& placement) noexcept {
    const auto& turn = placement.rotation;
    return finite(placement.translation) && finite(placement.scale) && std::isfinite(turn.x) && std::isfinite(turn.y) &&
           std::isfinite(turn.z) && std::isfinite(turn.w);
}
linear::Vec3 narrow(const Vec3& vector) noexcept {
    return {static_cast<float>(vector.x), static_cast<float>(vector.y), static_cast<float>(vector.z)};
}

// A placement within its parent's: the parent's matrix times its own, taken apart again (mlibs.math).
Placement within(const Placement& parent, const Placement& local) noexcept {
    return linear::decompose(parent.matrix() * local.matrix()).value_or(local);
}

// The channels of a part that reach the scene, and what each holds this frame.
struct Read {
    Placement                            local{};
    std::vector<std::string>             channels;
    std::optional<std::array<double, 8>> weights;
    std::optional<Vec3>                  base, emissive;
    std::optional<double>                roughness, metallic, opacity;
};

Read read(const FrameView& frame, std::size_t part, const Placement& rest) {
    Read out;
    out.local = rest;
    const auto note = [&](std::string_view name) { out.channels.emplace_back(name); };
    if (const auto moved = frame.value(part, ch::node_translation)) out.local.translation = narrow(*moved), note(ch::node_translation.id.name);
    if (const auto turned = frame.value(part, ch::node_rotation)) out.local.rotation = *turned, note(ch::node_rotation.id.name);
    if (const auto sized = frame.value(part, ch::node_scale)) out.local.scale = narrow(*sized), note(ch::node_scale.id.name);
    if ((out.weights = frame.value(part, ch::morph_weights))) note(ch::morph_weights.id.name);
    if ((out.base = frame.value(part, ch::base_colour))) note(ch::base_colour.id.name);
    if ((out.emissive = frame.value(part, ch::emissive))) note(ch::emissive.id.name);
    if ((out.roughness = frame.value(part, ch::roughness))) note(ch::roughness.id.name);
    if ((out.metallic = frame.value(part, ch::metallic))) note(ch::metallic.id.name);
    if ((out.opacity = frame.value(part, ch::opacity))) note(ch::opacity.id.name);
    return out;
}

bool material_finite(const Read& read) noexcept {
    const auto fine = [](const std::optional<Vec3>& colour) {
        return !colour || (std::isfinite(colour->x) && std::isfinite(colour->y) && std::isfinite(colour->z));
    };
    const auto number = [](const std::optional<double>& value) { return !value || std::isfinite(*value); };
    return fine(read.base) && fine(read.emissive) && number(read.roughness) && number(read.metallic) && number(read.opacity);
}

}  // namespace

std::string describe_where(const SceneWhere& where) {
    std::string out;
    if (!where.part.empty()) out += std::format("part \"{}\"", where.part);
    if (where.node != 0) out += std::format("{}node {}", out.empty() ? "" : ", ", where.node);
    return out;
}

const NodeState* Applied::source(NodeId node) const noexcept {
    const auto found = std::ranges::find(nodes, node, &NodeState::node);
    return found == nodes.end() ? nullptr : &*found;
}

void Applied::describe(NodeId node, std::string& members) const {
    const NodeState* state = source(node);
    if (!state) return;
    members += std::format(",\"part\":\"{}\",\"channels\":[", state->part);
    for (std::size_t index = 0; index < state->channels.size(); ++index)
        members += std::format("{}\"{}\"", index == 0 ? "" : ",", state->channels[index]);
    members += "]";
}

std::expected<Binding, SceneFailure> Binding::make(std::vector<NodeBinding> nodes) {
    if (nodes.empty()) return std::unexpected(failure(SceneError::no_nodes));
    for (std::size_t index = 0; index < nodes.size(); ++index)
        for (std::size_t other = 0; other < index; ++other) {
            if (nodes[other].part == nodes[index].part) return std::unexpected(failure(SceneError::duplicate_part, nodes[index].part));
            if (nodes[other].node == nodes[index].node) return std::unexpected(failure(SceneError::duplicate_node, nodes[index].part, nodes[index].node));
        }
    for (const auto& node : nodes)
        if (!finite(node.rest)) return std::unexpected(failure(SceneError::not_finite, node.part, node.node));
    Binding out;
    out.nodes_ = std::move(nodes);
    return out;
}

std::expected<Applied, SceneFailure> Binding::apply(const FrameView& frame, world::Scene& scene,
                                                    std::span<::mrender::mesh::Material> materials) const {
    // Which part of the frame each binding is, and which binding each part is (for parents).
    std::vector<std::size_t> part_of(nodes_.size());
    std::vector<std::size_t> bound(frame.parts.size(), nodes_.size());
    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        const NodeBinding& node = nodes_[index];
        const auto found = std::ranges::find_if(frame.parts, [&](const FramePart& part) { return part.info.id == node.part; });
        if (found == frame.parts.end()) return std::unexpected(failure(SceneError::unknown_part, node.part, node.node));
        if (scene.find(node.node) == nullptr) return std::unexpected(failure(SceneError::unknown_node, node.part, node.node));
        if (node.material && *node.material >= materials.size())
            return std::unexpected(failure(SceneError::material_out_of_range, node.part, node.node));
        part_of[index] = static_cast<std::size_t>(found - frame.parts.begin());
        bound[part_of[index]] = index;
    }
    Applied out;
    out.nodes.resize(nodes_.size());
    std::vector<Read> reads;
    reads.reserve(nodes_.size());
    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        reads.push_back(read(frame, part_of[index], nodes_[index].rest));
        if (!finite(reads.back().local)) return std::unexpected(failure(SceneError::not_finite, nodes_[index].part, nodes_[index].node));
        if (!material_finite(reads.back())) return std::unexpected(failure(SceneError::not_finite, nodes_[index].part, nodes_[index].node));
    }
    // World placements: a bound ancestor's first (the nearest one up the frame's parents), memoised.
    std::vector<std::optional<Placement>> placed(nodes_.size());
    const auto world_of = [&](std::size_t index, const auto& self) -> Placement {
        if (placed[index]) return *placed[index];
        Placement result = reads[index].local;
        std::uint32_t above = frame.parts[part_of[index]].info.parent;
        for (std::size_t steps = 0; above < frame.parts.size() && steps < frame.parts.size(); ++steps, above = frame.parts[above].info.parent)
            if (bound[above] < nodes_.size()) {
                result = within(self(bound[above], self), result);
                break;
            }
        placed[index] = result;
        return result;
    };
    for (std::size_t index = 0; index < nodes_.size(); ++index)
        if (!finite(world_of(index, world_of))) return std::unexpected(failure(SceneError::not_finite, nodes_[index].part, nodes_[index].node));
    // Everything holds: write.
    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        const NodeBinding& node = nodes_[index];
        Read& one = reads[index];
        NodeState& state = out.nodes[index];
        state.node = node.node, state.part = node.part, state.local = one.local, state.world = *placed[index];
        state.material = node.material, state.weights = one.weights, state.channels = std::move(one.channels);
        if (!scene.move(node.node, state.world.matrix()))
            return std::unexpected(failure(SceneError::not_finite, node.part, node.node));
        if (!node.material) continue;
        auto& material = materials[*node.material];
        if (one.base) material.base = narrow(*one.base);
        if (one.emissive) material.emissive = narrow(*one.emissive);
        if (one.roughness) material.roughness = static_cast<float>(*one.roughness);
        if (one.metallic) material.metallic = static_cast<float>(*one.metallic);
        if (one.opacity) material.opacity = static_cast<float>(*one.opacity);
    }
    return out;
}

world::View view_of(const CameraPose& pose, float aspect, float nearest, float farthest) noexcept {
    return {.view = pose.view(), .projection = linear::perspective(static_cast<float>(pose.field_of_view), aspect, nearest, farthest)};
}

}  // namespace hanim::scene
