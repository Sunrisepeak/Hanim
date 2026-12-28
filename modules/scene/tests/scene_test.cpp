// hanim's bridge to a 3D scene: a frame's node channels place the scene's instances (a child within its parent,
// the rest where nothing writes), its material channels set the materials, and a camera's pose is the view; the
// CPU reference then draws the same bytes for a moment however it is reached, and a pixel goes back through the
// frame to the instance, the part and the channels that put it there. Refusals leave the scene as it was.
import std;
import hanim.scene;
import mlibs.geom;
import mlibs.hash;
import mlibs.image;
import mrender.frame;
import mrender.raster;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using hanim::seconds;
namespace bridge = hanim::scene;
namespace linear = mlibs::math;
namespace geom = mlibs::geom;
namespace mesh = mrender::mesh;
namespace world = mrender::scene;

namespace {

constexpr int width = 192, height = 144;
constexpr world::Id crate_node = 17, lid_node = 18, floor_node = 1;

hanim::Snapshot object() {
    static auto registry = *hanim::ObjectRegistry::make();
    const auto triangle = [] {
        return *hanim::Contour::copy({{0, -1}, std::vector<hanim::ShapeSegment>{hanim::ShapeSegment::line({-1, 1}), hanim::ShapeSegment::line({1, 1})}, true});
    };
    const hanim::ObjectDescription description{{{.id = "crate", .contours = {triangle()}, .fill = hanim::Rgba{1, 0, 0, 1}},
                                                {.id = "lid", .parent = "crate", .contours = {triangle()}, .fill = hanim::Rgba{1, 0, 0, 1}}}};
    return *registry.capture(*registry.create(description));
}

// The crate travels, turns a quarter and a half about y and reddens; the lid tips a little over it.
hanim::PreparedObjectAnimation animation() {
    const auto turn = linear::Quat::about({0, 1, 0}, 2.4f);
    std::vector<hanim::PropertyTargets> targets(2);
    targets[0].part = "crate";
    targets[0].values = {hanim::ch::node_translation.value({0.8, 0, -0.5}), hanim::ch::node_rotation.value(turn),
                         hanim::ch::base_colour.value({0.9, 0.15, 0.05}), hanim::ch::roughness.value(0.35)};
    targets[1].part = "lid";
    targets[1].values = {hanim::ch::node_rotation.value(linear::Quat::about({1, 0, 0}, -0.5f))};
    auto prepared = hanim::PreparedObjectAnimation::properties(object(), std::span<const hanim::PropertyTargets>(targets));
    expect(fatal(prepared.has_value())) << (prepared ? "" : prepared.error().text());
    return *prepared;
}

struct Buffers {
    std::vector<hanim::FramePart> parts;
    std::vector<hanim::ShapeCubic> cubics;
    std::vector<double> values;
    explicit Buffers(const hanim::PreparedObjectAnimation& plan)
        : parts(plan.requirements().parts), cubics(plan.requirements().cubics), values(plan.requirements().values) {}
    hanim::FrameView at(const hanim::PreparedObjectAnimation& plan, double progress) {
        const auto frame = plan.sample(progress, {parts, cubics, values});
        expect(fatal(frame.has_value()));
        return *frame;
    }
};

struct Stage {
    geom::ClusteredMesh crate = *geom::clustered(geom::box({0.6f, 0.4f, 0.6f})), lid = *geom::clustered(geom::box({0.65f, 0.08f, 0.65f}));
    geom::ClusteredMesh ground = *geom::clustered(geom::sheet(12, 12));
    std::array<const geom::ClusteredMesh*, 3> meshes{&crate, &lid, &ground};
    std::array<mesh::Material, 3> materials{{{{0.8f, 0.8f, 0.8f}, {}}, {{0.25f, 0.3f, 0.6f}, {}}, {{0.45f, 0.45f, 0.42f}, {}}}};
    world::Scene scene;
    Stage() {
        expect(fatal(scene.add({.id = crate_node, .mesh = 0, .material = 0, .bounds = geom::bounds(crate.mesh)}).has_value()));
        expect(fatal(scene.add({.id = lid_node, .mesh = 1, .material = 1, .bounds = geom::bounds(lid.mesh)}).has_value()));
        expect(fatal(scene.add({.id = floor_node, .mesh = 2, .material = 2, .world = linear::translation({0, -0.4f, 0}), .bounds = geom::bounds(ground.mesh)}).has_value()));
        expect(fatal(scene.add(world::Light{.id = 1, .toward = {-0.4f, -1, -0.3f}}).has_value()));
    }
};

bridge::Binding binding() {
    auto made = bridge::Binding::make({{.part = "crate", .node = crate_node, .material = 0},
                                       {.part = "lid", .node = lid_node, .rest = {.translation = {0, 0.48f, 0}}}});
    expect(fatal(made.has_value()));
    return *made;
}

struct Picture {
    mesh::Targets targets;
    bridge::Applied applied;
    world::View view;
};
// The stage at `progress` of the animation, seen from the orbit at the same share of its course.
Picture drawn(Stage& stage, const hanim::PreparedObjectAnimation& plan, Buffers& buffers, double progress) {
    Picture out;
    const auto applied = binding().apply(buffers.at(plan, progress), stage.scene, stage.materials);
    expect(fatal(applied.has_value())) << (applied ? "" : applied.error().text());
    out.applied = *applied;
    const auto orbit = hanim::anim::camera::orbit({0, 0.1, 0}, 3.0, {.from = -0.5, .turn = 1.2, .height = 1.4, .duration = seconds(1), .ease = hanim::ease::linear});
    out.view = bridge::view_of(orbit.value(seconds(progress)), static_cast<float>(width) / height, 0.2f, 40.0f);
    world::Extracted seen;
    world::extract(stage.scene, out.view, seen);
    out.targets.resize(width, height);
    mesh::Pass pass;
    pass.draw(stage.scene, seen, out.view, {stage.meshes, stage.materials}, out.targets);
    return out;
}
std::uint64_t bits(const mesh::Targets& targets) {
    mlibs::hash::Fnv1a hash;
    for (const std::uint8_t byte : targets.colour) hash.le(byte, 1);
    for (const mesh::Pixel& id : targets.ids) hash.le(id.draw, 4).le(id.triangle, 4);
    return hash.value();
}
bool near_matrix(const linear::Mat4& one, const linear::Mat4& other, float within = 1e-5f) {
    for (std::size_t index = 0; index < 16; ++index)
        if (std::abs(one.values[index] - other.values[index]) > within) return false;
    return true;
}

}  // namespace

UTest cases{"hanim.scene", [] {

    "a part's channels place its node, the rest where it has none, a child within its parent; its material channels set the material"_test = [] {
        Stage stage;
        const auto plan = animation();
        Buffers buffers(plan);
        for (const double progress : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            const auto applied = binding().apply(buffers.at(plan, progress), stage.scene, stage.materials);
            expect(fatal(applied.has_value()));
            const float share = static_cast<float>(progress);
            const hanim::Placement crate{.translation = {0.8f * share, 0, -0.5f * share}, .rotation = linear::slerp({}, linear::Quat::about({0, 1, 0}, 2.4f), share)};
            expect(near_matrix(stage.scene.find(crate_node)->world, crate.matrix())) << "the crate at " << progress;
            const hanim::Placement lid{.translation = {0, 0.48f, 0}, .rotation = linear::slerp({}, linear::Quat::about({1, 0, 0}, -0.5f), share)};
            expect(near_matrix(stage.scene.find(lid_node)->world, crate.matrix() * lid.matrix())) << "the lid on the crate at " << progress;
            expect(std::abs(stage.materials[0].base.x - (0.8f + 0.1f * share)) < 1e-6f && std::abs(stage.materials[0].roughness - (1 - 0.65f * share)) < 1e-6f);
            expect(stage.materials[1].base == linear::Vec3{0.25f, 0.3f, 0.6f}) << "the lid's material is not bound";
            const auto* source = applied->source(crate_node);
            expect(fatal(source != nullptr));
            expect(source->part == "crate" && std::ranges::contains(source->channels, std::string("node.rotation")) &&
                   std::ranges::contains(source->channels, std::string("material.base")) && !std::ranges::contains(source->channels, std::string("node.scale")));
        }
    };

    "the CPU reference draws the same bytes for a moment however it is reached"_test = [] {
        Stage stage;
        const auto plan = animation();
        Buffers buffers(plan);
        const std::array<double, 6> moments{0.0, 0.2, 0.4, 0.6, 0.8, 1.0};
        std::vector<std::uint64_t> forward;
        std::vector<Picture> pictures;
        for (const double progress : moments) {
            pictures.push_back(drawn(stage, plan, buffers, progress));
            forward.push_back(bits(pictures.back().targets));
        }
        for (std::size_t index = moments.size(); index-- > 0;)
            expect(eq(bits(drawn(stage, plan, buffers, moments[index]).targets), forward[index])) << "backwards, at " << moments[index];
        expect(eq(bits(drawn(stage, plan, buffers, 0.4).targets), forward[2])) << "again";
        std::println("    moments' hashes: {:016x} {:016x} {:016x}", forward[0], forward[2], forward[5]);
        expect(forward[0] != forward[2] && forward[2] != forward[5]) << "it moves";
        // The moments side by side: the evidence picture.
        std::vector<std::uint8_t> strip(static_cast<std::size_t>(width) * moments.size() * height * 4);
        for (std::size_t moment = 0; moment < moments.size(); ++moment)
            for (int row = 0; row < height; ++row)
                std::ranges::copy_n(pictures[moment].targets.colour.begin() + static_cast<std::ptrdiff_t>(row) * width * 4, width * 4,
                                    strip.begin() + (static_cast<std::ptrdiff_t>(row) * width * static_cast<std::ptrdiff_t>(moments.size()) + static_cast<std::ptrdiff_t>(moment) * width) * 4);
        const auto directory = std::filesystem::temp_directory_path() / "openmui-tests" / "hanim-scene";
        std::filesystem::create_directories(directory);
        const mlibs::image::View view{strip.data(), width * static_cast<int>(moments.size()), height, width * static_cast<int>(moments.size()) * 4, mlibs::image::Alpha::straight};
        expect(mlibs::image::save_png(directory / "crate-orbit.png", view).has_value());
    };

    "a pixel goes back through the frame to the instance, the part and the channels that put it there"_test = [] {
        Stage stage;
        const auto plan = animation();
        Buffers buffers(plan);
        const Picture picture = drawn(stage, plan, buffers, 0.6);
        std::vector<std::uint32_t> objects;
        mesh::objects(picture.targets, objects);
        const mrender::PictureLayer layer{.rgba = picture.targets.colour, .width = width, .height = height, .objects = objects,
                                          .describe = [&](int x, int y, std::string& members) {
                                              mesh::describe(picture.targets, x, y, members);
                                              if (const auto who = mesh::at(picture.targets, x, y)) picture.applied.describe(who->instance, members);
                                          }};
        mrender::raster::Surface surface{width, height};
        mrender::CpuFrame frame;
        const std::array layers{mrender::FrameLayer{.name = "world", .picture = &layer}};
        frame.render(layers, surface, {.background = geom::Color::black()});
        // The crate's middle on the screen, by the matrices.
        const auto& crate = *stage.scene.find(crate_node);
        const linear::Vec4 clip = picture.view.projection * picture.view.view * crate.world * linear::Vec4{0, 0, 0, 1};
        const int x = static_cast<int>((clip.x / clip.w * 0.5f + 0.5f) * width), y = static_cast<int>((0.5f - clip.y / clip.w * 0.5f) * height);
        // The frame's object there is the mesh pass's draw (its place and one); the draw is the scene's instance.
        const auto source = frame.at(x, y);
        expect(fatal(eq(source.layer, 0) && source.object > 0u && source.object <= picture.targets.draws.size()));
        const world::Id instance = picture.targets.draws[source.object - 1].id;
        std::println("    frame.at [{}, {}]: layer {}, object {}: instance {}", x, y, source.layer, source.object, instance);
        expect(eq(instance, crate_node)) << "the crate's instance";
        const auto* state = picture.applied.source(instance);
        expect(fatal(state != nullptr));
        expect(state->part == "crate" && std::ranges::contains(state->channels, std::string("node.rotation")));
        std::string members;
        layer.describe(x, y, members);
        std::println("    the pixel [{}, {}]: {{{}}}", x, y, members.substr(members.starts_with(',') ? 1 : 0));
        expect(members.contains("\"instance\":17") && members.contains("\"part\":\"crate\"") && members.contains("\"node.rotation\"") &&
               members.contains("\"material.base\""));
        // The floor's pixels are no part's: the bridge says nothing of them.
        const auto floor = frame.at(4, height - 4);
        expect(fatal(floor.object > 0u));
        const world::Id ground = picture.targets.draws[floor.object - 1].id;
        expect(eq(ground, floor_node) && picture.applied.source(ground) == nullptr);
    };

    "refusals: each with its way out, the scene and the materials as they were"_test = [] {
        Stage stage;
        const auto plan = animation();
        Buffers buffers(plan);
        const auto frame = buffers.at(plan, 0.5);
        const auto before = stage.scene.find(crate_node)->world;
        const auto base = stage.materials[0].base;
        const auto refused = [&](std::vector<bridge::NodeBinding> nodes, std::span<mesh::Material> materials, bridge::SceneError code) {
            const auto made = bridge::Binding::make(std::move(nodes));
            if (!made) return made.error().code == code;
            const auto applied = made->apply(frame, stage.scene, materials);
            return !applied && applied.error().code == code && !applied.error().way().empty();
        };
        expect(refused({}, stage.materials, bridge::SceneError::no_nodes));
        expect(refused({{.part = "crate", .node = crate_node}, {.part = "crate", .node = lid_node}}, stage.materials, bridge::SceneError::duplicate_part));
        expect(refused({{.part = "crate", .node = crate_node}, {.part = "lid", .node = crate_node}}, stage.materials, bridge::SceneError::duplicate_node));
        expect(refused({{.part = "crate", .node = crate_node}, {.part = "wheel", .node = lid_node}}, stage.materials, bridge::SceneError::unknown_part));
        expect(refused({{.part = "crate", .node = crate_node}, {.part = "lid", .node = 99}}, stage.materials, bridge::SceneError::unknown_node));
        expect(refused({{.part = "crate", .node = crate_node, .material = 3}}, stage.materials, bridge::SceneError::material_out_of_range));
        expect(refused({{.part = "crate", .node = crate_node, .material = 0}}, {}, bridge::SceneError::material_out_of_range));
        expect(stage.scene.find(crate_node)->world == before && stage.materials[0].base == base) << "nothing written";
        const auto failure = bridge::Binding::make({{.part = "crate", .node = crate_node}, {.part = "wheel", .node = lid_node}})->apply(frame, stage.scene);
        expect(failure.error().text().contains("part \"wheel\"")) << failure.error().text();
    };

    "every error code says what went wrong and its way out"_test = [] {
        for (const auto code : {bridge::SceneError::no_nodes, bridge::SceneError::duplicate_part, bridge::SceneError::duplicate_node, bridge::SceneError::unknown_part,
                                bridge::SceneError::unknown_node, bridge::SceneError::material_out_of_range, bridge::SceneError::not_finite}) {
            const auto said = bridge::describe(code);
            expect(said.name.starts_with("hanim.scene.") && !said.text.empty() && !said.way.empty()) << said.name;
        }
    };
}};
