// The world in documents (§25.5 T5; acceptance 19): a 3D stage of nodes behind the plane's objects — meshes made by
// code (a box, a sphere, a surface y = f(x, z), axes) or read from a glTF file beside the document — placed, turned
// (to a rotation, or through keys by squad), scaled and coloured by steps, seen by a camera that orbits. Its nodes
// are design nodes with typed properties (a rotation a quaternion); a moment is the same bytes however it is reached;
// slerp turns at an even angular speed, squad through keys keeps it across each key; a pixel names the node and the
// channels that put it there.
import std;
import hanim.studio;
import hanim.scene;
import mlibs.hash;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace studio = hanim::studio;
using hanim::seconds;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

std::filesystem::path fresh(std::string_view example) {
    static int made = 0;
    const auto directory = temp_dir() / std::format("world-{}", ++made);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / std::format("{}.animation.xdef.json", example), directory / std::format("{}.animation.xdef.json", example));
    return directory;
}
std::string read_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }
std::vector<std::string> asked(agent::Session& session, std::string_view line) {
    std::vector<std::string> out;
    session.request(line, [&](std::string_view record) { out.emplace_back(record); });
    return out;
}
studio::Studio opened(std::string_view text) {
    auto document = studio::read(text);
    expect(fatal(document.has_value())) << (document ? "" : studio::to_text(document.error()));
    auto made = studio::Studio::open(*document);
    expect(fatal(made.has_value())) << (made ? "" : studio::to_text(made.error()));
    return std::move(*made);
}
studio::Studio example() { return opened(read_text(examples / "world-orbit.animation.xdef.json")); }
std::uint64_t hash_at(studio::Studio& stage, double time) {
    mrender::raster::Surface surface(480, 300);
    expect(fatal(stage.render(seconds(time), surface).has_value()));
    mlibs::hash::Fnv1a hash;
    for (const auto byte : surface.bytes()) hash.le(static_cast<std::uint8_t>(byte), 1);
    return hash.value();
}
// The angle of the turn from one to the other, by its vector part (exact for small angles).
double angle(const hanim::Rotation& a, const hanim::Rotation& b) {
    const double x = double(a.w) * b.x - double(a.x) * b.w - double(a.y) * b.z + double(a.z) * b.y;
    const double y = double(a.w) * b.y + double(a.x) * b.z - double(a.y) * b.w - double(a.z) * b.x;
    const double z = double(a.w) * b.z - double(a.x) * b.y + double(a.y) * b.x - double(a.z) * b.w;
    const double w = double(a.w) * b.w + double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
    return 2 * std::atan2(std::sqrt(x * x + y * y + z * z), std::abs(w));
}
hanim::Rotation turn_of(studio::Studio& stage, std::string_view node, double time) {
    const auto nodes = stage.world_nodes(seconds(time));
    expect(fatal(nodes.has_value()));
    for (const auto& place : *nodes)
        if (place.node == node) return place.world.rotation;
    expect(fatal(false)) << "no node " << node;
    return {};
}
// Where a node's middle is on a 480 × 300 picture at `time`, by the camera's matrices.
std::pair<int, int> on_screen(studio::Studio& stage, std::string_view node, double time) {
    const auto nodes = stage.world_nodes(seconds(time));
    expect(fatal(nodes.has_value()));
    const auto view = hanim::scene::view_of(stage.camera(seconds(time)), 480.0f / 300.0f, 0.05f, 200.0f);
    for (const auto& place : *nodes)
        if (place.node == node) {
            const mlibs::math::Vec4 clip = view.projection * view.view * place.world.matrix() * mlibs::math::Vec4{0, 0, 0, 1};
            return {static_cast<int>((clip.x / clip.w * 0.5f + 0.5f) * 480), static_cast<int>((0.5f - clip.y / clip.w * 0.5f) * 300)};
        }
    expect(fatal(false)) << "no node " << node;
    return {};
}
// What other calls leave on the stack between a render and a question about its pixels: 64 KiB written over.
[[gnu::noinline]] void use_the_stack() {
    std::array<volatile std::uint8_t, 64 * 1024> bytes;
    for (auto& byte : bytes) byte = 0xa5;
}

}  // namespace

static UTest cases{"studio.world", [] {

    "the world is design nodes with typed properties; a rotation written as a quaternion turns the picture, and undo takes it back"_test = [] {
        const auto directory = fresh("world-orbit");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto top = asked(session, R"({"op":"tree","subject":"document","at":"world-orbit"})");
        expect(top.front().contains(R"("address":"world-orbit/world","kind":"world")")) << top.front();
        const auto nodes = asked(session, R"({"op":"tree","subject":"document","at":"world-orbit/world"})");
        expect(nodes.front().contains(R"j("address":"world-orbit/world/crate","kind":"node","label":"crate (box)")j") &&
               nodes.front().contains(R"j("label":"wave (surface)")j")) << nodes.front();
        const auto props = asked(session, R"({"op":"props","subject":"document","at":"world-orbit/world/crate"})");
        expect(props.front().contains(R"("name":"rotation","type":"rotation","value":[0,0,0,1])")) << props.front();
        const auto camera = asked(session, R"({"op":"props","subject":"document","at":"world-orbit/world"})");
        expect(camera.front().contains(R"("name":"camera/fov")") && camera.front().contains(R"("name":"light")")) << camera.front();
        const auto before = documents.preview({.at = "world-orbit", .time = 0, .scale = 1});
        expect(fatal(before.has_value())) << (before ? "" : before.error());
        const auto written = asked(session, R"({"op":"document.set","node":"world-orbit/world/ball","property":"rotation","value":[0,0.3826834,0,0.9238795]})");
        expect(written.back().contains("\"exitCode\":0")) << written.front();
        const auto moved = asked(session, R"({"op":"document.set","node":"world-orbit/world/crate","property":"at","value":[-0.6,0.2,0]})");
        expect(moved.back().contains("\"exitCode\":0")) << moved.front();
        const auto after = documents.preview({.at = "world-orbit", .time = 0, .scale = 1});
        expect(fatal(after.has_value()));
        expect(after->bytes != before->bytes) << "the crate moved in the picture";
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0") && asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(documents.preview({.at = "world-orbit", .time = 0, .scale = 1})->bytes == before->bytes) << "taken back: the same picture";
        const auto drawn = documents.drawn("world-orbit", 0);
        expect(drawn.has_value() && drawn->list && static_cast<bool>(drawn->world)) << "the plane's display list, with the world to draw under it on a device";
        const auto refused = asked(session, R"({"op":"document.set","node":"world-orbit/world/crate","property":"rotation","value":[0,0,0,0]})");
        expect(refused.front().contains("/world/nodes/2/rotation")) << refused.front();
    };

    "a moment is the same bytes however it is reached, and the world moves through the course (19)"_test = [] {
        auto stage = example();
        const std::array moments{2.0, 0.5, 3.0, 2.0, 1.25, 0.5, 3.0, 0.0};
        std::map<double, std::uint64_t> seen;
        for (const double moment : moments) {
            const auto hash = hash_at(stage, moment);
            if (const auto found = seen.find(moment); found != seen.end()) expect(eq(found->second, hash)) << "again at " << moment;
            else seen.emplace(moment, hash);
        }
        auto again = example();
        expect(eq(hash_at(again, 1.25), seen.at(1.25))) << "opened again: the same bytes";
        std::set<std::uint64_t> distinct;
        for (const auto& [moment, hash] : seen) distinct.insert(hash);
        expect(eq(distinct.size(), seen.size())) << "every moment a different picture";
        std::println("    moments 0, 0.5, 1.25, 2, 3: {:016x} {:016x} {:016x} {:016x} {:016x}", seen.at(0.0), seen.at(0.5), seen.at(1.25), seen.at(2.0), seen.at(3.0));
    };

    "turn_to is slerp at an even angular speed; turn_through keeps the speed across each key (19)"_test = [] {
        auto stage = opened(R"({"version": 1, "size": [160, 120], "objects": [],
            "world": {"nodes": [{"id": "box", "mesh": {"box": [1, 1, 1]}}, {"id": "top", "mesh": {"box": [1, 1, 1]}}]},
            "program": {"do": "parallel", "items": [
                {"do": "turn_to", "node": "box", "to": {"axis": [1, 1, 0], "degrees": 120}, "duration": 2, "ease": "linear"},
                {"do": "turn_through", "node": "top", "keys": [[0, 0, 0, 1], {"axis": [0, 1, 0], "degrees": 80}, {"axis": [1, 0, 0], "degrees": 50}, {"axis": [0, 0, 1], "degrees": -40}], "duration": 3}]}})");
        double least = 1e9, most = 0;
        for (int step = 0; step < 40; ++step) {
            const double speed = angle(turn_of(stage, "box", step / 20.0), turn_of(stage, "box", (step + 1) / 20.0)) * 20;
            least = std::min(least, speed), most = std::max(most, speed);
        }
        const double expected = 120 * std::numbers::pi / 180 / 2;
        expect(std::abs(least - expected) < 1e-3 && std::abs(most - expected) < 1e-3) << least << " … " << most << " rad/s, " << expected << " asked";
        const double h = 1e-3;
        for (const double key : {1.0, 2.0}) {
            const double before = angle(turn_of(stage, "top", key - h), turn_of(stage, "top", key)) / h;
            const double after = angle(turn_of(stage, "top", key), turn_of(stage, "top", key + h)) / h;
            std::println("    turn_through at {} s: {:.4f} | {:.4f} rad/s", key, before, after);
            expect(std::abs(before - after) < 0.01 * std::max(before, after)) << "C1 at " << key;
        }
    };

    "a pixel names the node and the channels that put it there, and the steps moving it then (19)"_test = [] {
        auto stage = example();
        mrender::raster::Surface surface(480, 300);
        expect(fatal(stage.render(seconds(1.0), surface, {.scale = 1, .objects = true}).has_value()));
        const auto [x, y] = on_screen(stage, "ball", 1.0);
        expect(fatal(stage.render(seconds(1.0), surface, {.scale = 1, .objects = true}).has_value()));
        use_the_stack();  // the frame's layers outlive the render that drew them (macOS read a dead one: SIGSEGV)
        const auto hit = stage.world_at(x, y);
        expect(fatal(hit.has_value())) << x << ", " << y;
        expect(hit->node == "ball" && std::ranges::contains(hit->channels, std::string("node.translation")) &&
               std::ranges::contains(hit->channels, std::string("material.base"))) << hit->node << " " << hit->channels.size();
        expect(!stage.object_at(x, y, 480).has_value()) << "no object of the plane there";
        const auto caption = stage.object_at(240, 282, 480);
        expect(caption.has_value() && eq(*caption, std::size_t{0})) << "the plane's caption over the world";
        // Through the designed subject: the node, then the step moving it at that moment.
        studio::Documents documents(fresh("world-orbit"));
        const auto said = documents.at("world-orbit", x, y, 1.0);
        expect(fatal(said.has_value()));
        expect(!said->empty() && said->front() == "world-orbit/world/ball" && std::ranges::contains(*said, std::string("world-orbit/program/1/0")))
            << (said->empty() ? "" : said->front()) << " " << said->size();
    };

    "a glTF file beside the document is a node: its instances within it, a pixel of it names the node"_test = [] {
        const auto directory = temp_dir() / "world-gltf";
        std::filesystem::create_directories(directory);
        std::ofstream(directory / "square.gltf")
            << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"translation":[0,0.5,0]}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],"materials":[{"pbrMetallicRoughness":{"baseColorFactor":[0.2,0.8,0.3,1]}}],"buffers":[{"byteLength":60,"uri":"data:application/octet-stream;base64,AAAAvwAAAL8AAAAAAAAAPwAAAL8AAAAAAAAAPwAAAD8AAAAAAAAAvwAAAD8AAAAAAAABAAIAAAACAAMA"}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":12}],"accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[-0.5,-0.5,0],"max":[0.5,0.5,0]},{"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}]})";
        auto document = studio::read(R"({"version": 1, "size": [200, 200], "objects": [],
            "world": {"camera": {"at": [0, 0.5, 3], "look": [0, 0.5, 0]}, "nodes": [{"id": "sign", "mesh": {"gltf": "square.gltf"}}]},
            "program": {"do": "place_to", "node": "sign", "to": [0.3, 0, 0], "duration": 1}})");
        expect(fatal(document.has_value())) << (document ? "" : studio::to_text(document.error()));
        document->directory = directory;
        auto made = studio::Studio::open(*document);
        expect(fatal(made.has_value())) << (made ? "" : studio::to_text(made.error()));
        mrender::raster::Surface surface(200, 200);
        expect(fatal(made->render(seconds(0.5), surface, {.scale = 1, .objects = true}).has_value()));
        const auto hit = made->world_at(100 + 10, 100);
        expect(hit.has_value() && hit->node == "sign" && std::ranges::contains(hit->channels, std::string("node.translation"))) << (hit ? hit->node : "nothing");
        document->directory = temp_dir() / "nowhere";
        const auto missing = studio::Studio::open(*document);
        expect(!missing && studio::to_text(missing.error()).contains("/world/nodes/0/mesh")) << (missing ? "opened" : studio::to_text(missing.error()));
    };

    "a world's problems where they are"_test = [] {
        const auto wrong = studio::read(R"({"version": 1, "objects": [], "world": {"nodes": [{"id": "a", "mesh": {"cone": 1}}, {"id": "a", "mesh": {"surface": {"y": "sin(x"}}}]},
            "program": {"do": "turn_to", "node": "b", "to": [0, 0, 0, 0]}})");
        expect(fatal(!wrong.has_value()));
        const auto text = studio::to_text(wrong.error());
        expect(text.contains("/world/nodes/0/mesh/cone") && text.contains("/world/nodes/1/id") && text.contains("/world/nodes/1/mesh/surface/y") &&
               text.contains("/program/node") && text.contains("/program/to")) << text;
        expect(!studio::read(R"({"version": 1, "objects": [], "program": {"do": "wait", "duration": 1}})").has_value()) << "no world: objects still needed";
    };
}};
