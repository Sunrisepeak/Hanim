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
import mrender.film;  // mrender::mesh::AtMost, on how many threads work is shared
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
    auto document = hanim::document::read(text, studio::extensions());
    expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
    auto made = studio::Studio::open(*document);
    expect(fatal(made.has_value())) << (made ? "" : hanim::document::to_text(made.error()));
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
        expect(props.front().contains(R"("name":"rotation","type":"rotation","value":null)")) << props.front();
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
        // Asked for that alone, nothing is lit, and every pixel is the same one's.
        const auto owners = [&] {
            std::vector<std::string> out;
            for (int down = 0; down < 300; ++down)
                for (int across = 0; across < 480; ++across) {
                    const auto object = stage.object_at(across, down, 480);
                    const auto world = stage.world_at(across, down);
                    out.push_back(object ? std::format("{}", *object) : world ? world->node : std::string());
                }
            return out;
        };
        const auto lit = owners();
        expect(fatal(stage.render(seconds(1.0), surface, {.scale = 1, .objects = true, .unlit = true}).has_value()));
        expect(owners() == lit);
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
        auto document = hanim::document::read(R"({"version": 1, "size": [200, 200], "objects": [],
            "world": {"camera": {"at": [0, 0.5, 3], "look": [0, 0.5, 0]}, "nodes": [{"id": "sign", "mesh": {"gltf": "square.gltf"}}]},
            "program": {"do": "place_to", "node": "sign", "to": [0.3, 0, 0], "duration": 1}})", studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        document->directory = directory;
        auto made = studio::Studio::open(*document);
        expect(fatal(made.has_value())) << (made ? "" : hanim::document::to_text(made.error()));
        mrender::raster::Surface surface(200, 200);
        expect(fatal(made->render(seconds(0.5), surface, {.scale = 1, .objects = true}).has_value()));
        const auto hit = made->world_at(100 + 10, 100);
        expect(hit.has_value() && hit->node == "sign" && std::ranges::contains(hit->channels, std::string("node.translation"))) << (hit ? hit->node : "nothing");
        // One that glows gives off light of its colour from all of its file, in the dark too, and in the colour a step gives it.
        auto dark = hanim::document::read(R"({"version": 1, "size": [200, 200], "background": "#000000", "objects": [],
            "world": {"camera": {"at": [0, 0.5, 3], "look": [0, 0.5, 0]}, "light": {"toward": [0, 0, -1], "strength": 0}, "ambient": "#000000",
                "nodes": [{"id": "sign", "mesh": {"gltf": "square.gltf"}, "color": "#ff0000", "glow": 0.5}]},
            "program": {"do": "color3_to", "node": "sign", "to": "#0000ff", "duration": 1, "ease": "linear"}})", studio::extensions());
        expect(fatal(dark.has_value())) << (dark ? "" : hanim::document::to_text(dark.error()));
        dark->directory = directory;
        auto glowing = studio::Studio::open(*dark);
        expect(fatal(glowing.has_value())) << (glowing ? "" : hanim::document::to_text(glowing.error()));
        const auto middle = [&](double at) {
            expect(fatal(glowing->render(seconds(at), surface).has_value()));
            return surface.at(100, 100);
        };
        const auto first = middle(0), last = middle(1);
        expect(first.r > 100 && first.g < 5 && first.b < 5 && last.b > 100 && last.r < 5) << first.r << first.g << first.b << "then" << last.r << last.g << last.b;
        document->directory = temp_dir() / "nowhere";
        const auto missing = studio::Studio::open(*document);
        expect(!missing && hanim::document::to_text(missing.error()).contains("/world/nodes/0/mesh")) << (missing ? "opened" : hanim::document::to_text(missing.error()));
    };

    "words and outlines stand in space, as thick as they are asked, and stay sharp however near"_test = [] {
        // A frame 2 wide and high about a hole 1 wide, its lower edge on the ground, half a unit thick, back at z = 0.
        auto stage = opened(R"json({"version": 1, "size": [480, 300], "background": "#000000", "objects": [], "world": {
            "camera": {"at": [0, 1, 6], "look": [0, 1, 0], "fov": 40}, "light": [0, 0, -1], "nodes": [
              {"id": "frame", "mesh": {"plate": {"path": "M-100 0V-200H100V0Z M-50 -50H50V-150H-50Z", "thickness": 0.5, "unit": 0.01}}, "color": "#ffffff"},
              {"id": "word", "mesh": {"text": {"text": "I", "size": 2, "weight": 800, "thickness": 0.4}}, "color": "#ff0000", "roughness": 1, "at": [2, 0, 0]}]},
            "program": {"do": "wait", "duration": 1}})json");
        mrender::raster::Surface surface(480, 300);
        expect(fatal(stage.render(seconds(0), surface).has_value()));
        const auto at = [&](double x, double y, double z) {
            const double scale = 150 / std::tan(20 * std::numbers::pi / 180) / (6 - z);
            return surface.row(static_cast<int>(std::lround(150 - (y - 1) * scale)))[static_cast<int>(std::lround(240 + x * scale))];
        };
        expect(at(-0.75, 1, 0.5).r > 200) << "its side";
        expect(at(0, 1.75, 0.5).r > 200) << "above the hole";
        expect(at(0, 1, 0).r < 30) << "the hole";
        expect(at(0, 2.1, 0.5).r < 30 && at(0, -0.1, 0.5).r < 30) << "no higher than drawn, and standing on the ground";
        expect(at(2, 0.1, 0.4).r > 150 && at(2, 0.1, 0.4).g < 60) << "a word stands on its baseline";
        expect(at(2, 1.35, 0.4).r > 150 && at(2, 1.55, 0.4).r < 30) << "as high as its capitals: 0.727 of its size";
        const auto refused = [](std::string_view mesh) {
            const auto read = hanim::document::read(std::format(R"json({{"version": 1, "objects": [], "world": {{"nodes": [{{"id": "a", "mesh": {}}}]}}, "program": {{"do": "wait", "duration": 1}}}})json", mesh), studio::extensions());
            return read ? std::string() : hanim::document::to_text(read.error());
        };
        expect(refused(R"({"plate": {"path": "M0 0 L"}})").contains("/world/nodes/0/mesh/plate/path"));
        expect(refused(R"({"text": {"size": 2}})").contains("words in space are"));
    };

    "what stands between a light and the ground keeps the light from it; a lamp's own ball does not"_test = [] {
        const auto lit = [](bool shadows, std::string_view light, std::string_view lamp) {
            auto stage = opened(std::format(R"json({{"version": 1, "size": [480, 300], "background": "#000000", "objects": [], "world": {{
                "camera": {{"at": [0, 6, 0.01], "look": [0, 0, 0], "fov": 40}}, "light": {}, "ambient": "#000000", "shadows": {}, "nodes": [
                  {{"id": "ground", "mesh": {{"box": [10, 0.1, 10]}}, "color": "#ffffff", "at": [0, -0.05, 0]}},
                  {{"id": "roof", "mesh": {{"box": [1, 0.1, 1]}}, "color": "#ffffff", "at": [-1, 1, 0]}}{}]}},
                "program": {{"do": "wait", "duration": 1}}}})json", light, shadows, lamp));
            mrender::raster::Surface surface(480, 300);
            expect(fatal(stage.render(seconds(0), surface).has_value()));
            const double scale = 150 / std::tan(20 * std::numbers::pi / 180) / 6;
            const auto ground = [&](double x) { return static_cast<int>(surface.row(150)[static_cast<int>(std::lround(240 + x * scale))].r); };
            return std::array{ground(0), ground(1.6)};  // where the roof's shadow falls, and away from it
        };
        const std::string_view sun = R"({"toward": [1, -1, 0], "color": "#ffffff", "strength": 1})";
        const auto open = lit(false, sun, ""), shaded = lit(true, sun, "");
        expect(open[0] > 100 && std::abs(open[0] - open[1]) < 6) << open[0] << open[1];
        expect(shaded[0] < 8 && std::abs(shaded[1] - open[1]) < 6) << shaded[0] << shaded[1];
        const auto lamp = lit(true, R"({"toward": [0, -1, 0], "strength": 0})", R"(, {"id": "lamp", "mesh": {"sphere": 0.1}, "color": "#ffffff", "glow": 3, "reach": 6, "at": [-2, 2, 0]})");
        expect(lamp[0] < 8 && lamp[1] > 12) << lamp[0] << lamp[1];
    };

    "what gives off light gives it off in the colour it has now"_test = [] {
        auto stage = opened(R"json({"version": 1, "size": [480, 300], "background": "#000000", "objects": [], "world": {
            "camera": {"at": [0, 0, 4], "look": [0, 0, 0], "fov": 40}, "light": {"strength": 0}, "ambient": "#000000", "nodes": [{"id": "ball", "mesh": {"sphere": 0.6}, "color": "#200000", "glow": 1}]},
            "program": {"do": "color3_to", "node": "ball", "to": "#00c000", "duration": 1}})json");
        mrender::raster::Surface surface(480, 300);
        expect(fatal(stage.render(seconds(0), surface).has_value()));
        expect(surface.row(150)[240].r > surface.row(150)[240].g);
        expect(fatal(stage.render(seconds(1), surface).has_value()));
        expect(surface.row(150)[240].g > 120 && surface.row(150)[240].r < 30) << static_cast<int>(surface.row(150)[240].g);
    };

    "a document written as code: evaluated with what it imports, the same document as its JSON; what it is not is said"_test = [] {
        const auto directory = temp_dir() / "world-code";
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        const auto write = [&](std::string_view name, std::string_view text) { expect(mcpplibs::os::fs::write_atomic(directory / name, text).has_value()); };
        write("stage.ts", R"(import type { WorldNode } from "hanim";
export const balls = (count: number): WorldNode[] => Array.from({ length: count }, (_, index) => ({ id: `ball-${index}`, mesh: { sphere: 0.2 }, at: [index, 0, 0] }));
)");
        write("three.ts", R"(import { animation } from "hanim";
import { balls } from "./stage";
export const row = (count: number) => animation({ size: [320, 200], objects: [], world: { nodes: balls(count) }, program: { do: "wait", duration: 1 } });
export const pair = row(2);
export default row(3);
)");
        write("other.ts", R"(export default { kind: "timeline", format: "timeline@1", value: { name: "a" } };
)");
        const auto address = [&](std::string_view name) { return mcpplibs::os::fs::utf8(directory / name); };
        const auto three = studio::Studio::written(address("three.ts"));
        expect(fatal(three.has_value())) << (three ? "" : three.error());
        const auto read = hanim::document::read(three->text, studio::extensions());
        expect(fatal(read.has_value())) << (read ? "" : hanim::document::to_text(read.error()));
        expect(read->world->nodes.size() == 3 && read->world->nodes[2].id == "ball-2" && read->world->nodes[2].at.x == 2 && read->width == 320);
        const auto pair = studio::Studio::written(address("three.ts#pair"));
        expect(pair && hanim::document::read(pair->text, studio::extensions())->world->nodes.size() == 2) << "the export named";
        const auto none = studio::Studio::written(address("three.ts#trio"));
        expect(!none && none.error().contains("default, pair")) << "what the module does export";
        const auto other = studio::Studio::written(address("other.ts"));
        expect(!other && other.error().contains("is a timeline"));
        expect(!hanim::document::read(R"({"$format": "animation@2", "animation": {}})", studio::extensions()).has_value());
    };

    // A sea that moves, a figure of points, a cloud sent to another form and then thrown out: each kind of work a frame's points
    // are, at the three moments of an open shutter, lit by a lamp.
    "a frame's points and its picture are the same bytes on one thread, two and eight"_test = [] {
        constexpr std::string_view text = R"json({
          "version": 1, "size": [240, 150], "background": "#04050c", "objects": [],
          "look": { "shutter": { "angle": 180, "samples": 3 } },
          "world": {
            "camera": { "at": [3, 2, 5], "look": [0, 0.8, 0], "fov": 40 },
            "nodes": [
              { "id": "figure", "mesh": { "gltf": "mannequin.glb" }, "at": [-1, 0, 0], "hidden": true, "character": { "plays": [ { "clip": "idle" } ] } },
              { "id": "lamp", "mesh": { "sphere": 0.05 }, "color": "#ff8a3d", "glow": 3, "reach": 8, "at": [1, 2, 1] },
              { "id": "sea", "color": "#ffffff", "mesh": { "cloud": { "count": 20000, "size": 0.03, "light": 0.3, "form": { "surface": { "y": "0.05*sin(1.3*(x+0.4*t))", "x": [-5, 5], "z": [-5, 2] } } } } },
              { "id": "grains", "color": "#ffffff", "mesh": { "cloud": { "count": 9000, "size": 0.02, "light": 0.4, "form": { "character": "figure" } } } },
              { "id": "ball", "color": "#ffffff", "at": [1, 1, 0], "mesh": { "cloud": { "count": 6000, "size": 0.02, "light": 0.5, "form": { "sphere": 0.6 } } } }
            ]
          },
          "program": { "do": "parallel", "items": [
            { "do": "camera_orbit", "around": { "node": "figure" }, "radius": 5, "turn": 60, "height": 2, "duration": 4 },
            { "do": "sequence", "items": [
              { "do": "flow_to", "node": "ball", "form": { "torus": [0.7, 0.2] }, "swirl": 1, "duration": 1 },
              { "do": "burst", "node": "ball", "from": "figure", "duration": 1.5 }
            ] }
          ] }
        })json";
        auto stage = studio::Studio::open(text, examples);
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        struct Seen {
            std::vector<std::vector<std::byte>> pictures;
            std::vector<float>                  boxes;
        };
        const auto with = [&](unsigned threads) {
            const mrender::mesh::AtMost most(threads);
            Seen seen;
            // While the ball flows, and while it is thrown out.
            for (const double time : {0.6, 1.7}) {
                mrender::raster::Surface surface(240, 150);
                expect(fatal(stage->render(seconds(time), surface).has_value()));
                const auto bytes = std::as_bytes(surface.pixels());
                seen.pictures.emplace_back(bytes.begin(), bytes.end());
                const auto boxes = stage->cloud_boxes(seconds(time), 240, 150);
                expect(fatal(boxes.has_value()));
                for (const auto& box : *boxes) seen.boxes.insert(seen.boxes.end(), {box.left, box.top, box.right, box.bottom});
            }
            return seen;
        };
        const Seen one = with(1), two = with(2), eight = with(8);
        expect(one.boxes.size() >= 2u * 2u * 4u) << one.boxes.size() << " numbers of the clouds' places";
        expect(one.pictures == two.pictures) << "two threads";
        expect(one.pictures == eight.pictures) << "eight threads";
        expect(one.boxes == two.boxes && one.boxes == eight.boxes);
    };

    "a world's problems where they are"_test = [] {
        const auto wrong = hanim::document::read(R"({"version": 1, "objects": [], "world": {"nodes": [{"id": "a", "mesh": {"cone": 1}}, {"id": "a", "mesh": {"surface": {"y": "sin(x"}}}]},
            "program": {"do": "turn_to", "node": "b", "to": [0, 0, 0, 0]}})", studio::extensions());
        expect(fatal(!wrong.has_value()));
        const auto text = hanim::document::to_text(wrong.error());
        expect(text.contains("/world/nodes/0/mesh/cone") && text.contains("/world/nodes/1/id") && text.contains("/world/nodes/1/mesh/surface/y") &&
               text.contains("/program/node") && text.contains("/program/to")) << text;
        expect(!hanim::document::read(R"({"version": 1, "objects": [], "program": {"do": "wait", "duration": 1}})", studio::extensions()).has_value()) << "no world: objects still needed";
    };
}};
