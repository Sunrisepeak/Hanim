// A document opened: its shapes made objects of an Engine, its steps made a
// hanim Program, operated through hanim.control — prepared, played, paused
// and sought, each call admitted by meng.agent.control and recorded — and drawn
// by hanim.render.vector into mrender's CPU raster.
module hanim.studio;

import std;
import mlibs.text;
import mlibs.text.harfbuzz;
import hanim.math;
import hanim.scene;
import mlibs.geom;
import mrender.asset;
import mrender.frame;
import mrender.mesh.gpu;
import mlibs.rhi;

namespace hanim::studio {

namespace {

constexpr double circle_handle = 0.5522847498307936;  // a quarter circle's cubic handle, of its radius

// The cubics of an ellipse of radii rx, ry about the origin, from its top, clockwise.
std::vector<ShapeSegment> ellipse_arcs(double rx, double ry) {
    const double kx = rx * circle_handle, ky = ry * circle_handle;
    return {ShapeSegment::cubic({kx, -ry}, {rx, -ky}, {rx, 0}), ShapeSegment::cubic({rx, ky}, {kx, ry}, {0, ry}),
            ShapeSegment::cubic({-kx, ry}, {-rx, ky}, {-rx, 0}), ShapeSegment::cubic({-rx, -ky}, {-kx, -ry}, {0, -ry})};
}

// A shape's one closed contour, about its origin; and its lowest point (where a drop lands).
std::expected<std::pair<std::vector<Contour>, double>, std::string> contour_of(const ShapeSpec& shape) {
    if (shape.kind == ShapeKind::path) {
        const auto data = mlibs::geom::parse_path_data(shape.data);
        if (!data) return std::unexpected(data.error().message);
        auto imported = import_path(data->view());
        if (!imported) return std::unexpected(imported.error().text());
        std::vector<Contour> contours;
        for (auto& contour : imported->contours) contours.push_back(std::move(contour.geometry));
        double bottom = 0;
        for (const auto& point : data->points) bottom = std::max(bottom, static_cast<double>(point.y));
        if (contours.empty()) return std::unexpected(std::string("the path draws nothing"));
        return std::pair{std::move(contours), bottom};
    }
    Vec2 start{};
    std::vector<ShapeSegment> segments;
    double bottom = 0;
    switch (shape.kind) {
    case ShapeKind::path:
    case ShapeKind::formula:
    case ShapeKind::graph: return std::unexpected(std::string("not one contour: an object of many parts"));
    case ShapeKind::rect: {
        const double w = shape.size.x / 2, h = shape.size.y / 2, r = shape.radius, k = r * (1 - circle_handle);
        bottom = h;
        start = {-w + r, -h};
        segments.push_back(ShapeSegment::line({w - r, -h}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({w - k, -h}, {w, -h + k}, {w, -h + r}));
        segments.push_back(ShapeSegment::line({w, h - r}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({w, h - k}, {w - k, h}, {w - r, h}));
        segments.push_back(ShapeSegment::line({-w + r, h}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({-w + k, h}, {-w, h - k}, {-w, h - r}));
        segments.push_back(ShapeSegment::line({-w, -h + r}));
        if (r > 0) segments.push_back(ShapeSegment::cubic({-w, -h + k}, {-w + k, -h}, {-w + r, -h}));
        break;
    }
    case ShapeKind::circle:
        start = {0, -shape.radius};
        segments = ellipse_arcs(shape.radius, shape.radius);
        bottom = shape.radius;
        break;
    case ShapeKind::ellipse:
        start = {0, -shape.size.y};
        segments = ellipse_arcs(shape.size.x, shape.size.y);
        bottom = shape.size.y;
        break;
    case ShapeKind::polygon:
        start = shape.points.front();
        for (std::size_t index = 1; index < shape.points.size(); ++index) segments.push_back(ShapeSegment::line(shape.points[index]));
        for (const auto point : shape.points) bottom = std::max(bottom, point.y);
        break;
    case ShapeKind::star:
        for (int index = 0; index < shape.count * 2; ++index) {
            const double angle = -std::numbers::pi / 2 + std::numbers::pi * index / shape.count;
            const double radius = index % 2 ? shape.inner : shape.radius;
            const Vec2 point{radius * std::cos(angle), radius * std::sin(angle)};
            if (index == 0) start = point;
            else segments.push_back(ShapeSegment::line(point));
            bottom = std::max(bottom, point.y);
        }
        break;
    }
    auto contour = Contour::copy({start, segments, true});
    if (!contour) return std::unexpected(std::string("its outline could not be made"));
    return std::pair{std::vector<Contour>{std::move(*contour)}, bottom};
}

// The collection formulas are set in: Latin Modern Math beside the program (mlibs.text.fonts.math deploys it into
// fonts/), read once.
std::expected<math::FormulaFont, std::string> formula_font() {
    static mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
    static const std::expected<mlibs::text::FaceId, std::string> face = []() -> std::expected<mlibs::text::FaceId, std::string> {
        const auto file = mlibs::text::FontCollection::default_file("latinmodern-math.otf");
        if (!file) return std::unexpected(std::string("no latinmodern-math.otf in the program's fonts/ (a program that sets formulas depends on mlibs.text.fonts.math)"));
        return fonts.add_file(*file);
    }();
    if (!face) return std::unexpected(face.error());
    return math::FormulaFont{&fonts, *face};
}

// A formula object's typesetting: its root `shape`, its terms `shape.<address>`, from the origin.
std::expected<math::Typeset, std::string> typeset_of(const ObjectSpec& spec) {
    const auto font = formula_font();
    if (!font) return std::unexpected(font.error());
    auto made = math::typeset(spec.shape.data, *font,
                              {.size = spec.shape.font_size, .origin = {0, 0}, .ink = spec.fill.value_or(Rgba{1, 1, 1, 1}), .outline = 0, .root = "shape"});
    if (!made) return std::unexpected(std::format("{}: {}", math::describe(made.error().code).text, made.error().where));
    return std::move(*made);
}

// A graph object: its root `shape`, under it the axes (or a number plane) and each function's graph, the plane's
// box from the object's origin.
std::expected<ObjectDescription, std::string> graph_of(const ObjectSpec& spec) {
    const GraphSpec& graph = spec.shape.graph;
    const math::Plane plane{.x = {graph.x.from, graph.x.to, graph.x.step}, .y = {graph.y.from, graph.y.to, graph.y.step}, .corner = {0, 0}, .size = graph.size};
    math::AxesOptions axes_options;
    if (spec.stroke) axes_options.line = {spec.stroke->color, spec.stroke->width};
    auto base = graph.grid ? math::number_plane(plane, {.axes = axes_options}) : math::axes(plane, axes_options);
    if (!base) return std::unexpected(std::string(math::describe(base.error().code).text));
    ObjectDescription out{{PartDescription{.id = "shape"}}};
    const auto adopt = [&](ObjectDescription made, const std::string& prefix) {
        const std::string root = made.parts.empty() ? std::string() : made.parts.front().id;
        for (auto& part : made.parts) {
            const bool is_root = part.id == root;
            part.id = is_root ? std::format("shape.{}", prefix) : std::format("shape.{}.{}", prefix, part.id);
            part.parent = is_root ? std::string("shape") : part.parent == root ? std::format("shape.{}", prefix) : std::format("shape.{}.{}", prefix, part.parent);
            out.parts.push_back(std::move(part));
        }
    };
    adopt(std::move(*base), graph.grid ? "plane" : "axes");
    for (std::size_t index = 0; index < graph.functions.size(); ++index) {
        auto function = math::function_of(graph.functions[index].y);
        if (!function) return std::unexpected(function.error().where);
        math::CurveOptions options;
        options.curve.colour = graph.functions[index].color;
        auto drawn = math::function_graph(plane, *function, options);
        if (!drawn) return std::unexpected(std::format("functions/{}: {}", index, math::describe(drawn.error().code).text));
        adopt(std::move(*drawn), std::format("function.{}", index));
    }
    return out;
}

// A document's colour (sRGB) as the light a material's base is (linear).
float linear_of(float channel) {
    return channel <= 0.04045f ? channel / 12.92f : std::pow((channel + 0.055f) / 1.055f, 2.4f);
}
Vec3 linear_of(const Rgba& colour) { return {linear_of(colour.r), linear_of(colour.g), linear_of(colour.b)}; }
mlibs::math::Vec3 point_of(const Vec3& point) { return {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z)}; }

// The world's nodes made a scene: a mesh (or a glTF file's meshes) and a material each, an instance each, the sun.
struct WorldScene {
    std::vector<mlibs::geom::ClusteredMesh> meshes;
    std::vector<const mlibs::geom::ClusteredMesh*> mesh_list;
    std::vector<mrender::mesh::Material> materials;
    std::vector<mrender::mesh::Texture> textures;
    std::vector<const mrender::mesh::Texture*> texture_list;
    mrender::scene::Scene scene;
    std::vector<scene::NodeBinding> bindings;
    std::map<mrender::scene::Id, std::string> node_of;  // an instance's node
};
std::expected<mlibs::geom::Mesh, std::string> mesh_of(const MeshSpec& spec) {
    switch (spec.kind) {
    case MeshKind::box: return mlibs::geom::box({static_cast<float>(spec.size.x / 2), static_cast<float>(spec.size.y / 2), static_cast<float>(spec.size.z / 2)});
    case MeshKind::sphere: return mlibs::geom::sphere(static_cast<float>(spec.radius), 24, 48);
    case MeshKind::cylinder: return mlibs::geom::cylinder(static_cast<float>(spec.radius), static_cast<float>(spec.height), 32);
    case MeshKind::axes: return math::axes_mesh(spec.length, std::max(0.005, spec.length / 100));
    case MeshKind::surface: {
        const auto height = math::function2_of(spec.data);
        if (!height) return std::unexpected(height.error().where);
        return mlibs::geom::surface([&](float x, float z) { return static_cast<float>((*height)(x, z)); }, {static_cast<float>(spec.x.from), static_cast<float>(spec.x.to)},
                                    {static_cast<float>(spec.z.from), static_cast<float>(spec.z.to)}, static_cast<std::uint32_t>(spec.cells),
                                    static_cast<std::uint32_t>(spec.cells));
    }
    case MeshKind::gltf: break;
    }
    return std::unexpected(std::string("a glTF is read as its file's meshes"));
}
// Each node an instance (its id its place + 1; a glTF file's instances under a node of their own, ids from 65,536
// a node on), bound to the world object's part of the node's id; problems where they are.
std::expected<WorldScene, Problems> world_scene(const WorldSpec& world, const std::filesystem::path& directory) {
    WorldScene out;
    Problems problems;
    for (std::size_t index = 0; index < world.nodes.size(); ++index) {
        const NodeSpec& node = world.nodes[index];
        const std::string where = std::format("/world/nodes/{}/mesh", index);
        const auto id = static_cast<mrender::scene::Id>(index + 1);
        mrender::mesh::Material material{.base = point_of(linear_of(node.color)), .roughness = static_cast<float>(node.roughness), .metallic = static_cast<float>(node.metallic)};
        const auto material_at = static_cast<std::uint32_t>(out.materials.size());
        out.materials.push_back(material);
        if (node.mesh.kind == MeshKind::gltf) {
            // The file's instances placed within the node: an anchor that draws nothing, the node's own instance.
            auto imported = mrender::asset::gltf_file(directory / node.mesh.data, {.optimise = false, .base = static_cast<mrender::scene::Id>(index + 1) << 40});
            if (!imported) {
                problems.push_back({where, std::format("{}: {}", node.mesh.data, imported.error())});
                continue;
            }
            const auto mesh_base = static_cast<std::uint32_t>(out.meshes.size()), material_base = static_cast<std::uint32_t>(out.materials.size()),
                       texture_base = static_cast<std::uint32_t>(out.textures.size());
            for (auto& made : imported->meshes) out.meshes.push_back(std::move(made));
            for (auto made : imported->materials) {
                for (std::uint32_t* picture : {&made.texture, &made.surface, &made.normal, &made.glow, &made.shade})
                    if (*picture != 0xffffffffu) *picture += texture_base;
                out.materials.push_back(made);
            }
            for (auto& made : imported->textures) out.textures.push_back(std::move(made));
            auto anchor = mlibs::geom::clustered(mlibs::geom::box({0.001f, 0.001f, 0.001f}));
            out.meshes.push_back(std::move(*anchor));
            const auto anchor_mesh = static_cast<std::uint32_t>(out.meshes.size() - 1);
            if (auto added = out.scene.add({.id = id, .mesh = anchor_mesh, .material = material_at, .bounds = mlibs::geom::bounds(out.meshes.back().mesh), .hidden = true}); !added) {
                problems.push_back({where, "its instance was not added"});
                continue;
            }
            out.bindings.push_back({.part = node.id, .node = id});
            out.node_of[id] = node.id;
            for (std::size_t inner = 0; inner < imported->instances.size(); ++inner) {
                auto instance = imported->instances[inner];
                const auto rest = mlibs::math::decompose(instance.world).value_or(mlibs::math::Transform{});
                instance.mesh += mesh_base, instance.material += material_base;
                if (auto added = out.scene.add(instance); !added) {
                    problems.push_back({where, "an instance of the file was not added"});
                    break;
                }
                const std::string part = std::format("{}.{}", node.id, inner);
                out.bindings.push_back({.part = part, .node = instance.id, .rest = rest});
                out.node_of[instance.id] = node.id;
            }
            continue;
        }
        auto made = mesh_of(node.mesh);
        if (!made) {
            problems.push_back({where, made.error()});
            continue;
        }
        auto clustered = mlibs::geom::clustered(std::move(*made));
        if (!clustered) {
            problems.push_back({where, clustered.error()});
            continue;
        }
        out.meshes.push_back(std::move(*clustered));
        const auto mesh_at = static_cast<std::uint32_t>(out.meshes.size() - 1);
        if (auto added = out.scene.add({.id = id, .mesh = mesh_at, .material = material_at, .bounds = mlibs::geom::bounds(out.meshes.back().mesh)}); !added) {
            problems.push_back({where, "its instance was not added"});
            continue;
        }
        out.bindings.push_back({.part = node.id, .node = id, .material = material_at});
        out.node_of[id] = node.id;
    }
    const auto toward = point_of(world.light);
    if (auto added = out.scene.add(mrender::scene::Light{.id = 1, .toward = toward}); !added) problems.push_back({"/world/light", "the sun was not added"});
    if (!problems.empty()) return std::unexpected(std::move(problems));
    for (const auto& mesh : out.meshes) out.mesh_list.push_back(&mesh);
    for (const auto& texture : out.textures) out.texture_list.push_back(&texture);
    return out;
}

// The objects a step animates (a morph's target is not one).
void animated(const StepSpec& step, std::set<std::string>& out) {
    if (!step.object.empty()) out.insert(step.object);
    if (!step.with.empty()) out.insert(step.with);
    for (const auto& id : step.objects) out.insert(id);
    for (const auto& item : step.items) animated(item, out);
}
// The camera at `time`: its first pose, then each course from its start on (the latest started governs).
template <class Steps>
CameraPose pose_at(const CameraPose& first, const Steps& steps, seconds time) {
    CameraPose pose = first;
    for (const auto& step : steps)
        if (time.count() >= step.start) pose = step.course.value(seconds(time.count() - step.start));
    return pose;
}
void camera_steps(const StepSpec& step, std::vector<const StepSpec*>& out) {
    if (step.kind == StepKind::camera_orbit || step.kind == StepKind::camera_dolly || step.kind == StepKind::camera_look) out.push_back(&step);
    for (const auto& item : step.items) camera_steps(item, out);
}
void world_steps(const StepSpec& step, std::map<std::string, std::string>& out) {
    if (!step.node.empty()) out[step.where] = step.node;
    for (const auto& item : step.items) world_steps(item, out);
}
void morphs(const StepSpec& step, std::vector<const StepSpec*>& out) {
    if (step.kind == StepKind::morph) out.push_back(&step);
    for (const auto& item : step.items) morphs(item, out);
}
void dropped(const StepSpec& step, std::set<std::string>& out) {
    if (step.kind == StepKind::drop || step.kind == StepKind::drop_in) out.insert(step.object);
    for (const auto& item : step.items) dropped(item, out);
}

struct Builder {
    const Document& document;
    const std::map<std::string, ObjectRef>& refs;
    std::map<std::string, Rgba> fills;  // each object's fill as the steps so far leave it (fade_to keeps its colour)
    Problems problems;
    std::optional<ObjectRef> world;     // the world's object: a part a node

    ObjectRef ref(const std::string& id) const { return refs.at(id); }

    anim::BoundAnimation timed(anim::BoundAnimation animation, const StepSpec& step) const {
        if (step.spring) return animation.spring(*step.spring);
        return animation.duration(step.duration.value_or(seconds(0.5))).easing(step.ease.value_or(ease::in_out_cubic));
    }
    // A recipe's options: the step's timing where it says, the recipe's own otherwise; the object's one part.
    anim::RecipeOptions recipe(const StepSpec& step) const { return {.duration = step.duration, .easing = step.ease, .part = "shape"}; }
    anim::RecipeOptions feedback(const StepSpec& step) const {
        anim::RecipeOptions options;
        if (step.duration) options.duration = *step.duration;
        if (step.ease) options.easing = *step.ease;
        return options;
    }
    std::vector<Program> all(const std::vector<StepSpec>& items) {
        std::vector<Program> out;
        for (const auto& item : items) out.push_back(program(item));
        return out;
    }
    // Each step under its JSON pointer (hanim::labelled): the plan read back
    // says which step of the document governs a moment (hanim at).
    Program program(const StepSpec& step) {
        Program made = unlabelled(step);
        return step.where.empty() || step.kind == StepKind::marker ? made : labelled(std::move(made), step.where);
    }
    Program unlabelled(const StepSpec& step) {
        switch (step.kind) {
        case StepKind::sequence: return sequence(std::span<const Program>(all(step.items)));
        case StepKind::parallel: return parallel(std::span<const Program>(all(step.items)));
        case StepKind::stagger: return stagger(step.step, std::span<const Program>(all(step.items)));
        case StepKind::wait: return wait(step.duration.value_or(seconds(0.5)));
        case StepKind::loop: return loop(program(step.items.front()), step.count, step.alternate);
        case StepKind::marker: return marker(step.name);
        case StepKind::move_to: return timed(anim::move_to(ref(step.object), step.vector), step);
        case StepKind::move_by: return timed(anim::move_by(ref(step.object), step.vector), step);
        case StepKind::rotate_to: return timed(anim::rotate_to(ref(step.object), step.number), step);
        case StepKind::rotate_by: return timed(anim::rotate_by(ref(step.object), step.number), step);
        case StepKind::scale_to: return timed(anim::scale_to(ref(step.object), step.vector), step);
        case StepKind::scale_by: return timed(anim::scale_by(ref(step.object), step.vector), step);
        case StepKind::fill_to:
            fills[step.object] = *step.color;
            return timed(anim::fill_to(ref(step.object), *step.color), step);
        case StepKind::fade_to: {
            Rgba color = fills.contains(step.object) ? fills[step.object] : Rgba{1, 1, 1, 1};
            color.a = static_cast<float>(step.number);
            fills[step.object] = color;
            return timed(anim::fill_to(ref(step.object), color), step);
        }
        case StepKind::morph: return timed(anim::morph(ref(step.object), ref(step.into)), step);
        case StepKind::drop: return anim::drop(part(ref(step.object), "shape"), step.vector, step.drop);
        case StepKind::pulse: return anim::pulse(ref(step.object), step.vector, feedback(step));
        case StepKind::shake: return anim::shake(ref(step.object), step.vector, feedback(step));
        case StepKind::wobble: return anim::wobble(ref(step.object), step.number, feedback(step));
        case StepKind::arc_to: return anim::arc_to(ref(step.object), step.vector, step.number, recipe(step));
        case StepKind::swap: return anim::swap(ref(step.object), ref(step.with), step.vector, step.number, recipe(step));
        default:
            // A recipe of hanim's library, by its name (its parameter and a loop's course as read).
            if (auto made = anim::recipe(step_name(step.kind), ref(step.object), {.number = step.number, .vector = step.vector, .period = step.period, .count = step.count},
                                         recipe(step)))
                return std::move(*made);
            break;
        case StepKind::place_to: return timed(anim::to(part(*world, step.node), ch::node_translation = step.point), step);
        case StepKind::turn_to: return timed(anim::to(part(*world, step.node), ch::node_rotation = step.turn), step);
        case StepKind::scale3_to: return timed(anim::to(part(*world, step.node), ch::node_scale = step.point), step);
        case StepKind::color3_to: return timed(anim::to(part(*world, step.node), ch::base_colour = linear_of(step.color.value_or(Rgba{1, 1, 1, 1}))), step);
        case StepKind::turn_through: return anim::turn_through(part(*world, step.node), step.turns, step.duration.value_or(seconds(1)));
        // The camera's course is the studio's (Studio::camera): the program holds its time.
        case StepKind::camera_orbit: return wait(step.duration.value_or(seconds(4)));
        case StepKind::camera_dolly:
        case StepKind::camera_look: return wait(step.duration.value_or(seconds(1.5)));
        case StepKind::reorder: {
            std::vector<ObjectInput> moving;
            for (const auto& id : step.objects) moving.emplace_back(ref(id));
            return anim::reorder(moving, step.offsets, step.step, recipe(step));
        }
        }
        return wait(seconds(0));
    }
};

// The box an object's geometry covers on the stage: each part's contours placed by its transform and its parents'.
std::pair<Vec2, Vec2> bounds_of(const FrameView& frame, std::size_t) {
    using Matrix = std::array<double, 6>;
    const auto compose = [](const Matrix& outer, const Matrix& inner) {
        return Matrix{outer[0] * inner[0] + outer[2] * inner[1], outer[1] * inner[0] + outer[3] * inner[1],
                      outer[0] * inner[2] + outer[2] * inner[3], outer[1] * inner[2] + outer[3] * inner[3],
                      outer[0] * inner[4] + outer[2] * inner[5] + outer[4], outer[1] * inner[4] + outer[3] * inner[5] + outer[5]};
    };
    std::vector<Matrix> world(frame.parts.size());
    Vec2 low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec2 high{-low.x, -low.y};
    for (std::size_t part = 0; part < frame.parts.size(); ++part) {
        const auto& info = frame.parts[part].info;
        const Matrix local = frame.parts[part].local.matrix();
        world[part] = info.parent < part ? compose(world[info.parent], local) : local;
        const Matrix& m = world[part];
        for (std::size_t contour = info.first_contour; contour < info.first_contour + info.contour_count && contour < frame.contours.size(); ++contour) {
            const auto& range = frame.contours[contour];
            for (std::size_t at = range.first_cubic; at < range.first_cubic + range.cubic_count && at < frame.cubics.size(); ++at)
                for (const double parameter : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                    const Vec2 point = frame.cubics[at].point(parameter);
                    const Vec2 placed{m[0] * point.x + m[2] * point.y + m[4], m[1] * point.x + m[3] * point.y + m[5]};
                    low = {std::min(low.x, placed.x), std::min(low.y, placed.y)};
                    high = {std::max(high.x, placed.x), std::max(high.y, placed.y)};
                }
        }
    }
    if (low.x > high.x) return {{}, {}};
    return {low, high};
}

// The first step each object takes, in the document's order.
void first_steps(const StepSpec& step, std::map<std::string, StepKind>& out) {
    if (!step.object.empty()) out.try_emplace(step.object, step.kind);
    if (!step.with.empty()) out.try_emplace(step.with, step.kind);
    for (const auto& id : step.objects) out.try_emplace(id, step.kind);
    for (const auto& item : step.items) first_steps(item, out);
}
// The engine's default limits fit a document written by hand; a larger one (a generated scene of hundreds of
// objects) gets them in proportion to its program, so what a document can say is not capped by a host's default.
std::size_t nodes_of(const Program& program) {
    std::size_t count = 1;
    for (const Program& child : program.children()) count += nodes_of(child);
    return count;
}
ProgramLimits limits_for(const Program& program) {
    ProgramLimits limits;
    const std::size_t factor = (2 * nodes_of(program) + limits.max_nodes - 1) / limits.max_nodes;
    if (factor > 1)
        for (std::size_t* limit : {&limits.max_nodes, &limits.max_tracks, &limits.max_segments, &limits.max_total_parts, &limits.max_scopes,
                                   &limits.max_total_property_channels, &limits.max_total_route_segments})
            *limit *= factor;
    return limits;
}

bool entrance(StepKind kind) {
    const anim::RecipeInfo* recipe = anim::find_recipe(step_name(kind));
    return recipe && recipe->kind == anim::RecipeKind::entrance;
}

}  // namespace

struct Studio::Data {
    Document document;
    Engine engine;
    std::vector<ObjectRef> refs;          // the document's objects, in its order
    std::shared_ptr<meng::agent::control::Access> access;
    meng::agent::control::Invocation call;
    meng::agent::control::InvocationContext context;
    std::optional<control::Controller> controller;
    PreparedProgram plan;
    PlaybackRef playback;
    std::vector<Operation> operations;
    // Each object's track (none: it stands still unanimated), and from when it is on the stage:
    // an object whose first step is an entrance is not there before that entrance begins.
    std::vector<std::optional<std::size_t>> track_of;
    std::vector<double> enters_at;
    // Drawn object by object in the document's order (its z order), each segment bound once.
    std::map<std::size_t, vector_render::PreparedVector> bindings;
    mrender::CpuRenderer renderer;
    mrender::DisplayList list, recording;
    std::vector<mlibs::geom::Affine> world;
    std::vector<float> parameters;
    std::vector<mlibs::geom::Rect> layers;

    // The world: its scene, the object whose parts are its nodes, the camera's courses by their start.
    std::optional<WorldScene> stage;
    std::optional<scene::Binding> binding;
    ObjectRef world_object;
    std::optional<std::size_t> world_track;
    // The world's pass on a device (draw_world), made on the first device asked and kept with its meshes loaded.
    std::optional<mrender::mesh::gpu::Pass> device_pass;
    mlibs::rhi::Device* pass_device = nullptr;
    std::map<std::string, std::string> world_steps;  // a step's pointer → the node it moves
    struct CameraStep {
        double start = 0;
        CameraCourse course;
    };
    std::vector<CameraStep> cameras;
    CameraPose first_camera{};
    // The last render with the world: its targets, what the frame placed, the frame composed.
    mrender::mesh::Targets targets;
    scene::Applied applied;
    std::vector<std::uint32_t> world_objects;
    // The world's layer of that frame: the frame reads it again whenever a pixel is asked about, so it lives here.
    mrender::PictureLayer world_picture;
    mrender::CpuFrame composed;
    bool composed_last = false;

    [[nodiscard]] bool on_stage(std::size_t index, seconds time) const noexcept { return time.count() >= enters_at[index]; }

    explicit Data(Engine made) : engine(std::move(made)) {}

    template <class T>
    bool admitted(std::string_view name, const control::Reply<T>& reply) {
        operations.push_back({std::string(name), reply ? openas::Decision::run : reply.error().decision});
        return reply && reply->executed;
    }
    // The playback at `time`, sought through hanim.control.
    std::expected<void, Problems> seek(seconds time) {
        const seconds end = plan.duration();
        const seconds at = std::isfinite(end.count()) ? std::clamp(time, seconds(0), end) : std::max(time, seconds(0));
        if (!admitted("animation.seek", controller->seek(call, playback, at)))
            return std::unexpected(Problems{{"", std::format("seeking to {} s was refused or failed", at.count())}});
        return {};
    }
};

Studio::Studio(std::unique_ptr<Data> data) noexcept : data_(std::move(data)) {}
Studio::Studio(Studio&&) noexcept = default;
Studio& Studio::operator=(Studio&&) noexcept = default;
Studio::~Studio() = default;

std::expected<Studio, Problems> Studio::open(const Document& document) {
    auto engine = Engine::make();
    if (!engine) return std::unexpected(Problems{{"", "no engine: " + engine.error().text()}});
    auto data = std::make_unique<Data>(std::move(*engine));
    data->document = document;
    std::set<std::string> moving, falling;
    animated(document.program, moving);
    dropped(document.program, falling);
    Problems problems;
    std::map<std::string, ObjectRef> refs;
    std::map<std::string, Rgba> fills;
    // Formulas morphed into formulas are made as their match (hanim.math): the same parts at both ends, by structure.
    std::map<std::string, std::size_t> index_of;
    for (std::size_t index = 0; index < document.objects.size(); ++index) index_of.emplace(document.objects[index].id, index);
    std::map<std::string, ObjectDescription> matched;
    std::map<std::string, std::string> partner;
    std::vector<const StepSpec*> morph_steps;
    morphs(document.program, morph_steps);
    for (const StepSpec* step : morph_steps) {
        if (!index_of.contains(step->object) || !index_of.contains(step->into)) continue;
        const auto& from = document.objects[index_of.at(step->object)];
        const auto& into = document.objects[index_of.at(step->into)];
        const bool from_formula = from.shape.kind == ShapeKind::formula, into_formula = into.shape.kind == ShapeKind::formula;
        if (from_formula != into_formula) {
            problems.push_back({step->where, "a formula morphs into a formula (their terms correspond by structure), a shape into a shape"});
            continue;
        }
        if (!from_formula) continue;
        const auto taken = [&](const std::string& id, const std::string& other) { return partner.contains(id) && partner.at(id) != other; };
        if (taken(from.id, into.id) || taken(into.id, from.id)) {
            problems.push_back({step->where, "a formula morphs with one other formula: make a copy for another"});
            continue;
        }
        if (partner.contains(from.id)) continue;
        auto start = typeset_of(from), end = typeset_of(into);
        if (!start || !end) {
            problems.push_back({std::format("/objects/{}/shape", index_of.at(start ? into.id : from.id)), start ? end.error() : start.error()});
            continue;
        }
        auto pair = math::match(*start, *end);
        if (!pair) {
            problems.push_back({step->where, std::string(math::describe(pair.error().code).text)});
            continue;
        }
        partner[from.id] = into.id, partner[into.id] = from.id;
        matched[from.id] = std::move(pair->from);
        matched[into.id] = std::move(pair->to);
    }
    for (std::size_t index = 0; index < document.objects.size(); ++index) {
        const auto& spec = document.objects[index];
        const std::string where = std::format("/objects/{}", index);
        const Transform2D placed{.tx = spec.at.x, .ty = spec.at.y, .sx = spec.scale.x, .sy = spec.scale.y, .rotate = spec.rotation};
        if (spec.shape.kind == ShapeKind::formula || spec.shape.kind == ShapeKind::graph) {
            // Many parts: its root `shape` stands where the object does, the others inside it.
            std::expected<ObjectDescription, std::string> description = std::unexpected(std::string());
            if (const auto found = matched.find(spec.id); found != matched.end()) description = found->second;
            else if (spec.shape.kind == ShapeKind::graph) description = graph_of(spec);
            else description = typeset_of(spec).transform([](math::Typeset made) { return std::move(made.object); });
            if (!description) {
                problems.push_back({where + "/shape", description.error()});
                continue;
            }
            description->parts.front().local = placed;
            auto made = data->engine.create_object(*description);
            if (!made) {
                problems.push_back({where, std::string(describe(made.error()).name)});
                continue;
            }
            refs.emplace(spec.id, *made);
            data->refs.push_back(*made);
            if (spec.fill) fills.emplace(spec.id, *spec.fill);
            continue;
        }
        auto contour = contour_of(spec.shape);
        if (!contour) {
            problems.push_back({where + "/shape", contour.error()});
            continue;
        }
        // One part an object, the same id for all: a morph pairs parts by id.
        PartDescription part{.id = "shape", .local = placed, .contours = contour->first, .fill = spec.fill, .stroke = spec.stroke};
        if (falling.contains(spec.id)) part.deformers.push_back(deform::squash({0, contour->second}));
        auto made = data->engine.create_object({{std::move(part)}});
        if (!made) {
            problems.push_back({where, std::string(describe(made.error()).name)});
            continue;
        }
        refs.emplace(spec.id, *made);
        data->refs.push_back(*made);
        if (spec.fill) fills.emplace(spec.id, *spec.fill);
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    // The world: its scene, and an object whose parts are its nodes, each node's channels at its rest at once.
    std::vector<Program> world_start;
    if (document.world) {
        auto made = world_scene(*document.world, document.directory);
        if (!made) return std::unexpected(std::move(made.error()));
        data->stage = std::move(*made);
        auto binding = scene::Binding::make(data->stage->bindings);
        if (!binding) return std::unexpected(Problems{{"/world", binding.error().text()}});
        data->binding = std::move(*binding);
        ObjectDescription description{{PartDescription{.id = "world"}}};
        for (const auto& bound : data->stage->bindings) {
            const auto dot = bound.part.find('.');
            description.parts.push_back({.id = bound.part, .parent = dot == std::string::npos ? std::string("world") : bound.part.substr(0, dot)});
        }
        auto object = data->engine.create_object(description);
        if (!object) return std::unexpected(Problems{{"/world", std::string(describe(object.error()).name)}});
        data->world_object = *object;
        for (const NodeSpec& node : document.world->nodes)
            world_start.push_back(anim::to(part(*object, node.id), ch::node_translation = node.at, ch::node_rotation = node.rotation, ch::node_scale = node.scale,
                                           ch::base_colour = linear_of(node.color))
                                      .duration(seconds(0)));
        world_steps(document.program, data->world_steps);
        data->first_camera = {.eye = document.world->camera, .orientation = facing(document.world->camera, document.world->look),
                              .field_of_view = document.world->field_of_view};
    }
    // What stands still is held where it is, behind what moves; a hidden one is drawn only while it moves.
    Builder builder{document, refs, fills, {}, document.world ? std::optional<ObjectRef>(data->world_object) : std::nullopt};
    std::vector<Program> scene;
    for (const auto& spec : document.objects)
        if (!moving.contains(spec.id) && !spec.hidden)
            scene.push_back(anim::move_to(refs.at(spec.id), spec.at).duration(seconds(0)));
    scene.push_back(builder.program(document.program));
    Program program = scene.size() == 1 ? scene.front() : parallel(std::span<const Program>(scene));
    if (!world_start.empty()) program = sequence({parallel(std::span<const Program>(world_start)), program});

    namespace control_ns = meng::agent::control;
    data->access = std::make_shared<control_ns::Access>(control_ns::policy_for_profile("dev"));
    data->call = {.actor = {openas::Kind::agent, "hanim-studio", {}}, .access = data->access, .session = data->access->open_session()};
    data->controller.emplace(data->engine, data->access, data->context);
    const auto prepared = data->controller->prepare(data->call, program, limits_for(program));
    if (!data->admitted("animation.prepare", prepared) || !prepared->value)
        return std::unexpected(Problems{{"/program", prepared ? "it could not be prepared" : prepared.error().engine ? prepared.error().engine->text() : "refused"}});
    data->plan = *prepared->value;
    const auto played = data->controller->play(data->call, data->plan);
    if (!data->admitted("animation.play", played) || !played->value)
        return std::unexpected(Problems{{"/program", played && !played.error().engine ? "refused" : "it could not be played"}});
    data->playback = *played->value;
    if (!data->admitted("animation.pause", data->controller->pause(data->call, data->playback)))
        return std::unexpected(Problems{{"", "pausing was refused"}});
    const auto tracks = data->plan.tracks();
    if (data->stage)
        for (std::size_t track = 0; track < tracks.size(); ++track)
            if (tracks[track].object == data->world_object) data->world_track = track;
    // The camera's courses, each from the pose the one before leaves at its start.
    if (data->stage) {
        std::vector<const StepSpec*> steps;
        camera_steps(document.program, steps);
        std::vector<std::pair<double, const StepSpec*>> timed_steps;
        for (const StepSpec* step : steps)
            for (const ProgramNodeInfo& node : data->plan.nodes())
                if (node.label == step->where) timed_steps.push_back({node.start.count(), step});
        std::ranges::stable_sort(timed_steps, {}, &std::pair<double, const StepSpec*>::first);
        for (const auto& [start, step] : timed_steps) {
            const CameraPose from = pose_at(data->first_camera, data->cameras, seconds(start));
            const Ease easing = step->ease.value_or(ease::in_out_cubic);
            CameraCourse course = step->kind == StepKind::camera_orbit
                                      ? anim::camera::orbit(step->point, step->radius, {.from = step->from, .turn = step->around, .height = step->height,
                                                                                        .duration = step->duration.value_or(seconds(4)), .ease = easing,
                                                                                        .field_of_view = from.field_of_view})
                                  : step->kind == StepKind::camera_dolly
                                      ? anim::camera::dolly(from, step->point, step->distance, {.duration = step->duration.value_or(seconds(1.5)), .ease = easing, .keep_framing = step->keep_framing})
                                      : anim::camera::look_at(from, still(step->point), {.duration = step->duration.value_or(seconds(1.5)), .ease = easing});
            data->cameras.push_back({start, std::move(course)});
        }
    }
    data->track_of.assign(document.objects.size(), std::nullopt);
    data->enters_at.assign(document.objects.size(), -std::numeric_limits<double>::infinity());
    std::map<std::string, StepKind> first;
    first_steps(document.program, first);
    for (std::size_t index = 0; index < document.objects.size(); ++index)
        for (std::size_t track = 0; track < tracks.size(); ++track)
            if (tracks[track].object == data->refs[index]) {
                data->track_of[index] = track;
                if (const auto found = first.find(document.objects[index].id); found != first.end() && entrance(found->second))
                    data->enters_at[index] = data->plan.segments()[tracks[track].first_segment].start.count();
            }
    return Studio(std::move(data));
}

const Document& Studio::document() const noexcept { return data_->document; }
std::vector<Governing> Studio::at(seconds time, std::string_view object) const {
    const Data& data = *data_;
    const auto nodes = data.plan.nodes();
    const auto tracks = data.plan.tracks();
    // A track's object, by the document's order (track_of maps the other way).
    std::vector<std::string> track_object(tracks.size());
    for (std::size_t index = 0; index < data.track_of.size(); ++index)
        if (data.track_of[index] && *data.track_of[index] < track_object.size())
            track_object[*data.track_of[index]] = data.document.objects[index].id;
    std::vector<Governing> out;
    const double moment = time.count();
    for (std::size_t node = 0; node < nodes.size(); ++node) {
        const ProgramNodeInfo& info = nodes[node];
        if (info.label.empty()) continue;
        const double start = info.start.count(), end = start + info.duration.count();
        if (moment < start || moment > end) continue;
        Governing governing{.where = info.label, .start = start, .end = end, .progress = end > start ? (moment - start) / (end - start) : 1.0};
        for (std::size_t leaf = node; leaf < info.subtree_end; ++leaf) {
            const ProgramNodeInfo& leaf_info = nodes[leaf];
            if (leaf_info.track == invalid_program_index || leaf_info.track >= track_object.size()) continue;
            const double leaf_start = leaf_info.start.count(), leaf_end = leaf_start + leaf_info.duration.count();
            const std::string& moved = track_object[leaf_info.track];
            if (moment < leaf_start || moment > leaf_end || moved.empty()) continue;
            if (std::ranges::find(governing.objects, moved) == governing.objects.end()) governing.objects.push_back(moved);
        }
        // A step of the world's moves its node.
        for (std::size_t leaf = node; leaf < info.subtree_end; ++leaf)
            if (const auto found = data.world_steps.find(nodes[leaf].label); found != data.world_steps.end()) {
                const double leaf_start = nodes[leaf].start.count(), leaf_end = leaf_start + nodes[leaf].duration.count();
                if (moment >= leaf_start && moment <= leaf_end && std::ranges::find(governing.objects, found->second) == governing.objects.end())
                    governing.objects.push_back(found->second);
            }
        if (!object.empty() && std::ranges::find(governing.objects, object) == governing.objects.end()) continue;
        out.push_back(std::move(governing));
    }
    // Innermost first: a later node in preorder lies within the earlier ones that hold it.
    std::ranges::reverse(out);
    return out;
}

seconds Studio::duration() const noexcept { return data_->plan.duration(); }
const PreparedProgram& Studio::plan() const noexcept { return data_->plan; }
std::span<const ProgramMarker> Studio::markers() const noexcept { return data_->plan.markers(); }
std::span<const Operation> Studio::operations() const noexcept { return data_->operations; }

std::expected<std::vector<ObjectState>, Problems> Studio::state(seconds time) {
    if (auto sought = data_->seek(time); !sought) return std::unexpected(sought.error());
    const auto frame = data_->engine.program_frame(data_->playback);
    if (!frame) return std::unexpected(Problems{{"", frame.error().text()}});
    std::vector<ObjectState> states;
    for (std::size_t index = 0; index < data_->document.objects.size(); ++index) {
        ObjectState state{.id = data_->document.objects[index].id};
        const auto tracks = data_->plan.tracks();
        for (std::size_t track = 0; track < tracks.size(); ++track) {
            if (tracks[track].object != data_->refs[index] || !data_->on_stage(index, time)) continue;
            const FrameView& view = frame->scene.tracks[track].geometry;
            if (view.parts.empty()) break;
            const auto& local = view.parts[0].local;
            state.drawn = true;
            state.position = {local.tx, local.ty};
            state.scale = {local.sx, local.sy};
            state.rotation = local.rotate;
            state.fill = view.parts[0].fill;
            std::tie(state.low, state.high) = bounds_of(view, 0);
            // Its group opacity: the opacity effect's amount, when the segment it is in has one.
            const auto& track_view = frame->scene.tracks[track];
            if (track_view.segment_index < data_->plan.segments().size())
                for (const auto& effect : data_->plan.segments()[track_view.segment_index].effects.effects())
                    if (effect.id == "opacity" && effect.offset < track_view.effect_values.size()) state.opacity = track_view.effect_values[effect.offset];
        }
        states.push_back(std::move(state));
    }
    return states;
}

std::expected<const mrender::DisplayList*, Problems> Studio::display(seconds time) {
    if (auto sought = data_->seek(time); !sought) return std::unexpected(sought.error());
    const auto frame = data_->engine.program_frame(data_->playback);
    if (!frame) return std::unexpected(Problems{{"", frame.error().text()}});
    auto& d = *data_;
    d.list.clear();
    for (std::size_t index = 0; index < d.document.objects.size(); ++index) {
        if (!d.track_of[index] || !d.on_stage(index, time)) continue;
        const auto frame = d.engine.frame(d.playback, *d.track_of[index]);
        if (!frame || !frame->animation) return std::unexpected(Problems{{"", frame ? "no frame" : frame.error().text()}});
        auto bound = d.bindings.find(frame->segment_index);
        if (bound == d.bindings.end()) {
            auto made = frame->effects ? vector_render::PreparedVector::bind(*frame->animation, *frame->effects) : vector_render::PreparedVector::bind(*frame->animation);
            if (!made) return std::unexpected(Problems{{"", "it cannot be drawn: " + made.error().text()}});
            bound = d.bindings.emplace(frame->segment_index, std::move(*made)).first;
        }
        const auto needs = bound->second.requirements();
        d.world.resize(std::max(d.world.size(), needs.world_transforms));
        d.parameters.resize(std::max(d.parameters.size(), needs.backend_parameters));
        d.layers.resize(std::max(d.layers.size(), needs.effect_layers));
        // What it draws is its node (its index from 1): the object-id buffer, and so a pixel, says which object drew it.
        d.list.begin_node(static_cast<std::uint32_t>(index + 1));
        const auto recorded = bound->second.record(frame->geometry, frame->effect_values, d.list, {&d.recording, d.world, d.parameters, d.layers});
        if (!recorded) return std::unexpected(Problems{{"", "drawing failed: " + recorded.error().text()}});
        d.list.end_node();
    }
    return &d.list;
}

std::expected<void, Problems> Studio::render(seconds time, mrender::raster::Surface& surface) { return render(time, surface, Drawing{}); }

std::optional<std::size_t> Studio::object_at(int x, int y, int width) const {
    if (x < 0 || y < 0 || x >= width) return std::nullopt;
    std::uint32_t node = 0;
    if (data_->composed_last) {
        // The plane's objects are the frame's second layer.
        const auto source = data_->composed.at(x, y);
        if (source.layer != 1) return std::nullopt;
        node = source.object;
    } else {
        node = data_->renderer.object_at(x, y, width);
    }
    if (node == 0 || node > data_->document.objects.size()) return std::nullopt;
    return node - 1;
}

std::optional<Studio::WorldHit> Studio::world_at(int x, int y) const {
    const Data& d = *data_;
    if (!d.composed_last || !d.stage) return std::nullopt;
    const auto source = d.composed.at(x, y);
    if (source.layer != 0 || source.object == 0 || source.object > d.targets.draws.size()) return std::nullopt;
    const auto instance = d.targets.draws[source.object - 1].id;
    const auto found = d.stage->node_of.find(instance);
    if (found == d.stage->node_of.end()) return std::nullopt;
    WorldHit hit{.node = found->second, .channels = {}};
    // The channels of the node's own part (a glTF file's instance stands within it).
    for (const auto& bound : d.stage->bindings)
        if (bound.part == found->second)
            if (const auto* state = d.applied.source(bound.node)) hit.channels = state->channels;
    return hit;
}

CameraPose Studio::camera(seconds time) const { return pose_at(data_->first_camera, data_->cameras, time); }

std::expected<std::vector<Studio::NodePlace>, Problems> Studio::world_nodes(seconds time) {
    auto& d = *data_;
    if (!d.stage || !d.world_track) return std::vector<NodePlace>{};
    if (auto sought = d.seek(time); !sought) return std::unexpected(sought.error());
    const auto frame = d.engine.frame(d.playback, *d.world_track);
    if (!frame) return std::unexpected(Problems{{"/world", frame.error().text()}});
    auto applied = d.binding->apply(frame->geometry, d.stage->scene, d.stage->materials);
    if (!applied) return std::unexpected(Problems{{"/world", applied.error().text()}});
    std::vector<NodePlace> out;
    for (const NodeSpec& node : d.document.world->nodes)
        for (const auto& state : applied->nodes)
            if (state.part == node.id) out.push_back({node.id, state.world});
    return out;
}

std::expected<void, Problems> Studio::draw_world(seconds time, mlibs::rhi::Device& device, mlibs::rhi::Texture colour, mlibs::rhi::Texture depth,
                                                std::uint32_t width, std::uint32_t height) {
    auto& d = *data_;
    if (!d.stage) return std::unexpected(Problems{{"/world", "the document has no world: its plane is `display`'s"}});
    if (width == 0 || height == 0) return std::unexpected(Problems{{"", "a picture of no pixels"}});
    if (auto sought = d.seek(time); !sought) return std::unexpected(sought.error());
    if (!d.world_track) return std::unexpected(Problems{{"/world", "the world has no track"}});
    // The frame's node channels placed on the scene, seen from the camera: as `render` does for the reference.
    const auto frame = d.engine.frame(d.playback, *d.world_track);
    if (!frame) return std::unexpected(Problems{{"/world", frame.error().text()}});
    auto applied = d.binding->apply(frame->geometry, d.stage->scene, d.stage->materials);
    if (!applied) return std::unexpected(Problems{{"/world", applied.error().text()}});
    d.applied = std::move(*applied);
    const auto view = scene::view_of(camera(time), static_cast<float>(width) / static_cast<float>(height), 0.05f, 200.0f);
    mrender::scene::Extracted seen;
    mrender::scene::extract(d.stage->scene, view, seen);
    if (!d.device_pass || d.pass_device != &device) {
        d.device_pass.reset();
        auto made = mrender::mesh::gpu::Pass::make(device);
        if (!made) return std::unexpected(Problems{{"/world", std::format("the device's mesh pass: {}", made.error().message)}});
        if (auto loaded = made->load(d.stage->mesh_list); !loaded) return std::unexpected(Problems{{"/world", std::format("the meshes on the device: {}", loaded.error().message)}});
        if (!d.stage->texture_list.empty())
            if (auto loaded = made->load_textures(d.stage->texture_list); !loaded)
                return std::unexpected(Problems{{"/world", std::format("the pictures on the device: {}", loaded.error().message)}});
        d.device_pass = std::move(*made);
        d.pass_device = &device;
    }
    mlibs::rhi::CommandList list;
    d.device_pass->record(list, d.stage->scene, seen, view, d.stage->materials, colour, depth, width, height, {.background = point_of(linear_of(d.document.background))});
    if (auto submitted = device.submit(list); !submitted) return std::unexpected(Problems{{"/world", std::format("the device: {}", submitted.error().message)}});
    return {};
}

std::expected<void, Problems> Studio::render(seconds time, mrender::raster::Surface& surface, const Drawing& drawing) {
    const auto list = display(time);
    if (!list) return std::unexpected(list.error());
    auto& d = *data_;
    const auto& background = d.document.background;
    const mlibs::geom::Color behind{background.r, background.g, background.b, background.a};
    if (!d.stage) {
        d.composed_last = false;
        const auto report = d.renderer.render(**list, surface, {}, {.scale = drawing.scale, .object_ids = drawing.objects, .background = behind});
        if (report.invalid_paints || report.effects_skipped)
            return std::unexpected(Problems{{"", "the renderer skipped part of the frame"}});
        return {};
    }
    // The world at this moment: the frame's node channels placed on the scene, seen from the camera, drawn by the
    // mesh pass; the plane's objects over it, both composed by the frame (a pixel says which drew it).
    if (!d.world_track) return std::unexpected(Problems{{"/world", "the world has no track"}});
    const auto frame = d.engine.frame(d.playback, *d.world_track);
    if (!frame) return std::unexpected(Problems{{"/world", frame.error().text()}});
    auto applied = d.binding->apply(frame->geometry, d.stage->scene, d.stage->materials);
    if (!applied) return std::unexpected(Problems{{"/world", applied.error().text()}});
    d.applied = std::move(*applied);
    const int width = surface.width(), height = surface.height();
    const auto view = scene::view_of(camera(time), static_cast<float>(width) / static_cast<float>(height), 0.05f, 200.0f);
    mrender::scene::Extracted seen;
    mrender::scene::extract(d.stage->scene, view, seen);
    d.targets.resize(width, height);
    mrender::mesh::Pass pass;  // a pass of its own each time: a moment is drawn the same however it was reached
    pass.draw(d.stage->scene, seen, view, {.meshes = d.stage->mesh_list, .materials = d.stage->materials, .textures = d.stage->texture_list}, d.targets,
              {.background = point_of(linear_of(background))});
    mrender::mesh::objects(d.targets, d.world_objects);
    d.world_picture = {.rgba = d.targets.colour, .width = width, .height = height, .objects = d.world_objects};
    const std::array layers{mrender::FrameLayer{.name = "world", .picture = &d.world_picture},
                            mrender::FrameLayer{.name = "plane", .list = *list, .scale = drawing.scale, .object_ids = drawing.objects}};
    d.composed.render(layers, surface, {.background = behind});
    d.composed_last = true;
    return {};
}

}  // namespace hanim::studio
