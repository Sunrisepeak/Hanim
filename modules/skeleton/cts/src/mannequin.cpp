// The biped as a file: a body of round limbs about its bones, skinned, and its clips, in one .glb.
module hanim.skeleton.cts;

import std;
import mlibs.math;

namespace hanim::skeleton::cts {

namespace {

namespace det = mlibs::math::det;

// A limb: round, from a joint toward another (or beyond it, by `end`), so wide at each end.
struct Limb_ {
    const char* joint;
    const char* toward;  // none: `end`, in the model, from the joint
    Vec3        end;
    float       wide, narrow;
};
constexpr std::array<Limb_, 21> limbs{{
    {"hips", "spine", {}, 0.12f, 0.115f},          {"spine", "chest", {}, 0.115f, 0.125f},      {"chest", "upper_chest", {}, 0.125f, 0.13f}, {"upper_chest", "neck", {}, 0.13f, 0.06f},
    {"neck", "head", {}, 0.045f, 0.045f},          {"head", nullptr, {0, 0.13f, 0.01f}, 0.075f, 0.095f}, {"head", nullptr, {0, 0.08f, 0.1f}, 0.02f, 0.02f},
    {"shoulder_l", "arm_l", {}, 0.06f, 0.055f},    {"arm_l", "forearm_l", {}, 0.05f, 0.038f},   {"forearm_l", "hand_l", {}, 0.04f, 0.028f}, {"hand_l", nullptr, {0.035f, -0.09f, 0}, 0.034f, 0.02f},
    {"shoulder_r", "arm_r", {}, 0.06f, 0.055f},    {"arm_r", "forearm_r", {}, 0.05f, 0.038f},   {"forearm_r", "hand_r", {}, 0.04f, 0.028f}, {"hand_r", nullptr, {-0.035f, -0.09f, 0}, 0.034f, 0.02f},
    {"thigh_l", "shin_l", {}, 0.078f, 0.055f},     {"shin_l", "foot_l", {}, 0.055f, 0.038f},    {"foot_l", "toe_l", {}, 0.042f, 0.034f},
    {"thigh_r", "shin_r", {}, 0.078f, 0.055f},     {"shin_r", "foot_r", {}, 0.055f, 0.038f},    {"foot_r", "toe_r", {}, 0.042f, 0.034f},
}};

struct Body {
    std::vector<float>         positions, normals;
    std::vector<std::uint8_t>  joints, weights;  // a weight of 255 is the whole
    std::vector<std::uint16_t> indices;
    Vec3                       low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
};

// The limb's rings, a round cap at each end: near its start the corners go half with the joint above, so a bend is smooth.
void add_limb(Body& body, Vec3 from, Vec3 to, float wide, float narrow, std::uint32_t joint, std::int32_t above) {
    constexpr int sides = 10, caps = 2;
    const Vec3 along = mlibs::math::normalized(to - from), aside = mlibs::math::normalized(cross(along, std::abs(along.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{0, 0, 1})), across = cross(along, aside);
    const auto first = static_cast<std::uint32_t>(body.positions.size() / 3);
    const auto ring = [&](Vec3 centre, float radius, float lean) {
        for (int side = 0; side < sides; ++side) {
            const double turn = det::two_pi * side / sides;
            const Vec3 out = aside * static_cast<float>(det::cos(turn)) + across * static_cast<float>(det::sin(turn));
            const Vec3 place = centre + out * radius, normal = mlibs::math::normalized(out * static_cast<float>(std::sqrt(std::max(0.0f, 1 - lean * lean))) + along * lean);
            const float near = above < 0 ? 0.0f : std::clamp(1 - dot(place - from, along) / (0.6f * wide), 0.0f, 1.0f) * 0.5f;
            for (const float number : {place.x, place.y, place.z}) body.positions.push_back(number);
            for (const float number : {normal.x, normal.y, normal.z}) body.normals.push_back(number);
            for (const std::uint32_t one : {joint, static_cast<std::uint32_t>(std::max(above, 0)), 0u, 0u}) body.joints.push_back(static_cast<std::uint8_t>(one));
            const auto share = static_cast<std::uint8_t>(std::lround(near * 255));
            for (const std::uint8_t one : {static_cast<std::uint8_t>(255 - share), share, std::uint8_t{0}, std::uint8_t{0}}) body.weights.push_back(one);
            body.low = {std::min(body.low.x, place.x), std::min(body.low.y, place.y), std::min(body.low.z, place.z)};
            body.high = {std::max(body.high.x, place.x), std::max(body.high.y, place.y), std::max(body.high.z, place.z)};
        }
    };
    int rings = 0;
    for (int cap = 0; cap <= caps; ++cap, ++rings) {
        const double angle = det::half_pi * (cap + 0.35) / (caps + 0.35);
        ring(from - along * (wide * static_cast<float>(det::cos(angle))), wide * static_cast<float>(det::sin(angle)), -static_cast<float>(det::cos(angle)));
    }
    for (int cap = caps; cap >= 0; --cap, ++rings) {
        const double angle = det::half_pi * (cap + 0.35) / (caps + 0.35);
        ring(to + along * (narrow * static_cast<float>(det::cos(angle))), narrow * static_cast<float>(det::sin(angle)), static_cast<float>(det::cos(angle)));
    }
    const auto triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        for (const std::uint32_t corner : {a, b, c}) body.indices.push_back(static_cast<std::uint16_t>(first + corner));
    };
    for (std::uint32_t at = 0; at + 1 < static_cast<std::uint32_t>(rings); ++at)
        for (std::uint32_t side = 0; side < sides; ++side) {
            const std::uint32_t next = (side + 1) % sides, here = at * sides, over = here + sides;
            triangle(here + side, here + next, over + next), triangle(here + side, over + next, over + side);
        }
    for (std::uint32_t side = 1; side + 1 < sides; ++side) {
        const std::uint32_t last = static_cast<std::uint32_t>(rings - 1) * sides;
        triangle(0, side + 1, side), triangle(last, last + side, last + side + 1);
    }
}

}  // namespace

std::vector<std::uint8_t> mannequin() {
    const auto rig = cts::rig(23, false);
    const Skeleton& skeleton = rig->skeleton;
    std::vector<Mat4> rest(skeleton.size());
    model(skeleton, skeleton.rest(), rest);
    const auto place = [&](std::uint32_t joint) { return Vec3{rest[joint].at(3, 0), rest[joint].at(3, 1), rest[joint].at(3, 2)}; };
    Body body;
    for (const Limb_& limb : limbs) {
        const std::uint32_t joint = *skeleton.find(limb.joint);
        const Vec3 from = place(joint), to = limb.toward ? place(*skeleton.find(limb.toward)) : from + limb.end;
        add_limb(body, from, to, limb.wide, limb.narrow, joint, skeleton.parents()[joint]);
    }
    // One buffer: each list after the one before it, on four bytes; a view and an accessor each.
    std::vector<std::uint8_t> bytes;
    std::string views, accessors;
    std::size_t count = 0;
    const auto add = [&](const auto& numbers, std::string_view component, std::string_view type, std::size_t items, std::string_view more = {}) {
        while (bytes.size() % 4) bytes.push_back(0);
        const std::size_t size = numbers.size() * sizeof(numbers[0]);
        views += std::format("{}{{\"buffer\":0,\"byteOffset\":{},\"byteLength\":{}}}", views.empty() ? "" : ",", bytes.size(), size);
        accessors += std::format("{}{{\"bufferView\":{},\"componentType\":{},\"count\":{},\"type\":\"{}\"{}}}", accessors.empty() ? "" : ",", count, component, items, type, more);
        const auto* from = reinterpret_cast<const std::uint8_t*>(numbers.data());
        bytes.insert(bytes.end(), from, from + size);
        return count++;
    };
    const std::size_t corners = body.positions.size() / 3;
    const auto positions = add(body.positions, "5126", "VEC3", corners,
                               std::format(",\"min\":[{},{},{}],\"max\":[{},{},{}]", body.low.x, body.low.y, body.low.z, body.high.x, body.high.y, body.high.z));
    const auto normals = add(body.normals, "5126", "VEC3", corners), joints = add(body.joints, "5121", "VEC4", corners), weights = add(body.weights, "5121", "VEC4", corners, ",\"normalized\":true");
    const auto indices = add(body.indices, "5123", "SCALAR", body.indices.size());
    std::vector<float> binds;
    for (const Mat4& bind : skeleton.inverse_binds())
        for (int column = 0; column < 4; ++column)
            for (int row = 0; row < 4; ++row) binds.push_back(bind.at(column, row));
    const auto inverse_binds = add(binds, "5126", "MAT4", skeleton.size());
    // The clips in place (what moves the character is its document's), 15 keys a second: a joint that moves, its channel.
    std::string animations;
    for (const std::string_view name : {"idle", "walk", "run", "wave"}) {
        const Clip& clip = rig->clips[*rig->clip(name)];
        const auto keys = static_cast<std::size_t>(std::lround(clip.duration * 15)) + 1;
        std::vector<float> times;
        std::vector<Pose> poses;
        for (std::size_t key = 0; key < keys; ++key) {
            times.push_back(key + 1 == keys ? clip.duration : static_cast<float>(key) / 15);
            sample(clip, skeleton, times.back(), poses.emplace_back(skeleton.size()));
        }
        const auto at = add(times, "5126", "SCALAR", keys, std::format(",\"min\":[0],\"max\":[{}]", clip.duration));
        std::string samplers, channels;
        std::size_t made = 0;
        const auto channel = [&](std::size_t joint, std::string_view path, std::string_view type, const std::vector<float>& values) {
            samplers += std::format("{}{{\"input\":{},\"output\":{}}}", made ? "," : "", at, add(values, "5126", type, keys));
            channels += std::format("{}{{\"sampler\":{},\"target\":{{\"node\":{},\"path\":\"{}\"}}}}", made ? "," : "", made, joint, path);
            ++made;
        };
        for (std::size_t joint = 0; joint < skeleton.size(); ++joint) {
            std::vector<float> turns, moves;
            bool turned = false, moved = false;
            for (const Pose& pose : poses) {
                const Transform& one = pose[joint];
                for (const float number : {one.rotation.x, one.rotation.y, one.rotation.z, one.rotation.w}) turns.push_back(number);
                for (const float number : {one.translation.x, one.translation.y, one.translation.z}) moves.push_back(number);
                turned |= !(one.rotation == skeleton.rest()[joint].rotation), moved |= !(one.translation == skeleton.rest()[joint].translation);
            }
            if (turned) channel(joint, "rotation", "VEC4", turns);
            if (moved) channel(joint, "translation", "VEC3", moves);
        }
        animations += std::format("{}{{\"name\":\"{}\",\"samplers\":[{}],\"channels\":[{}]}}", animations.empty() ? "" : ",", name, samplers, channels);
    }
    while (bytes.size() % 4) bytes.push_back(0);
    // The joints are nodes 0 on, by their names; then the body.
    std::string nodes, named;
    for (std::size_t joint = 0; joint < skeleton.size(); ++joint) {
        std::string children;
        for (std::size_t other = 0; other < skeleton.size(); ++other)
            if (skeleton.parents()[other] == static_cast<std::int32_t>(joint)) children += std::format("{}{}", children.empty() ? "" : ",", other);
        const Transform& own = skeleton.rest()[joint];
        nodes += std::format("{{\"name\":\"{}\",\"translation\":[{},{},{}],\"rotation\":[{},{},{},{}]{}}},", skeleton.names()[joint], own.translation.x, own.translation.y, own.translation.z, own.rotation.x,
                             own.rotation.y, own.rotation.z, own.rotation.w, children.empty() ? std::string() : std::format(",\"children\":[{}]", children));
        named += std::format("{}{}", joint ? "," : "", joint);
    }
    std::string text = std::format(
        "{{\"asset\":{{\"version\":\"2.0\",\"generator\":\"hanim.skeleton.cts mannequin\"}},\"scene\":0,\"scenes\":[{{\"nodes\":[0,{}]}}],\"nodes\":[{}{{\"name\":\"body\",\"mesh\":0,\"skin\":0}}],"
        "\"meshes\":[{{\"name\":\"body\",\"primitives\":[{{\"attributes\":{{\"POSITION\":{},\"NORMAL\":{},\"JOINTS_0\":{},\"WEIGHTS_0\":{}}},\"indices\":{},\"material\":0}}]}}],"
        "\"materials\":[{{\"name\":\"clay\",\"pbrMetallicRoughness\":{{\"baseColorFactor\":[0.72,0.45,0.31,1],\"metallicFactor\":0,\"roughnessFactor\":0.65}}}}],"
        "\"skins\":[{{\"joints\":[{}],\"inverseBindMatrices\":{},\"skeleton\":0}}],\"animations\":[{}],\"accessors\":[{}],\"bufferViews\":[{}],\"buffers\":[{{\"byteLength\":{}}}]}}",
        skeleton.size(), nodes, positions, normals, joints, weights, indices, named, inverse_binds, animations, accessors, views, bytes.size());
    while (text.size() % 4) text += ' ';
    // A .glb: its header, the text, the buffer.
    std::vector<std::uint8_t> out;
    const auto word = [&](std::uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
    };
    word(0x46546c67), word(2), word(static_cast<std::uint32_t>(12 + 8 + text.size() + 8 + bytes.size()));
    word(static_cast<std::uint32_t>(text.size())), word(0x4e4f534a);
    out.insert(out.end(), text.begin(), text.end());
    word(static_cast<std::uint32_t>(bytes.size())), word(0x004e4942);
    out.insert(out.end(), bytes.begin(), bytes.end());
    return out;
}

}  // namespace hanim::skeleton::cts
