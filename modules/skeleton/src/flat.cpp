module hanim.skeleton;

import std;
import mlibs.math;
import hanim.core;

namespace hanim::skeleton::flat {

namespace {

namespace det = mlibs::math::det;

constexpr double pi = 3.14159265358979323846, to_radians = pi / 180.0, to_degrees = 180.0 / pi;

double sine(double degrees) noexcept { return det::sin(degrees * to_radians); }
double cosine(double degrees) noexcept { return det::cos(degrees * to_radians); }
double angle_of(double y, double x) noexcept { return det::atan2(y, x) * to_degrees; }
double wrapped(double degrees) noexcept {
    degrees = std::fmod(degrees, 360.0);
    if (degrees > 180) degrees -= 360;
    if (degrees < -180) degrees += 360;
    return degrees;
}
double size_of(double x, double y) noexcept { return std::sqrt(x * x + y * y); }

// The world matrix of a bone from its local place and its parent's (none: a root).
Affine world_of(const Local& local, Inherit inherit, const Affine* parent) noexcept {
    const double rotation = local.rotation, rotation_y = rotation + 90 + local.shear.y;
    const double la = cosine(rotation + local.shear.x) * local.scale.x, lb = cosine(rotation_y) * local.scale.y;
    const double lc = sine(rotation + local.shear.x) * local.scale.x, ld = sine(rotation_y) * local.scale.y;
    Affine out;
    if (!parent) {
        out = {static_cast<float>(la), static_cast<float>(lb), static_cast<float>(lc), static_cast<float>(ld), local.position.x, local.position.y};
        return out;
    }
    const double pa = parent->a, pb = parent->b, pc = parent->c, pd = parent->d;
    out.x = static_cast<float>(pa * local.position.x + pb * local.position.y + parent->x);
    out.y = static_cast<float>(pc * local.position.x + pd * local.position.y + parent->y);
    double ma = pa, mb = pb, mc = pc, md = pd;  // what the child takes of the parent
    switch (inherit) {
        case Inherit::normal: break;
        case Inherit::only_translation: ma = 1, mb = 0, mc = 0, md = 1; break;
        case Inherit::no_rotation_or_reflection: {
            ma = size_of(pa, pc), mb = 0, mc = 0, md = size_of(pb, pd);
            break;
        }
        case Inherit::no_scale: {
            const double sx = size_of(pa, pc), sy = size_of(pb, pd);
            ma = sx > 1e-9 ? pa / sx : 1, mc = sx > 1e-9 ? pc / sx : 0, mb = sy > 1e-9 ? pb / sy : 0, md = sy > 1e-9 ? pd / sy : 1;
            break;
        }
        case Inherit::no_scale_or_reflection: {
            const double turn = angle_of(pc, pa);
            ma = cosine(turn), mb = -sine(turn), mc = sine(turn), md = cosine(turn);
            break;
        }
    }
    out.a = static_cast<float>(ma * la + mb * lc), out.b = static_cast<float>(ma * lb + mb * ld);
    out.c = static_cast<float>(mc * la + md * lc), out.d = static_cast<float>(mc * lb + md * ld);
    return out;
}

[[nodiscard]] double determinant(const Affine& m) noexcept { return static_cast<double>(m.a) * m.d - static_cast<double>(m.b) * m.c; }

}  // namespace

// ---- Skin, the rig ----

const Skin::Entry* Skin::find(std::uint32_t slot, std::string_view name) const noexcept {
    for (const Entry& entry : entries)
        if (entry.slot == slot && entry.name == name) return &entry;
    return nullptr;
}

std::vector<Vec2> flatten(std::span<const Vec2> cubics, std::size_t segments) {
    std::vector<Vec2> out;
    if (cubics.size() < 4) return out;
    segments = std::max<std::size_t>(segments, 1);
    out.push_back(cubics[0]);
    for (std::size_t at = 0; at + 3 < cubics.size(); at += 3)
        for (std::size_t step = 1; step <= segments; ++step) {
            const double t = static_cast<double>(step) / static_cast<double>(segments), u = 1 - t;
            const double b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
            out.push_back({static_cast<float>(b0 * cubics[at].x + b1 * cubics[at + 1].x + b2 * cubics[at + 2].x + b3 * cubics[at + 3].x),
                           static_cast<float>(b0 * cubics[at].y + b1 * cubics[at + 1].y + b2 * cubics[at + 2].y + b3 * cubics[at + 3].y)});
        }
    return out;
}

std::optional<std::uint32_t> Rig::bone(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < definition_.bones.size(); ++index)
        if (definition_.bones[index].name == name) return static_cast<std::uint32_t>(index);
    return std::nullopt;
}
std::optional<std::uint32_t> Rig::slot(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < definition_.slots.size(); ++index)
        if (definition_.slots[index].name == name) return static_cast<std::uint32_t>(index);
    return std::nullopt;
}

std::expected<Rig, Error> Rig::make(Definition definition) {
    const auto fail = [](std::string text) { return std::unexpected(Error{std::move(text)}); };
    const std::size_t bones = definition.bones.size();
    for (std::size_t index = 0; index < bones; ++index) {
        const Bone& bone = definition.bones[index];
        if (bone.parent >= static_cast<std::int32_t>(index) || bone.parent < -1) return fail(std::format("bones[{}] `{}`: the parent is an earlier bone (parents first), not {}", index, bone.name, bone.parent));
        for (std::size_t earlier = 0; earlier < index; ++earlier)
            if (definition.bones[earlier].name == bone.name) return fail(std::format("bones[{}]: the name `{}` is the name of bones[{}]", index, bone.name, earlier));
        if (!(bone.scale.x != 0) || !(bone.scale.y != 0)) return fail(std::format("bones[{}] `{}`: a scale of 0", index, bone.name));
    }
    for (std::size_t index = 0; index < definition.slots.size(); ++index)
        if (definition.slots[index].bone >= bones) return fail(std::format("slots[{}] `{}`: bone {} is not there", index, definition.slots[index].name, definition.slots[index].bone));
    for (std::size_t which = 0; which < definition.skins.size(); ++which)
        for (const Skin::Entry& entry : definition.skins[which].entries) {
            const std::string where = std::format("skins[{}] `{}`, slot {}, `{}`", which, definition.skins[which].name, entry.slot, entry.name);
            if (entry.slot >= definition.slots.size()) return fail(std::format("{}: the slot is not there", where));
            const auto weighted = [&](std::span<const Vertex> vertices) -> std::optional<Error> {
                for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
                    double total = 0;
                    if (vertices[vertex].influences.empty()) return Error{std::format("{}: vertex {} has no influence", where, vertex)};
                    for (const Influence& influence : vertices[vertex].influences) {
                        if (influence.bone >= bones) return Error{std::format("{}: vertex {} names bone {}, of {}", where, vertex, influence.bone, bones)};
                        total += influence.weight;
                    }
                    if (std::abs(total - 1.0) > 1e-3) return Error{std::format("{}: the weights of vertex {} add to {}, not 1", where, vertex, total)};
                }
                return std::nullopt;
            };
            if (const Mesh* mesh = std::get_if<Mesh>(&entry.attachment)) {
                if (mesh->uvs.size() != mesh->vertices.size()) return fail(std::format("{}: {} uvs for {} vertices", where, mesh->uvs.size(), mesh->vertices.size()));
                if (mesh->triangles.size() % 3 != 0) return fail(std::format("{}: the triangles are three indices each", where));
                for (const std::uint16_t index : mesh->triangles)
                    if (index >= mesh->vertices.size()) return fail(std::format("{}: a triangle names vertex {}, of {}", where, index, mesh->vertices.size()));
                if (auto problem = weighted(mesh->vertices)) return std::unexpected(*problem);
            } else if (const Mask* mask = std::get_if<Mask>(&entry.attachment)) {
                if (mask->vertices.size() < 3) return fail(std::format("{}: a mask's outline has three vertices at least, not {}", where, mask->vertices.size()));
                if (auto problem = weighted(mask->vertices)) return std::unexpected(*problem);
                if (!mask->until.empty() && std::ranges::none_of(definition.slots, [&](const Slot& slot) { return slot.name == mask->until; }))
                    return fail(std::format("{}: the mask ends at `{}`, which is no slot", where, mask->until));
            }
        }
    const auto all_bones = [&](const std::vector<std::uint32_t>& list, std::string_view what, std::size_t index) -> std::optional<Error> {
        if (list.empty()) return Error{std::format("{}[{}]: no bones", what, index)};
        for (const std::uint32_t bone : list)
            if (bone >= bones) return Error{std::format("{}[{}]: bone {} is not there", what, index, bone)};
        return std::nullopt;
    };
    Rig rig;
    for (std::size_t index = 0; index < definition.ik.size(); ++index) {
        const Ik& ik = definition.ik[index];
        if (auto problem = all_bones(ik.bones, "ik", index)) return std::unexpected(*problem);
        if (ik.target >= bones) return fail(std::format("ik[{}] `{}`: the target bone {} is not there", index, ik.name, ik.target));
        for (std::size_t at = 1; at < ik.bones.size(); ++at)
            if (definition.bones[ik.bones[at]].parent != static_cast<std::int32_t>(ik.bones[at - 1])) return fail(std::format("ik[{}] `{}`: bone {} is not the child of bone {}: a chain is bones each the child of the one before", index, ik.name, ik.bones[at], ik.bones[at - 1]));
        if (std::ranges::contains(ik.bones, ik.target)) return fail(std::format("ik[{}] `{}`: the target is one of its own bones", index, ik.name));
        rig.steps_.push_back({0, static_cast<std::uint32_t>(index)});
    }
    for (std::size_t index = 0; index < definition.transforms.size(); ++index) {
        const Transform& one = definition.transforms[index];
        if (auto problem = all_bones(one.bones, "transforms", index)) return std::unexpected(*problem);
        if (one.target >= bones) return fail(std::format("transforms[{}] `{}`: the target bone {} is not there", index, one.name, one.target));
        rig.steps_.push_back({1, static_cast<std::uint32_t>(index)});
    }
    for (std::size_t index = 0; index < definition.paths.size(); ++index) {
        const Path& one = definition.paths[index];
        if (auto problem = all_bones(one.bones, "paths", index)) return std::unexpected(*problem);
        if (one.bone >= bones) return fail(std::format("paths[{}] `{}`: the path's bone {} is not there", index, one.name, one.bone));
        if (one.points.size() < 2) return fail(std::format("paths[{}] `{}`: a path has two points at least", index, one.name));
        rig.steps_.push_back({2, static_cast<std::uint32_t>(index)});
    }
    const auto order_of = [&](const std::pair<std::uint8_t, std::uint32_t>& step) {
        return step.first == 0 ? definition.ik[step.second].order : step.first == 1 ? definition.transforms[step.second].order : definition.paths[step.second].order;
    };
    std::ranges::stable_sort(rig.steps_, [&](const auto& one, const auto& other) { return order_of(one) < order_of(other); });
    rig.definition_ = std::move(definition);
    return rig;
}

// ---- The pose ----

Pose::Pose(const Rig& rig) { reset(rig); }

void Pose::reset(const Rig& rig) {
    const Definition& definition = rig.definition();
    local_.resize(definition.bones.size());
    for (std::size_t index = 0; index < local_.size(); ++index) {
        const Bone& bone = definition.bones[index];
        local_[index] = {bone.position, bone.scale, bone.shear, bone.rotation};
    }
    world_.assign(definition.bones.size(), Affine{});
    attachment_.resize(definition.slots.size());
    colour_.resize(definition.slots.size());
    deform_.assign(definition.slots.size(), {});
    draw_order_.resize(definition.slots.size());
    for (std::size_t index = 0; index < definition.slots.size(); ++index) {
        attachment_[index] = definition.slots[index].attachment;
        colour_[index] = definition.slots[index].colour;
        draw_order_[index] = static_cast<std::uint32_t>(index);
    }
    ik_mix_.resize(definition.ik.size());
    ik_bend_.resize(definition.ik.size());
    for (std::size_t index = 0; index < definition.ik.size(); ++index) ik_mix_[index] = definition.ik[index].mix, ik_bend_[index] = definition.ik[index].bend;
    update(rig);
}

struct Applier {
    const Rig&  rig;
    Pose&       pose;
    const std::vector<Bone>& bones;

    Applier(const Rig& r, Pose& p) : rig(r), pose(p), bones(r.definition().bones) {}

    // The worlds of bone `first` and every bone after it (parents come first: children are after them).
    void from(std::size_t first) {
        for (std::size_t index = first; index < bones.size(); ++index) {
            const std::int32_t parent = bones[index].parent;
            pose.world_[index] = world_of(pose.solved_[index], bones[index].inherit, parent >= 0 ? &pose.world_[static_cast<std::size_t>(parent)] : nullptr);
        }
    }
    [[nodiscard]] Vec2 origin(std::size_t bone) const noexcept { return {pose.world_[bone].x, pose.world_[bone].y}; }
    [[nodiscard]] double length_of(std::size_t bone) const noexcept {
        const Affine& m = pose.world_[bone];
        return bones[bone].length * size_of(m.a, m.c);
    }
    [[nodiscard]] Vec2 tip_of(std::size_t bone) const noexcept {
        const Affine& m = pose.world_[bone];
        const double size = size_of(m.a, m.c);
        const double length = bones[bone].length;
        return {static_cast<float>(m.x + (size > 0 ? m.a * length : 0.0)), static_cast<float>(m.y + (size > 0 ? m.c * length : 0.0))};
    }
    // +1, or −1 where the bone's frame is mirrored (a turn of the world is then the opposite turn of the local).
    [[nodiscard]] double handedness(std::size_t bone) const noexcept {
        const std::int32_t parent = bones[bone].parent;
        if (parent < 0) return 1;
        const Inherit how = bones[bone].inherit;
        if (how == Inherit::only_translation || how == Inherit::no_scale_or_reflection || how == Inherit::no_rotation_or_reflection) return 1;
        return determinant(pose.world_[static_cast<std::size_t>(parent)]) < 0 ? -1.0 : 1.0;
    }
    // Turns `bone` about its origin, by `mix` of the way, so that the direction to `current` becomes the direction to `wanted`.
    void aim(std::size_t bone, Vec2 current, Vec2 wanted, double mix) {
        const Vec2 at = origin(bone);
        const double from = angle_of(current.y - at.y, current.x - at.x), to = angle_of(wanted.y - at.y, wanted.x - at.x);
        pose.solved_[bone].rotation += static_cast<float>(wrapped(to - from) * mix * handedness(bone));
        from_bone(bone);
    }
    void from_bone(std::size_t bone) { from(bone); }

    void ik(const Ik& one, float mix, std::int32_t bend) {
        if (mix == 0) return;
        const std::size_t count = one.bones.size();
        const Vec2 target = origin(one.target);
        if (count == 1) {
            const std::size_t bone = one.bones[0];
            const Vec2 at = origin(bone), tip = tip_of(bone);
            if (bones[bone].length <= 0) {
                aim(bone, {at.x + pose.world_[bone].a, at.y + pose.world_[bone].c}, target, mix);
            } else {
                aim(bone, tip, target, mix);
            }
            const double reach = length_of(bone), distance = size_of(target.x - at.x, target.y - at.y);
            if (((one.compress && distance < reach) || (one.stretch && distance > reach)) && reach > 1e-4) {
                pose.solved_[bone].scale.x *= static_cast<float>((distance / reach - 1) * mix + 1);
                from(bone);
            }
            return;
        }
        if (count == 2) {
            const std::size_t first = one.bones[0], second = one.bones[1];
            Vec2 root = origin(first), elbow = origin(second);
            double upper = size_of(elbow.x - root.x, elbow.y - root.y), lower = length_of(second);
            const double distance = size_of(target.x - root.x, target.y - root.y);
            if (distance < 1e-6 || upper < 1e-6) return;
            if (one.stretch && distance > upper + lower && upper + lower > 1e-6) {
                const double factor = (distance / (upper + lower) - 1) * mix + 1, wanted_total = (upper + lower) * factor;
                pose.solved_[first].scale.x *= static_cast<float>(factor);  // the second inherits it, as a child does
                from(first);
                root = origin(first), elbow = origin(second);
                upper = size_of(elbow.x - root.x, elbow.y - root.y), lower = length_of(second);
                // A second that does not inherit its parent's size is still short: its own size makes up the rest.
                if (lower > 1e-6 && upper + lower < wanted_total - 1e-6) {
                    pose.solved_[second].scale.x *= static_cast<float>((wanted_total - upper) / lower);
                    from(second);
                    lower = length_of(second);
                }
            }
            const double cosine_at_root = std::clamp((distance * distance + upper * upper - lower * lower) / (2 * distance * upper), -1.0, 1.0);
            const double alpha = det::acos(cosine_at_root) * to_degrees;
            const double direction = angle_of(target.y - root.y, target.x - root.x) + (bend < 0 ? -alpha : alpha);
            const Vec2 wanted{static_cast<float>(root.x + cosine(direction) * upper), static_cast<float>(root.y + sine(direction) * upper)};
            aim(first, elbow, wanted, mix);
            aim(second, tip_of(second), target, mix);
            return;
        }
        // A chain (FABRIK): joints back from the target, then forward from the root, until the tip is there.
        std::vector<Vec2> joint(count + 1);
        std::vector<double> link(count);
        for (std::size_t at = 0; at < count; ++at) joint[at] = origin(one.bones[at]);
        joint[count] = tip_of(one.bones[count - 1]);
        double total = 0;
        for (std::size_t at = 0; at < count; ++at) total += link[at] = size_of(joint[at + 1].x - joint[at].x, joint[at + 1].y - joint[at].y);
        const Vec2 root = joint[0];
        const auto toward = [](Vec2 from, Vec2 to, double length) -> Vec2 {
            const double dx = to.x - from.x, dy = to.y - from.y, size = size_of(dx, dy);
            return size > 0 ? Vec2{static_cast<float>(from.x + dx / size * length), static_cast<float>(from.y + dy / size * length)} : Vec2{from.x + static_cast<float>(length), from.y};
        };
        const double wanted_reach = size_of(target.x - root.x, target.y - root.y);
        if (wanted_reach >= total) {
            for (std::size_t at = 0; at < count; ++at) joint[at + 1] = toward(joint[at], target, link[at]);
        } else {
            // A chain lying along the line to the target folds back along that line and never leaves it: bend it a little,
            // alternately to either side, so that the passes can find its way (what FABRIK needs from a straight start).
            const double dx = target.x - root.x, dy = target.y - root.y, size = std::max(size_of(dx, dy), 1e-9);
            const Vec2 side{static_cast<float>(-dy / size), static_cast<float>(dx / size)};
            double most = 0;
            for (std::size_t at = 1; at < count; ++at) most = std::max(most, std::abs(static_cast<double>(joint[at].x - root.x) * side.x + static_cast<double>(joint[at].y - root.y) * side.y));
            if (most < 1e-4 * std::max(total, 1.0))
                for (std::size_t at = 1; at < count; ++at) {
                    const float bent = static_cast<float>((at % 2 ? 1 : -1) * 0.1 * link[at - 1]);
                    joint[at] = {joint[at].x + side.x * bent, joint[at].y + side.y * bent};
                }
            for (int pass = 0; pass < 256 && size_of(joint[count].x - target.x, joint[count].y - target.y) > 1e-6 * std::max(total, 1.0); ++pass) {
                joint[count] = target;
                for (std::size_t at = count; at-- > 0;) joint[at] = toward(joint[at + 1], joint[at], link[at]);
                joint[0] = root;
                for (std::size_t at = 0; at < count; ++at) joint[at + 1] = toward(joint[at], joint[at + 1], link[at]);
            }
        }
        for (std::size_t at = 0; at < count; ++at) {
            const std::size_t bone = one.bones[at];
            aim(bone, at + 1 < count ? origin(one.bones[at + 1]) : tip_of(bone), joint[at + 1], mix);
        }
    }

    // The local place that puts bone `bone`'s origin at the world place `world`.
    [[nodiscard]] Vec2 local_place(std::size_t bone, Vec2 world) const noexcept {
        const std::int32_t parent = bones[bone].parent;
        if (parent < 0) return world;
        const Affine& p = pose.world_[static_cast<std::size_t>(parent)];
        const double det_p = determinant(p);
        if (std::abs(det_p) < 1e-12) return pose.solved_[bone].position;
        const double dx = world.x - p.x, dy = world.y - p.y;
        return {static_cast<float>((dx * p.d - dy * p.b) / det_p), static_cast<float>((dy * p.a - dx * p.c) / det_p)};
    }

    void transform(const Transform& one) {
        for (const std::uint32_t bone : one.bones) {
            const Affine& t = pose.world_[one.target];
            if (one.mix_rotate != 0) {
                const double wanted = angle_of(t.c, t.a) + one.offset_rotation;
                const Affine& w = pose.world_[bone];
                pose.solved_[bone].rotation += static_cast<float>(wrapped(wanted - angle_of(w.c, w.a)) * one.mix_rotate * handedness(bone));
                from(bone);
            }
            if (one.mix_x != 0 || one.mix_y != 0) {
                const Vec2 wanted = t.apply(one.offset);
                const Vec2 at = origin(bone);
                const Vec2 next{static_cast<float>(at.x + (wanted.x - at.x) * one.mix_x), static_cast<float>(at.y + (wanted.y - at.y) * one.mix_y)};
                pose.solved_[bone].position = local_place(bone, next);
                from(bone);
            }
            if (one.mix_scale_x != 0 || one.mix_scale_y != 0) {
                const Affine& w = pose.world_[bone];
                const double have_x = size_of(w.a, w.c), have_y = size_of(w.b, w.d);
                const double want_x = size_of(t.a, t.c) + one.offset_scale.x, want_y = size_of(t.b, t.d) + one.offset_scale.y;
                if (have_x > 1e-9) pose.solved_[bone].scale.x *= static_cast<float>(1 + (want_x / have_x - 1) * one.mix_scale_x);
                if (have_y > 1e-9) pose.solved_[bone].scale.y *= static_cast<float>(1 + (want_y / have_y - 1) * one.mix_scale_y);
                from(bone);
            }
        }
    }

    void path(const Path& one) {
        const std::size_t count = one.points.size();
        std::vector<Vec2> points(count);
        std::vector<double> reach(count, 0.0);
        for (std::size_t at = 0; at < count; ++at) {
            points[at] = pose.world_[one.bone].apply(one.points[at]);
            if (at > 0) reach[at] = reach[at - 1] + size_of(points[at].x - points[at - 1].x, points[at].y - points[at - 1].y);
        }
        const double total = reach.back();
        if (!(total > 1e-9)) return;
        // The place and direction at a distance along the path.
        const auto at_distance = [&](double distance, double& angle) -> Vec2 {
            distance = std::clamp(distance, 0.0, total);
            std::size_t piece = 1;
            while (piece + 1 < count && reach[piece] < distance) ++piece;
            const double span = reach[piece] - reach[piece - 1];
            const double share = span > 1e-12 ? (distance - reach[piece - 1]) / span : 0.0;
            const Vec2 a = points[piece - 1], b = points[piece];
            angle = angle_of(b.y - a.y, b.x - a.x);
            return {static_cast<float>(a.x + (b.x - a.x) * share), static_cast<float>(a.y + (b.y - a.y) * share)};
        };
        double distance = one.position * total;
        for (std::size_t index = 0; index < one.bones.size(); ++index) {
            const std::size_t bone = one.bones[index];
            double direction = 0;
            const Vec2 place = at_distance(distance, direction);
            if (one.mix_x != 0 || one.mix_y != 0) {
                const Vec2 at = origin(bone);
                pose.solved_[bone].position = local_place(bone, {static_cast<float>(at.x + (place.x - at.x) * one.mix_x), static_cast<float>(at.y + (place.y - at.y) * one.mix_y)});
                from(bone);
            }
            if (one.mix_rotate != 0) {
                const Affine& w = pose.world_[bone];
                pose.solved_[bone].rotation += static_cast<float>(wrapped(direction + one.offset_rotation - angle_of(w.c, w.a)) * one.mix_rotate * handedness(bone));
                from(bone);
            }
            distance += one.spacing > 0 ? one.spacing * total : length_of(bone);
        }
    }
};

void Pose::update(const Rig& rig) {
    solved_ = local_;  // the constraints work on a copy: the animation's own places are not moved by them
    Applier applier(rig, *this);
    applier.from(0);
    const Definition& definition = rig.definition();
    for (const auto& [kind, index] : rig.steps()) {
        if (kind == 0) applier.ik(definition.ik[index], ik_mix_[index], ik_bend_[index]);
        else if (kind == 1) applier.transform(definition.transforms[index]);
        else applier.path(definition.paths[index]);
    }
}

// ---- What the pose shows ----

std::vector<Vec2> bent(const Rig& rig, const Pose& pose, const Mesh& mesh, std::span<const Vec2> deform) {
    (void)rig;
    return bent(pose, mesh.vertices, deform);
}

std::vector<Vec2> bent(const Pose& pose, std::span<const Vertex> vertices, std::span<const Vec2> deform) {
    std::vector<Vec2> out;
    out.reserve(vertices.size());
    std::size_t counter = 0;
    for (const Vertex& vertex : vertices) {
        double x = 0, y = 0;
        for (const Influence& influence : vertex.influences) {
            Vec2 at = influence.at;
            if (counter < deform.size()) at = {at.x + deform[counter].x, at.y + deform[counter].y};
            ++counter;
            const Vec2 world = pose.worlds()[influence.bone].apply(at);
            x += static_cast<double>(world.x) * influence.weight;
            y += static_cast<double>(world.y) * influence.weight;
        }
        out.push_back({static_cast<float>(x), static_cast<float>(y)});
    }
    return out;
}

namespace {

// How far a place is from a stroke: the nearest of its lines (one place: from it).
double distance_to(std::span<const Vec2> stroke, Vec2 place) noexcept {
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t index = 0; index < std::max<std::size_t>(1, stroke.size() - 1); ++index) {
        const Vec2 from = stroke[index], to = stroke[std::min(index + 1, stroke.size() - 1)];
        const double x = static_cast<double>(to.x) - from.x, y = static_cast<double>(to.y) - from.y, squared = x * x + y * y;
        const double dx = static_cast<double>(place.x) - from.x, dy = static_cast<double>(place.y) - from.y;
        const double along = squared > 0 ? std::clamp((dx * x + dy * y) / squared, 0.0, 1.0) : 0.0;
        const double away_x = dx - along * x, away_y = dy - along * y;
        nearest = std::min(nearest, std::sqrt(away_x * away_x + away_y * away_y));
    }
    return nearest;
}

}  // namespace

std::expected<std::vector<Vertex>, Error> painted(const Pose& pose, std::span<const Vertex> vertices, const Brush& brush) {
    if (brush.bone >= pose.worlds().size()) return std::unexpected(Error{.text = std::format("the brush's bone {} is not one of the rig's {}", brush.bone, pose.worlds().size())});
    if (brush.stroke.empty()) return std::unexpected(Error{.text = "a brush's stroke goes through one place at least"});
    if (!(brush.radius > 0)) return std::unexpected(Error{.text = "a brush's radius is above 0"});
    if (!(brush.strength >= 0 && brush.strength <= 1)) return std::unexpected(Error{.text = "a brush's strength is within 0 … 1"});
    // The bone's world inverted: where a world place is in its own space.
    const Affine& world = pose.worlds()[brush.bone];
    const double determinant = static_cast<double>(world.a) * world.d - static_cast<double>(world.b) * world.c;
    if (std::abs(determinant) < 1e-12) return std::unexpected(Error{.text = "the brush's bone has no inverse in this pose (a scale of 0)"});
    const auto local = [&](Vec2 point) {
        const double x = point.x - world.x, y = point.y - world.y;
        return Vec2{static_cast<float>((world.d * x - world.b * y) / determinant), static_cast<float>((-world.c * x + world.a * y) / determinant)};
    };
    const std::vector<Vec2> places = bent(pose, vertices);
    std::vector<Vertex> out(vertices.begin(), vertices.end());
    for (std::size_t index = 0; index < out.size(); ++index) {
        const double distance = distance_to(brush.stroke, places[index]);
        if (distance >= brush.radius) continue;
        const double amount = static_cast<double>(brush.strength) * (1 - distance / brush.radius);
        std::vector<Influence>& influences = out[index].influences;
        auto own = std::ranges::find(influences, brush.bone, &Influence::bone);
        const double now = own == influences.end() ? 0 : own->weight;
        const double others = 1 - now;
        // The bone's new weight; the others share what is left in the proportions they had.
        const double wanted = brush.erase ? now * (1 - amount) : now + (1 - now) * amount;
        if (brush.erase && others <= 1e-9) continue;  // nothing else to take its weight: left as it is
        const double scale = others > 1e-9 ? (1 - wanted) / others : 0;
        for (Influence& influence : influences)
            if (influence.bone != brush.bone) influence.weight = static_cast<float>(influence.weight * scale);
        if (own == influences.end()) {
            influences.push_back({.bone = brush.bone, .at = local(places[index]), .weight = static_cast<float>(wanted)});
        } else {
            own->weight = static_cast<float>(wanted);
        }
        std::erase_if(influences, [](const Influence& influence) { return influence.weight < 1e-4f; });
        double sum = 0;
        for (const Influence& influence : influences) sum += influence.weight;
        if (sum > 0)
            for (Influence& influence : influences) influence.weight = static_cast<float>(influence.weight / sum);
    }
    return out;
}

std::vector<Draw> drawn(const Rig& rig, const Pose& pose, std::size_t skin) {
    const Definition& definition = rig.definition();
    std::vector<Draw> out;
    // The open mask: the slot it ends at (none: the end of the draw order).
    bool masking = false;
    std::optional<std::uint32_t> until;
    const auto close = [&] {
        if (!masking) return;
        ++out.back().closes;  // the mask's own item at least is there
        masking = false;
    };
    for (const std::uint32_t slot : pose.draw_order()) {
        const std::string& name = pose.attachment(slot);
        const Skin::Entry* entry = nullptr;
        if (!name.empty() && skin < definition.skins.size()) entry = definition.skins[skin].find(slot, name);
        if (!name.empty() && !entry && !definition.skins.empty()) entry = definition.skins.front().find(slot, name);
        const bool ends_here = masking && until == slot;
        if (!entry) {
            if (ends_here) close();
            continue;
        }
        const Slot& owner = definition.slots[slot];
        Draw item;
        item.slot = slot;
        item.blend = owner.blend;
        const Colour slot_colour = pose.colour(slot);
        const auto mixed = [&](Colour one) { return Colour{slot_colour.r * one.r, slot_colour.g * one.g, slot_colour.b * one.b, slot_colour.a * one.a}; };
        if (const Mask* mask = std::get_if<Mask>(&entry->attachment)) {
            close();  // masks do not nest
            item.kind = Draw::Kind::mask;
            item.positions = bent(pose, mask->vertices, pose.deform(slot));
            item.inverted = mask->inverted;
            item.colour = slot_colour;
            out.push_back(std::move(item));
            masking = true;
            until = mask->until.empty() ? std::nullopt : rig.slot(mask->until);
            if (until == slot) close();
            continue;
        }
        if (const Mesh* mesh = std::get_if<Mesh>(&entry->attachment)) {
            item.path = mesh->path;
            item.positions = bent(rig, pose, *mesh, pose.deform(slot));
            item.uvs = mesh->uvs;
            item.triangles = mesh->triangles;
            item.colour = mixed(mesh->colour);
        } else {
            const Region& region = std::get<Region>(entry->attachment);
            item.path = region.path;
            const double half_width = region.width * region.scale.x * 0.5, half_height = region.height * region.scale.y * 0.5;
            const double turn_c = cosine(region.rotation), turn_s = sine(region.rotation);
            // The picture's top row is the region's +y: uv (0, 0) is the top left.
            const std::array<Vec2, 4> corners{Vec2{static_cast<float>(-half_width), static_cast<float>(half_height)}, Vec2{static_cast<float>(half_width), static_cast<float>(half_height)},
                                              Vec2{static_cast<float>(half_width), static_cast<float>(-half_height)}, Vec2{static_cast<float>(-half_width), static_cast<float>(-half_height)}};
            for (const Vec2& corner : corners) {
                const Vec2 in_bone{static_cast<float>(corner.x * turn_c - corner.y * turn_s + region.position.x), static_cast<float>(corner.x * turn_s + corner.y * turn_c + region.position.y)};
                item.positions.push_back(pose.worlds()[owner.bone].apply(in_bone));
            }
            item.uvs = {{0, 0}, {region.width, 0}, {region.width, region.height}, {0, region.height}};
            item.triangles = {0, 1, 2, 0, 2, 3};
            item.colour = mixed(region.colour);
        }
        out.push_back(std::move(item));
        if (ends_here) close();
    }
    close();
    return out;
}

// ---- Clips ----

namespace {

// The place of `time` in sorted keys: the key before it, and how far to the next (eased).
template <class Key>
struct Between {
    const Key* from = nullptr;
    const Key* to = nullptr;
    double     share = 0;
};
template <class Key>
Between<Key> between(const std::vector<Key>& keys, double time) {
    Between<Key> out;
    if (keys.empty()) return out;
    if (time <= keys.front().time) return {&keys.front(), &keys.front(), 0};
    if (time >= keys.back().time) return {&keys.back(), &keys.back(), 0};
    std::size_t next = 1;
    while (next < keys.size() && keys[next].time <= time) ++next;
    const Key& a = keys[next - 1];
    const Key& b = keys[next];
    const double span = static_cast<double>(b.time) - a.time;
    return {&a, &b, span > 0 ? (time - a.time) / span : 0.0};
}

[[nodiscard]] float mix_of(float a, float b, double share) { return static_cast<float>(a + (static_cast<double>(b) - a) * share); }

}  // namespace

Vec2 BoneTrack::at(double time) const noexcept {
    if (keys.empty()) return {};
    const auto place = between(keys, time);
    const double eased = place.share > 0 ? place.from->ease(place.share) : 0.0;
    return {mix_of(place.from->value.x, place.to->value.x, eased), mix_of(place.from->value.y, place.to->value.y, eased)};
}

void Clip::sample(const Rig& rig, double time, Pose& pose, bool loop) const {
    pose.reset(rig);
    double at = time;
    if (duration > 0) at = loop ? std::fmod(std::fmod(time, duration) + duration, duration) : std::clamp(time, 0.0, static_cast<double>(duration));
    const Definition& definition = rig.definition();
    for (const BoneTrack& track : bones) {
        if (track.bone >= definition.bones.size() || track.keys.empty()) continue;
        const Vec2 value = track.at(at);
        Local& local = pose.locals()[track.bone];
        const Bone& setup = definition.bones[track.bone];
        switch (track.channel) {
            case Channel::translate: local.position = {setup.position.x + value.x, setup.position.y + value.y}; break;
            case Channel::scale: local.scale = {setup.scale.x * value.x, setup.scale.y * value.y}; break;
            case Channel::shear: local.shear = {setup.shear.x + value.x, setup.shear.y + value.y}; break;
            case Channel::rotate: local.rotation = setup.rotation + value.x; break;
        }
    }
    for (const SlotTrack& track : slots) {
        if (track.slot >= definition.slots.size()) continue;
        for (const AttachmentKey& key : track.attachment)
            if (key.time <= at) pose.attach(track.slot, key.name);
        if (!track.colour.empty()) {
            const auto place = between(track.colour, at);
            const double eased = place.share > 0 ? place.from->ease(place.share) : 0.0;
            pose.colour(track.slot, {mix_of(place.from->value.r, place.to->value.r, eased), mix_of(place.from->value.g, place.to->value.g, eased),
                                     mix_of(place.from->value.b, place.to->value.b, eased), mix_of(place.from->value.a, place.to->value.a, eased)});
        }
    }
    for (const DeformTrack& track : deforms) {
        if (track.slot >= definition.slots.size() || track.keys.empty() || pose.attachment(track.slot) != track.attachment) continue;
        const auto place = between(track.keys, at);
        const double eased = place.share > 0 ? place.from->ease(place.share) : 0.0;
        std::vector<Vec2> offsets(place.from->offsets.size());
        for (std::size_t index = 0; index < offsets.size(); ++index) {
            const Vec2 to = index < place.to->offsets.size() ? place.to->offsets[index] : place.from->offsets[index];
            offsets[index] = {mix_of(place.from->offsets[index].x, to.x, eased), mix_of(place.from->offsets[index].y, to.y, eased)};
        }
        pose.deform(track.slot, std::move(offsets));
    }
    for (const IkTrack& track : iks) {
        if (track.ik >= definition.ik.size() || track.keys.empty()) continue;
        const auto place = between(track.keys, at);
        const double eased = place.share > 0 ? place.from->ease(place.share) : 0.0;
        pose.ik_mix()[track.ik] = mix_of(place.from->mix, place.to->mix, eased);
        pose.ik_bend()[track.ik] = place.from->bend;
    }
    pose.update(rig);
}

}  // namespace hanim::skeleton::flat
