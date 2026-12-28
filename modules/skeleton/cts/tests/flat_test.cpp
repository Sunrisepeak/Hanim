// hanim.skeleton's two-dimensional rigs (HA7): bones and the worlds they make, the inherit modes, IK of one, two and
// many bones reaching targets all the way round, the transform and path constraints, a weighted mesh bent by a clip
// sampled over its whole course, the same bits in any order of sampling, and the bent mesh drawn by mrender's 2D mesh
// command.
import std;
import mlibs.math;
import hanim.skeleton;
import mrender.raster;
import mrender.vector;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace flat = hanim::skeleton::flat;
using mlibs::math::Vec2;

namespace {

constexpr double pi = 3.14159265358979323846;

flat::Bone bone(std::string name, std::int32_t parent, float length, Vec2 at, float rotation = 0) {
    flat::Bone one;
    one.name = std::move(name), one.parent = parent, one.length = length, one.position = at, one.rotation = rotation;
    return one;
}

flat::Rig make(flat::Definition definition) {
    auto rig = flat::Rig::make(std::move(definition));
    expect(fatal(rig.has_value())) << (rig ? "" : rig.error().text);
    return std::move(*rig);
}

Vec2 tip(const flat::Rig& rig, const flat::Pose& pose, std::uint32_t at) {
    const auto& bones = rig.definition().bones;
    return pose.worlds()[at].apply({bones[at].length, 0});
}
double distance(Vec2 a, Vec2 b) { return std::hypot(static_cast<double>(a.x) - b.x, static_cast<double>(a.y) - b.y); }
double world_angle(const flat::Pose& pose, std::uint32_t at) { return std::atan2(pose.worlds()[at].c, pose.worlds()[at].a) * 180 / pi; }

// Bits of what a pose draws: any difference in a place, a picture's place or a colour shows.
std::vector<std::uint32_t> bits_of(const std::vector<flat::Draw>& items) {
    std::vector<std::uint32_t> out;
    for (const flat::Draw& item : items) {
        out.push_back(item.slot);
        for (const Vec2& p : item.positions) out.push_back(std::bit_cast<std::uint32_t>(p.x)), out.push_back(std::bit_cast<std::uint32_t>(p.y));
        for (const Vec2& p : item.uvs) out.push_back(std::bit_cast<std::uint32_t>(p.x)), out.push_back(std::bit_cast<std::uint32_t>(p.y));
        for (const std::uint16_t index : item.triangles) out.push_back(index);
        for (const float c : {item.colour.r, item.colour.g, item.colour.b, item.colour.a}) out.push_back(std::bit_cast<std::uint32_t>(c));
    }
    return out;
}

// An arm of two bones (10 long each) under a root, and a goal bone to reach.
flat::Rig arm(float bend = 1, bool stretch = false, float mix = 1) {
    flat::Definition d;
    d.bones = {bone("root", -1, 0, {0, 0}), bone("upper", 0, 10, {0, 0}), bone("lower", 1, 10, {10, 0}), bone("goal", 0, 0, {14, 0})};
    flat::Ik ik;
    ik.name = "reach", ik.bones = {1, 2}, ik.target = 3, ik.bend = static_cast<std::int32_t>(bend), ik.stretch = stretch, ik.mix = mix;
    d.ik = {ik};
    return make(std::move(d));
}

// A strip of two bones: a mesh of six vertices, weighted 1 / ½ + ½ / 1 across the elbow at x = 20.
flat::Rig strip() {
    flat::Definition d;
    d.bones = {bone("base", -1, 20, {0, 0}), bone("arm", 0, 20, {20, 0})};
    d.slots = {{.name = "skin", .bone = 0, .attachment = "strip"}};
    flat::Mesh mesh;
    mesh.path = "strip.png";
    for (const float y : {5.0f, -5.0f}) {
        mesh.uvs.push_back({0, y > 0 ? 0.0f : 10.0f});
        mesh.vertices.push_back({{{0, {0, y}, 1}}});
    }
    for (const float y : {5.0f, -5.0f}) {
        mesh.uvs.push_back({20, y > 0 ? 0.0f : 10.0f});
        mesh.vertices.push_back({{{0, {20, y}, 0.5f}, {1, {0, y}, 0.5f}}});
    }
    for (const float y : {5.0f, -5.0f}) {
        mesh.uvs.push_back({40, y > 0 ? 0.0f : 10.0f});
        mesh.vertices.push_back({{{1, {20, y}, 1}}});
    }
    mesh.triangles = {0, 2, 3, 0, 3, 1, 2, 4, 5, 2, 5, 3};
    flat::Skin skin{"default", {{0, "strip", mesh}}};
    d.skins = {skin};
    return make(std::move(d));
}

flat::Clip bend_clip(float degrees = 90, float seconds = 1) {
    flat::Clip clip;
    clip.name = "bend", clip.duration = seconds;
    flat::BoneTrack track{.bone = 1, .channel = flat::Channel::rotate, .keys = {{0, {0, 0}, {}}, {seconds, {degrees, 0}, {}}}};
    clip.bones.push_back(track);
    return clip;
}

}  // namespace

static UTest cases{"hanim.skeleton.flat", [] {
    "a rig is checked: parents first, indexes in range, weights adding to 1, a chain each the child of the one before"_test = [] {
        flat::Definition d;
        d.bones = {bone("a", -1, 1, {}), bone("b", 1, 1, {})};
        auto late = flat::Rig::make(d);
        expect(!late && late.error().text.contains("the parent is an earlier bone")) << (late ? "" : late.error().text);
        d.bones = {bone("a", -1, 1, {}), bone("a", 0, 1, {})};
        expect(!flat::Rig::make(d) && flat::Rig::make(d).error().text.contains("the name `a`"));
        d.bones = {bone("a", -1, 1, {}), bone("b", 0, 1, {})};
        d.slots = {{.name = "s", .bone = 5}};
        expect(!flat::Rig::make(d) && flat::Rig::make(d).error().text.contains("bone 5 is not there"));
        d.slots = {{.name = "s", .bone = 0}};
        flat::Mesh mesh;
        mesh.uvs = {{0, 0}, {1, 0}, {1, 1}};
        mesh.vertices = {{{{0, {0, 0}, 0.4f}}}, {{{0, {1, 0}, 1}}}, {{{0, {1, 1}, 1}}}};
        mesh.triangles = {0, 1, 2};
        d.skins = {{"default", {{0, "m", mesh}}}};
        auto weights = flat::Rig::make(d);
        expect(!weights && weights.error().text.contains("add to 0.4") && weights.error().text.contains(", not 1")) << (weights ? "" : weights.error().text);
        mesh.vertices[0].influences[0].weight = 1;
        mesh.triangles = {0, 1, 3};
        d.skins = {{"default", {{0, "m", mesh}}}};
        auto triangle = flat::Rig::make(d);
        expect(!triangle && triangle.error().text.contains("names vertex 3")) << (triangle ? "" : triangle.error().text);
        mesh.triangles = {0, 1, 2};
        d.skins = {{"default", {{0, "m", mesh}}}};
        flat::Ik ik;
        ik.name = "bad", ik.bones = {0, 1, 0}, ik.target = 1;
        d.ik = {ik};
        auto chain = flat::Rig::make(d);
        expect(!chain && chain.error().text.contains("is not the child of bone")) << (chain ? "" : chain.error().text);
    };

    "the worlds of a chain: each bone in its parent's space, turned and moved, exactly"_test = [] {
        flat::Definition d;
        d.bones = {bone("root", -1, 10, {0, 0}), bone("one", 0, 10, {10, 0}, 90), bone("two", 1, 10, {10, 0})};
        const flat::Rig rig = make(d);
        flat::Pose pose(rig);
        expect(near(pose.worlds()[1].x, 10.0f, 1e-5f) && near(pose.worlds()[1].y, 0.0f, 1e-5f));
        expect(near(pose.worlds()[2].x, 10.0f, 1e-4f) && near(pose.worlds()[2].y, 10.0f, 1e-4f)) << pose.worlds()[2].x << ", " << pose.worlds()[2].y;
        const Vec2 end = tip(rig, pose, 2);
        expect(near(end.x, 10.0f, 1e-4f) && near(end.y, 20.0f, 1e-4f));
        // The same twice, the same bits.
        flat::Pose again(rig);
        expect(again.worlds()[2] == pose.worlds()[2]);
    };

    "inherit: the whole of the parent, its place only, its size not its turn, its turn not its size, its turn alone"_test = [] {
        const auto world_with = [](flat::Inherit mode) {
            flat::Definition d;
            flat::Bone parent = bone("parent", -1, 10, {5, 0}, 90);
            parent.scale = {2, 3};
            flat::Bone child = bone("child", 0, 10, {1, 0});
            child.inherit = mode;
            d.bones = {parent, child};
            const flat::Rig rig = make(d);
            flat::Pose pose(rig);
            return pose.worlds()[1];
        };
        // The parent turned 90 degrees, scaled 2 along its x and 3 along its y: a = 0, c = 2, b = −3, d = 0.
        const flat::Affine whole = world_with(flat::Inherit::normal);
        expect(near(whole.a, 0.0f, 1e-5f) && near(whole.c, 2.0f, 1e-5f) && near(whole.b, -3.0f, 1e-5f) && near(whole.d, 0.0f, 1e-5f));
        expect(near(whole.x, 5.0f, 1e-5f) && near(whole.y, 2.0f, 1e-4f)) << whole.x << ", " << whole.y;  // at (5, 0) + (a, c) × (1, 0)
        const flat::Affine placed = world_with(flat::Inherit::only_translation);
        expect(near(placed.a, 1.0f, 1e-5f) && near(placed.c, 0.0f, 1e-5f) && near(placed.d, 1.0f, 1e-5f)) << "no turn, no size";
        expect(near(placed.x, 5.0f, 1e-5f) && near(placed.y, 2.0f, 1e-4f)) << "but its place is where the parent puts it";
        const flat::Affine sized = world_with(flat::Inherit::no_rotation_or_reflection);
        expect(near(sized.a, 2.0f, 1e-5f) && near(sized.d, 3.0f, 1e-5f) && near(sized.c, 0.0f, 1e-5f)) << "the size 2 and 3, not the turn";
        const flat::Affine turned = world_with(flat::Inherit::no_scale);
        expect(near(turned.a, 0.0f, 1e-5f) && near(turned.c, 1.0f, 1e-5f) && near(turned.b, -1.0f, 1e-5f)) << "the turn, not the size";
        const flat::Affine only_turn = world_with(flat::Inherit::no_scale_or_reflection);
        expect(near(only_turn.a, 0.0f, 1e-5f) && near(only_turn.c, 1.0f, 1e-5f) && near(only_turn.b, -1.0f, 1e-5f));
    };

    "IK of one bone points at the target, by its mix; of two, the tip is on a target all the way round, either side, and straight past reach"_test = [] {
        {
            flat::Definition d;
            d.bones = {bone("root", -1, 0, {}), bone("bone", 0, 10, {}), bone("goal", 0, 0, {0, 7})};
            flat::Ik ik;
            ik.name = "point", ik.bones = {1}, ik.target = 2;
            d.ik = {ik};
            const flat::Rig rig = make(d);
            flat::Pose pose(rig);
            expect(near(world_angle(pose, 1), 90.0, 1e-3)) << world_angle(pose, 1);
            pose.reset(rig);
            pose.ik_mix()[0] = 0.5f;
            pose.update(rig);
            expect(near(world_angle(pose, 1), 45.0, 1e-3)) << "half the way";
            pose.ik_mix()[0] = 0;
            pose.update(rig);
            expect(near(world_angle(pose, 1), 0.0, 1e-3)) << "none of it";
        }
        double worst = 0;
        for (const float bend : {1.0f, -1.0f})
            for (const float radius : {5.0f, 12.0f, 14.0f, 19.0f}) {
                flat::Rig rig = arm(bend);
                flat::Pose pose(rig);
                for (int step = 0; step < 24; ++step) {
                    const double turn = 2 * pi * step / 24;
                    pose.locals()[3].position = {static_cast<float>(radius * std::cos(turn)), static_cast<float>(radius * std::sin(turn))};
                    pose.update(rig);
                    const double miss = distance(tip(rig, pose, 2), pose.worlds()[3].apply({0, 0}));
                    worst = std::max(worst, miss);
                    expect(miss < 1e-3) << std::format("bend {} radius {} at {} degrees: {} off", bend, radius, 15 * step, miss);
                }
            }
        std::println("  two-bone IK: the tip within {:.2e} of 192 targets all the way round", worst);
        // The elbow's side is the bend's: the counter-clockwise side for +1 of a target on +x, the other for −1.
        for (const float bend : {1.0f, -1.0f}) {
            flat::Rig rig = arm(bend);
            flat::Pose pose(rig);
            pose.locals()[3].position = {14, 0};
            pose.update(rig);
            expect((pose.worlds()[2].y > 1) == (bend > 0) && std::abs(pose.worlds()[2].y) > 1) << "elbow " << pose.worlds()[2].y;
        }
        // Out of reach: straight toward it (tip at 20 on the way), and, with `stretch`, on it.
        flat::Rig straight = arm();
        flat::Pose far(straight);
        far.locals()[3].position = {0, 25};
        far.update(straight);
        expect(near(tip(straight, far, 2).y, 20.0f, 1e-3f) && near(tip(straight, far, 2).x, 0.0f, 1e-3f));
        flat::Rig stretching = arm(1, true);
        flat::Pose reach(stretching);
        reach.locals()[3].position = {0, 25};
        reach.update(stretching);
        expect(distance(tip(stretching, reach, 2), {0, 25}) < 1e-3) << distance(tip(stretching, reach, 2), {0, 25});
        // By its mix: halfway between the setup and the reaching.
        flat::Rig half = arm(1, false, 0.5f);
        flat::Pose partway(half);
        partway.locals()[3].position = {0, 14};
        partway.update(half);
        const double miss = distance(tip(half, partway, 2), {0, 14});
        expect(miss > 3 && miss < 14) << miss;
    };

    "IK of a chain (FABRIK): four bones reach what they can, all the way round, and stretch straight toward what they cannot"_test = [] {
        flat::Definition d;
        d.bones = {bone("root", -1, 0, {}), bone("a", 0, 10, {}), bone("b", 1, 10, {10, 0}), bone("c", 2, 10, {10, 0}), bone("d", 3, 10, {10, 0}), bone("goal", 0, 0, {30, 0})};
        flat::Ik ik;
        ik.name = "reach", ik.bones = {1, 2, 3, 4}, ik.target = 5;
        d.ik = {ik};
        const flat::Rig rig = make(d);
        flat::Pose pose(rig);
        double worst = 0;
        for (const float radius : {8.0f, 20.0f, 31.0f, 38.0f})
            for (int step = 0; step < 24; ++step) {
                const double turn = 2 * pi * step / 24;
                pose.locals()[5].position = {static_cast<float>(radius * std::cos(turn)), static_cast<float>(radius * std::sin(turn))};
                pose.update(rig);
                const double miss = distance(tip(rig, pose, 4), pose.worlds()[5].apply({0, 0}));
                worst = std::max(worst, miss);
                expect(miss < 2e-3) << std::format("radius {} at {} degrees: {} off", radius, 15 * step, miss);
            }
        std::println("  FABRIK, four bones: within {:.2e} of 96 targets", worst);
        pose.locals()[5].position = {0, 60};
        pose.update(rig);
        expect(near(tip(rig, pose, 4).y, 40.0f, 1e-3f) && near(tip(rig, pose, 4).x, 0.0f, 1e-3f)) << "out of reach: straight toward it";
        for (const std::uint32_t at : {1u, 2u, 3u, 4u}) expect(near(static_cast<float>(world_angle(pose, at)), 90.0f, 1e-2f));
    };

    "the transform constraint follows another bone's turn, place and size, each by its mix"_test = [] {
        flat::Definition d;
        flat::Bone target = bone("target", 0, 10, {5, 3}, 30);
        target.scale = {2, 2};
        d.bones = {bone("root", -1, 0, {}), target, bone("follower", 0, 10, {-4, 1})};
        flat::Transform one;
        one.name = "follow", one.bones = {2}, one.target = 1, one.mix_rotate = 1, one.mix_x = 1, one.mix_y = 1, one.mix_scale_x = 1, one.mix_scale_y = 1;
        one.offset = {1, 0};
        d.transforms = {one};
        const flat::Rig rig = make(d);
        flat::Pose pose(rig);
        const Vec2 wanted = pose.worlds()[1].apply({1, 0});
        expect(near(pose.worlds()[2].x, wanted.x, 1e-4f) && near(pose.worlds()[2].y, wanted.y, 1e-4f)) << pose.worlds()[2].x << ", " << pose.worlds()[2].y;
        expect(near(world_angle(pose, 2), 30.0, 1e-3)) << world_angle(pose, 2);
        expect(near(std::hypot(pose.worlds()[2].a, pose.worlds()[2].c), 2.0f, 1e-4f)) << "and the size";
        // Half of the turn only.
        d.transforms[0].mix_x = d.transforms[0].mix_y = d.transforms[0].mix_scale_x = d.transforms[0].mix_scale_y = 0;
        d.transforms[0].mix_rotate = 0.5f;
        const flat::Rig half = make(d);
        flat::Pose partway(half);
        expect(near(world_angle(partway, 2), 15.0, 1e-3));
        expect(near(partway.worlds()[2].x, -4.0f, 1e-4f) && near(partway.worlds()[2].y, 1.0f, 1e-4f)) << "its place is its own";
    };

    "the path constraint lays bones along the path at their own lengths, turned to its direction"_test = [] {
        flat::Definition d;
        d.bones = {bone("root", -1, 0, {}), bone("p0", 0, 20, {0, 0}, 30), bone("p1", 0, 20, {0, 5}, 30), bone("p2", 0, 20, {0, 9}, 30)};
        flat::Path path;
        path.name = "along", path.bones = {1, 2, 3}, path.bone = 0, path.points = {{0, 0}, {50, 0}, {100, 0}};
        d.paths = {path};
        const flat::Rig rig = make(d);
        flat::Pose pose(rig);
        for (std::uint32_t at = 1; at <= 3; ++at) {
            expect(near(pose.worlds()[at].x, static_cast<float>(20 * (at - 1)), 1e-3f) && near(pose.worlds()[at].y, 0.0f, 1e-3f)) << at << ": " << pose.worlds()[at].x << ", " << pose.worlds()[at].y;
            expect(near(world_angle(pose, at), 0.0, 1e-3));
        }
        // A curve: a quarter of a circle, flattened; the bones' directions turn with it, the places on the curve.
        std::vector<Vec2> quarter{{0, 0}, {55.2f, 0}, {100, 44.8f}, {100, 100}};
        d.paths[0].points = flat::flatten(quarter, 48);
        d.paths[0].position = 0.1f;
        const flat::Rig curved = make(d);
        flat::Pose bent(curved);
        double last = -1;
        for (std::uint32_t at = 1; at <= 3; ++at) {
            const double turn = world_angle(bent, at);
            expect(turn > last - 1e-6 && turn >= 0 && turn <= 90) << turn;
            last = turn;
            expect(distance(bent.worlds()[at].apply({0, 0}), {0, 0}) > 0.1);
        }
        expect(last > 20) << "the last bone is on the curve's turning part";
    };

    "a weighted mesh bent by a clip, sampled over its whole course: ends, middles, any order, the same bits"_test = [] {
        const flat::Rig rig = strip();
        const flat::Clip clip = bend_clip();
        flat::Pose pose(rig);
        double worst = 0;
        for (int step = 0; step <= 20; ++step) {
            const double time = step / 20.0, turn = 90 * time * pi / 180;
            clip.sample(rig, time, pose);
            const auto items = flat::drawn(rig, pose);
            expect(fatal(items.size() == 1 && items[0].positions.size() == 6));
            const auto& p = items[0].positions;
            const double c = std::cos(turn), s = std::sin(turn);
            for (const float y : {5.0f, -5.0f}) {
                const std::size_t row = y > 0 ? 0 : 1;
                // x = 0: the base's alone; x = 40: the arm's alone, turned about the elbow at (20, 0); x = 20: half and half.
                const Vec2 start{0, y}, end{static_cast<float>(20 + 20 * c - y * s), static_cast<float>(20 * s + y * c)};
                const Vec2 middle{static_cast<float>(0.5 * 20 + 0.5 * (20 - y * s)), static_cast<float>(0.5 * y + 0.5 * (y * c))};
                worst = std::max({worst, distance(p[row], start), distance(p[4 + row], end), distance(p[2 + row], middle)});
                expect(distance(p[row], start) < 1e-4 && distance(p[4 + row], end) < 1e-4 && distance(p[2 + row], middle) < 1e-4)
                    << std::format("t {} y {}: {} {} {}", time, y, distance(p[row], start), distance(p[4 + row], end), distance(p[2 + row], middle));
            }
        }
        std::println("  skinning over 21 moments of a 90-degree bend: every vertex within {:.2e} of linear blend skinning's", worst);
        // Interrupted, out of order, twice: the same bits.
        const std::vector<double> times{0.9, 0.1, 0.5, 1.0, 0.0, 0.33, 0.77};
        std::vector<std::vector<std::uint32_t>> first, second;
        for (const double time : times) {
            clip.sample(rig, time, pose);
            first.push_back(bits_of(flat::drawn(rig, pose)));
        }
        flat::Pose other(rig);
        for (auto at = times.rbegin(); at != times.rend(); ++at) {
            clip.sample(rig, *at, other);
            second.insert(second.begin(), bits_of(flat::drawn(rig, other)));
        }
        expect(first == second) << "two runs, one in the other order: bit for bit";
        // The looped time is the time: 1.25 s of a 1 s loop is 0.25.
        clip.sample(rig, 1.25, pose, true);
        const auto looped = bits_of(flat::drawn(rig, pose));
        clip.sample(rig, 0.25, pose);
        expect(looped == bits_of(flat::drawn(rig, pose)));
    };

    "slots and skins: a stepped attachment, a colour, a skin that swaps the mesh, the draw order, a region's corners, a deformation"_test = [] {
        flat::Definition d;
        d.bones = {bone("root", -1, 10, {5, 5}, 90)};
        d.slots = {{.name = "a", .bone = 0, .attachment = "box"}, {.name = "b", .bone = 0, .attachment = "box"}};
        flat::Region region;
        region.path = "box.png", region.width = 4, region.height = 2, region.position = {1, 0};
        flat::Region wide = region;
        wide.path = "wide.png", wide.width = 8;
        d.skins = {{"default", {{0, "box", region}, {1, "box", region}, {0, "alt", wide}}}, {"other", {{1, "box", wide}}}};
        const flat::Rig rig = make(d);
        flat::Pose pose(rig);
        auto items = flat::drawn(rig, pose);
        expect(fatal(items.size() == 2));
        // Turned 90 degrees at (5, 5): bone space (x, y) is world (5 − y, 5 + x). The region's top left, (−2, 1) about its
        // place (1, 0), is (−1, 1) in the bone: the world's (4, 4).
        expect(near(items[0].positions[0].x, 4.0f, 1e-4f) && near(items[0].positions[0].y, 4.0f, 1e-4f)) << items[0].positions[0].x << ", " << items[0].positions[0].y;
        expect(items[0].uvs[2].x == 4 && items[0].uvs[2].y == 2 && items[0].triangles == std::vector<std::uint16_t>{0, 1, 2, 0, 2, 3});
        items = flat::drawn(rig, pose, 1);
        expect(eq(items[0].path, std::string("box.png")) && eq(items[1].path, std::string("wide.png"))) << "the other skin's, where it has one; the default's for the rest";
        // A clip: the attachment steps, the colour fades, the draw order is the pose's.
        flat::Clip clip;
        clip.duration = 1;
        clip.slots.push_back({.slot = 0, .attachment = {{0.5f, "alt"}, {0.9f, ""}}, .colour = {{0, {1, 1, 1, 1}, {}}, {1, {1, 0, 0, 0}, {}}}});
        clip.sample(rig, 0.4, pose);
        expect(eq(flat::drawn(rig, pose)[0].path, std::string("box.png")));
        expect(near(flat::drawn(rig, pose)[0].colour.a, 0.6f, 1e-5f) && near(flat::drawn(rig, pose)[0].colour.g, 0.6f, 1e-5f)) << "the colour 0.4 of the way";
        clip.sample(rig, 0.6, pose);
        expect(eq(flat::drawn(rig, pose)[0].path, std::string("wide.png"))) << "stepped at its key";
        clip.sample(rig, 0.95, pose);
        expect(eq(flat::drawn(rig, pose).size(), std::size_t{1})) << "an empty name shows nothing";
        pose.reset(rig);
        pose.draw_order({1, 0});
        expect(eq(flat::drawn(rig, pose)[0].slot, 1u));
    };

    "a deformation moves a weighted vertex in its bone's space, by the key's ease over time"_test = [] {
        const flat::Rig rig = strip();
        flat::Clip clip;
        clip.duration = 1;
        std::vector<flat::Vec2> none(6, {0, 0}), up(6, {0, 0});
        // Six influences' places: vertices 0, 1 (one each), 2, 3 (two each, so 4 entries), 4, 5 (one each): 10 in all.
        none.assign(10, {0, 0});
        up.assign(10, {0, 0});
        up[0] = {0, 3};  // the first vertex, in the base's space
        clip.deforms.push_back({.slot = 0, .attachment = "strip", .keys = {{0, none, {}}, {1, up, {}}}});
        flat::Pose pose(rig);
        clip.sample(rig, 0.5, pose);
        const auto items = flat::drawn(rig, pose);
        expect(near(items[0].positions[0].y, 5.0f + 1.5f, 1e-5f)) << items[0].positions[0].y;
        expect(near(items[0].positions[1].y, -5.0f, 1e-5f)) << "the others stay";
    };

    "drawn by mrender's 2D mesh command: the bent strip is where the bones put it, at the ends and in the middle of the bend"_test = [] {
        const flat::Rig rig = strip();
        const flat::Clip clip = bend_clip();
        mrender::ImageStore images;
        std::vector<mrender::raster::Rgba8> pixels(40 * 10, mrender::raster::Rgba8{240, 120, 30, 255});
        const mrender::ImageRef picture = images.add(40, 10, std::move(pixels));
        mrender::CpuRenderer renderer;
        const auto draw_at = [&](double time) {
            flat::Pose pose(rig);
            clip.sample(rig, time, pose);
            const auto items = flat::drawn(rig, pose);
            std::vector<mrender::Point> positions, uvs;
            for (const Vec2& p : items[0].positions) positions.push_back({p.x + 10, 40 - p.y});  // y up in the rig, down in the picture
            for (const Vec2& p : items[0].uvs) uvs.push_back({p.x, p.y});
            mrender::DisplayList list;
            list.begin_node(5);
            list.draw_mesh(picture, positions, uvs, items[0].triangles, mrender::Sampling::nearest);
            list.end_node();
            mrender::raster::Surface surface(80, 50);
            renderer.render(list, surface, {.images = &images}, {.object_ids = true});
            return surface;
        };
        const auto covered = [](const mrender::raster::Surface& surface, int x, int y) { return surface.at(x, y).a == 255; };
        const auto straight = draw_at(0);
        expect(covered(straight, 20, 40) && covered(straight, 40, 40) && covered(straight, 45, 40)) << "at rest: along the ground";
        expect(!covered(straight, 40, 28)) << "and nothing above it";
        const auto bent = draw_at(1);
        expect(covered(bent, 20, 40) && covered(bent, 30, 28) && covered(bent, 30, 22)) << "bent 90 degrees: the arm stands from the elbow at (30, 40)";
        expect(!covered(bent, 45, 40)) << "where the arm was, nothing";
        expect(eq(renderer.object_at(30, 25, 80), 5u)) << "frame.at: the pixel of the arm names the mesh's node";
        const auto middle = draw_at(0.5);
        expect(covered(middle, 20, 40) && covered(middle, 40, 30) && !covered(middle, 20, 20)) << "half way: along the arm at 45 degrees";
    };
}};
