// Characters in a document's world (the plan's DS5, its three-dimensional part): a skinned glTF file's figure plays its
// clips, turns its joints by keys, looks at one node and reaches for it as both move; its pose the same bytes however a
// moment is reached, on the reference and on a device; its joints and what it does design nodes, a joint keyed at a
// moment as one change taken back to the byte; what a document asks of a file that has it not refused where it is.
import std;
import hanim.studio;
import mlibs.hash;
import mlibs.json;
import mlibs.math;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace studio = hanim::studio;
using hanim::seconds;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";
constexpr std::string_view file_name = "character-reach.animation.xdef.json";

std::string read_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

struct Project {
    std::filesystem::path directory, document;
    explicit Project(std::string_view name) : directory(temp_dir() / std::format("character-{}", name)), document(directory / file_name) {
        std::error_code error;
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory), error);
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
        std::filesystem::copy_file(mcpplibs::os::fs::extended(examples / file_name), mcpplibs::os::fs::extended(document));
        std::filesystem::copy_file(mcpplibs::os::fs::extended(examples / "mannequin.glb"), mcpplibs::os::fs::extended(directory / "mannequin.glb"));
    }
};
std::expected<studio::Studio, hanim::document::Problems> opened(std::string_view text) {
    auto document = hanim::document::read(text, studio::extensions());
    if (!document) return std::unexpected(document.error());
    document->directory = examples;
    return studio::Studio::open(*document);
}
std::uint64_t picture(studio::Studio& stage, double time) {
    mrender::raster::Surface surface(480, 300);
    expect(fatal(stage.render(seconds(time), surface).has_value()));
    mlibs::hash::Fnv1a hash;
    for (const auto byte : surface.bytes()) hash.le(static_cast<std::uint8_t>(byte), 1);
    return hash.value();
}
const studio::Studio::CharacterState::Joint& joint(const studio::Studio::CharacterState& state, std::string_view name) { return *std::ranges::find(state.joints, name, &studio::Studio::CharacterState::Joint::name); }

struct Answered {
    std::string data, error;
};
Answered ask(agent::Session& session, std::string_view line) {
    Answered out;
    session.request(line, [&](std::string_view record) {
        const auto parsed = mlibs::json::Document::parse(record, "record");
        if (parsed && parsed->root()["kind"].text() == "data") out.data = parsed->root()["data"].dump();
        if (parsed && parsed->root()["kind"].text() == "error") out.error = parsed->root()["text"].text().value_or("?");
    });
    return out;
}

}  // namespace

UTest cases{"hanim.studio.character", [] {

    "a figure walks in, watches a ball and points at it as both move; the same bytes whatever order the moments are asked in"_test = [] {
        auto stage = opened(read_text(examples / file_name));
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        std::map<double, std::uint64_t> kept;
        for (const double time : {0.0, 0.6, 1.2, 1.8, 2.4, 3.0}) kept[time] = picture(*stage, time);
        std::set<std::uint64_t> different;
        for (const auto& [time, hash] : kept) different.insert(hash);
        expect(different.size() == kept.size()) << "each moment another picture";
        for (const double time : {2.4, 0.0, 3.0, 0.6, 1.8, 1.2}) expect(picture(*stage, time) == kept[time]) << time;
        // Its feet where the node is, its head toward the ball, its hand most of the way to it.
        for (const double time : {0.3, 1.6, 2.7}) {
            const auto states = stage->characters(seconds(time));
            expect(fatal(states.has_value() && states->size() == 1u));
            const auto& figure = states->front();
            const auto nodes = stage->world_nodes(seconds(time));
            const auto ball = std::ranges::find(*nodes, std::string("ball"), &studio::Studio::NodePlace::node)->world.translation;
            const auto head = joint(figure, "head").world;
            const mlibs::math::Vec3 ahead = rotate(head.rotation, mlibs::math::Vec3{0, 0, 1}), toward = mlibs::math::normalized(ball - head.translation);
            expect(figure.looks.front().off > 0 || mlibs::math::length(ahead - toward) < 0.002f) << time << ": " << mlibs::math::length(ahead - toward);
            const float apart = mlibs::math::length(joint(figure, "hand_r").world.translation - ball);
            expect(std::abs(apart - figure.reaches.front().off) < 1e-4) << "said as it is: " << apart << " and " << figure.reaches.front().off;
        }
    };

    "its joints and what it does are nodes with typed properties; read at a moment as the picture has them"_test = [] {
        const Project project("design");
        studio::Documents documents(project.directory);
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "you", {}}, .changes = std::make_shared<agent::Changes>()});
        const std::string sections = ask(session, R"({"op":"tree","at":"character-reach/world/figure"})").data;
        for (const char* section : {"joints", "plays", "turns", "looks", "reaches"}) expect(sections.contains(std::format("character-reach/world/figure/{}", section))) << sections;
        const std::string joints = ask(session, R"({"op":"tree","at":"character-reach/world/figure/joints"})").data;
        expect(joints.contains(R"("label":"hand_r ← forearm_r")")) << joints;
        const std::string play = ask(session, R"({"op":"props","at":"character-reach/world/figure/plays/1"})").data;
        expect(play.contains(R"("values":["idle","walk","run","wave"])") && play.contains(R"("name":"fade")")) << play;
        const std::string reach = ask(session, R"({"op":"props","at":"character-reach/world/figure/reaches/point"})").data;
        expect(reach.contains(R"("type":"reference","value":"ball")")) << reach;
        const Answered read = ask(session, R"({"op":"document.character","node":"character-reach/world/figure","time":2.7})");
        expect(read.data.contains(R"("clips":[{"duration":2,"name":"idle"})") || read.data.contains(R"("clips":[{"name":"idle")")) << read.data.substr(read.data.size() > 400 ? read.data.size() - 400 : 0) << read.error;
        expect(ask(session, R"({"op":"document.character","node":"character-reach/world/ball"})").error.contains("no character there"));
        // A command run alone: the document is the file of its name where it runs.
        const auto here = std::filesystem::current_path();
        std::filesystem::current_path(examples);
        studio::Documents alone;
        agent::SubjectSession command({&alone});
        expect(ask(command, R"({"op":"document.character","node":"character-reach/world/figure","time":2.7})").data == read.data);
        expect(ask(command, R"({"op":"document.character","node":"nothing/world/figure"})").error.contains("nothing.animation.xdef.json is not in the directory"));
        std::filesystem::current_path(here);
    };

    "a joint keyed at a moment: a key changed, one put in its place, a joint's first; toward a turn in the world; each taken back to the byte"_test = [] {
        const Project project("key");
        studio::Documents documents(project.directory);
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "you", {}}, .changes = std::make_shared<agent::Changes>()});
        const std::string before = read_text(project.document);
        const auto keyed = [&](std::string_view members) {
            const Answered made = ask(session, std::format(R"({{"op":"document.key","node":"character-reach/world/figure",{}}})", members));
            expect(made.error.empty()) << made.error;
            std::string now = read_text(project.document);
            expect(ask(session, R"({"op":"undo"})").error.empty() && read_text(project.document) == before) << "undone to the very bytes";
            return now;
        };
        // Half way by its smoothstep the spine is turned 9 of the 18 degrees; the key there says so and goes on by it.
        const std::string middle = keyed(R"("joint":"spine","time":1.6)");
        expect(middle.contains(R"({ "time": 1.6, "to": [0, -0.07846, 0, 0.99692], "ease": "smoothstep" })")) << middle;
        expect(keyed(R"("joint":"spine","time":2,"to":[0,0,0,1])").contains(R"("time": 2, "to": [0, 0, 0, 1])")) << "the key there, changed";
        expect(keyed(R"("joint":"chest","time":0.5,"by":{"axis":[1,0,0],"degrees":20})").contains(R"({ "joint": "chest", "keys": [{ "time": 0.5, "to": [0.17365, 0, 0, 0.98481] }] })")) << "a joint's first key";
        // Asked by how it is to be turned in the world, it is turned so there.
        const auto asked = ask(session, R"({"op":"document.key","node":"character-reach/world/figure","joint":"arm_l","time":2.5,"world":{"axis":[0,0,1],"degrees":35}})");
        expect(asked.error.empty()) << asked.error;
        auto stage = opened(read_text(project.document));
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto turned = joint(stage->characters(seconds(2.5))->front(), "arm_l").world.rotation;
        const auto wanted = mlibs::math::Quat::about({0, 0, 1}, 35 * std::numbers::pi_v<float> / 180);
        expect(std::abs(dot(turned, wanted)) > 0.99999f) << dot(turned, wanted);
        expect(ask(session, R"({"op":"undo"})").error.empty() && read_text(project.document) == before);
        expect(ask(session, R"({"op":"document.key","node":"character-reach/world/figure","joint":"tail","time":1})").error.contains("no joint `tail`"));
    };

    "a file's figure given its first things to do: its lists made with their first items and gone with them"_test = [] {
        const Project project("first");
        studio::Documents documents(project.directory);
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "you", {}}, .changes = std::make_shared<agent::Changes>()});
        expect(ask(session, R"({"op":"document.set","node":"character-reach/world/figure","property":"character","value":{}})").error.empty());
        const std::string before = read_text(project.document);
        const auto made = ask(session, R"({"op":"document.insert","node":"character-reach/world/figure/plays","value":{"clip":"run"}})");
        expect(made.error.empty()) << made.error;
        expect(read_text(project.document).contains(R"("plays": [{ "clip": "run" }])")) << read_text(project.document);
        const auto look = ask(session, R"({"op":"document.insert","node":"character-reach/world/figure/looks","value":{"name":"watch","joint":"head","at":"ball"}})");
        expect(look.error.empty()) << look.error;
        expect(ask(session, R"({"op":"undo"})").error.empty() && ask(session, R"({"op":"undo"})").error.empty() && read_text(project.document) == before);
    };

    "what a file has not, and what a character cannot do, are refused where they are asked"_test = [] {
        const std::string text = read_text(examples / file_name);
        const auto says = [&](std::string_view from, std::string_view to, std::string_view where, std::string_view what) {
            std::string changed = text;
            const auto at = changed.find(from);
            expect(fatal(at != std::string::npos)) << from;
            changed.replace(at, from.size(), to);
            const auto made = opened(changed);
            const std::string problems = made ? "opened" : hanim::document::to_text(made.error());
            expect(!made && problems.contains(where) && problems.contains(what)) << problems;
        };
        says(R"("clip": "walk")", R"("clip": "wlak")", "/world/nodes/2/character/plays/0/clip", "`walk`");
        says(R"("joint": "hand_r")", R"("joint": "hand")", "/world/nodes/2/character/reaches/0/joint", "no joint `hand`");
        says(R"("to": "ball", "mix")", R"("to": "bell", "mix")", "/world/nodes/2/character/reaches/0/to", "no node `bell`");
        says(R"("to": "ball", "mix")", R"("to": "figure", "mix")", "/world/nodes/2/character/reaches/0/to", "the character itself");
        says(R"("start": 1.2, "fade")", R"("start": -1, "fade")", "/world/nodes/2/character/plays/1/start", "outside");
        says(R"("mesh": { "sphere": 0.09 })", R"("mesh": { "sphere": 0.09 }, "character": {})", "/world/nodes/1/character", "a glTF file's");
    };
    "a figure goes where it is told, waving on its way, clips of another file among its own"_test = [] {
        const Project project("goes");
        // The other file: the mannequin with its walk under another name, so that only its clips say which file they are of.
        std::string other = read_text(examples / "mannequin.glb");
        const std::size_t at = other.find(R"("walk")");
        expect(fatal(at != std::string::npos));
        other.replace(at, 6, R"("limp")");
        std::ofstream(mcpplibs::os::fs::extended(project.directory / "other.glb"), std::ios::binary) << other;
        std::string text = read_text(examples / "character-walk.animation.xdef.json");
        const std::string_view gaits = R"("gaits": ["walk", "run"],)";
        text.replace(text.find(gaits), gaits.size(), R"("clips": ["other.glb"], "gaits": ["limp", "run"],)");
        auto document = hanim::document::read(text, studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        document->directory = project.directory;
        auto stage = studio::Studio::open(*document);
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        const auto hips_at = [&](double time) {
            const auto states = stage->characters(seconds(time));
            expect(fatal(states.has_value() && states->size() == 1u));
            return std::pair{joint(states->front(), "hips").world.translation, states->front().speed};
        };
        const auto [begun, standing] = hips_at(0.2);
        const auto [under_way, walking] = hips_at(1.5);
        const auto [there, stopped] = hips_at(5.9);
        expect(std::abs(begun.z + 2.4f) < 0.05f && standing == 0) << begun.z << " " << standing;
        expect(walking > 0.5 && under_way.z > begun.z + 0.3f) << walking << " " << under_way.z;
        expect(std::abs(there.x - 2.2f) < 0.05f && std::abs(there.z - 2.2f) < 0.05f && stopped == 0) << there.x << " " << there.z << " " << stopped;
        const auto states = stage->characters(seconds(1.5));
        expect(std::ranges::contains(states->front().clips, std::string("limp"), &studio::Studio::CharacterState::Clip::name));
        // Sought in any order, the same picture.
        const std::uint64_t first = picture(*stage, 2.7);
        (void)picture(*stage, 5.0), (void)picture(*stage, 0.0);
        expect(picture(*stage, 2.7) == first);
        // A step that moves a node that goes is refused.
        const std::string_view wait = R"({ "do": "wait", "duration": 6 })";
        std::string moved = read_text(examples / "character-walk.animation.xdef.json");
        moved.replace(moved.find(wait), wait.size(), R"({ "do": "place_to", "node": "figure", "to": [1, 0, 0], "duration": 1 })");
        const auto refused = hanim::document::read(moved, studio::extensions());
        expect(fatal(!refused.has_value()));
        expect(refused.error().front().text.contains("goes by its character's `goes`")) << refused.error().front().text;
    };
    "a node held at a hand goes with it, the other hand reaches for it, and no circle is let be"_test = [] {
        const Project project("held");
        std::string text = read_text(examples / "character-walk.animation.xdef.json");
        const std::string_view floor = R"({ "id": "floor", )";
        text.replace(text.find(floor), 0, R"({ "id": "lantern", "mesh": { "sphere": 0.05 }, "glow": 4, "reach": 3, "color": "#ffb060", "at": { "node": "figure", "joint": "hand_r", "plus": [0, 0.08, 0], "turned": true } },
      )");
        const std::string_view plays = R"("plays": [)";
        const std::string reaching = R"("reaches": [ { "name": "hold", "joint": "hand_l", "to": "lantern", "mix": 1 } ], )";
        text.insert(text.find(plays), reaching);
        auto document = hanim::document::read(text, studio::extensions());
        expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
        document->directory = project.directory;
        auto stage = studio::Studio::open(*document);
        expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
        for (const double time : {0.3, 1.6, 4.0}) {
            const auto states = stage->characters(seconds(time));
            const auto nodes = stage->world_nodes(seconds(time));
            const auto lantern = std::ranges::find(*nodes, std::string("lantern"), &studio::Studio::NodePlace::node)->world.translation;
            const auto hand = joint(states->front(), "hand_r").world;
            const mlibs::math::Vec3 held = hand.translation + rotate(hand.rotation, mlibs::math::Vec3{0, 0.08f, 0});
            expect(mlibs::math::length(lantern - held) < 1e-4f) << time << ": " << mlibs::math::length(lantern - held);
            // As near as its arm lets it: said as it is.
            const float apart = mlibs::math::length(joint(states->front(), "hand_l").world.translation - lantern);
            expect(std::abs(apart - states->front().reaches.front().off) < 1e-4f) << apart << " and " << states->front().reaches.front().off;
        }
        // The hand that holds it may not reach for it.
        std::string circle = text;
        circle.replace(circle.find(R"("joint": "hand_l", "to": "lantern")"), 34, R"("joint": "hand_r", "to": "lantern")");
        auto read = hanim::document::read(circle, studio::extensions());
        expect(fatal(read.has_value()));
        read->directory = project.directory;
        const auto refused = studio::Studio::open(*read);
        expect(fatal(!refused.has_value()));
        expect(refused.error().front().text.contains("holds")) << refused.error().front().text;
    };
    "a light thrown from one hand is caught by the other and set down where it is let go, the same sought backward"_test = [] {
        const Project project("thrown");
        const std::string text = read_text(examples / "throw-and-catch.animation.xdef.json");
        const auto opened = [&](const std::string& written) {
            auto document = hanim::document::read(written, studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            document->directory = project.directory;
            auto stage = studio::Studio::open(*document);
            expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
            return std::move(*stage);
        };
        studio::Studio stage = opened(text);
        const auto light = [&](double time) {
            const auto nodes = stage.world_nodes(seconds(time));
            return std::ranges::find(*nodes, std::string("light"), &studio::Studio::NodePlace::node)->world.translation;
        };
        // Where a hand has it: a little above the hand, in the hand's own axes.
        const auto in_hand = [&](std::string_view hand, double time) {
            const auto states = stage.characters(seconds(time));
            const auto at = joint(states->front(), hand).world;
            return at.translation + rotate(at.rotation, mlibs::math::Vec3{0, 0.06f, 0});
        };
        const auto near = [](const mlibs::math::Vec3& one, const mlibs::math::Vec3& other) { return mlibs::math::length(one - other) < 1e-4f; };
        for (const double time : {0.2, 1.0, 1.5}) expect(near(light(time), in_hand("hand_r", time))) << "in the right hand at " << time;
        expect(near(light(2.05), {0.0f, 2.0f, 0.45f})) << "at the top of its way";
        for (const double time : {2.6, 3.5, 4.5}) expect(near(light(time), in_hand("hand_l", time))) << "in the left hand at " << time;
        // Set down: from where the hand had it as it let go.
        const mlibs::math::Vec3 left = in_hand("hand_l", 4.5), rest{0.55f, 0.95f, 0.35f};
        expect(near(light(4.725), (left + rest) * 0.5f)) << "half way from where it was let go";
        expect(near(light(5.6), rest) && mlibs::math::length(in_hand("hand_l", 5.6) - rest) > 0.01f) << "where it was set down, not in the hand";
        // Any moment in any order, the same bits.
        const std::array<double, 7> times{0.4, 1.7, 2.3, 3.0, 4.6, 4.9, 5.8};
        std::array<mlibs::math::Vec3, 7> forward;
        for (std::size_t index = 0; index < times.size(); ++index) forward[index] = light(times[index]);
        studio::Studio again = opened(text);
        std::swap(stage, again);
        for (std::size_t index = times.size(); index-- > 0;) {
            const mlibs::math::Vec3 back = light(times[index]);
            expect(back.x == forward[index].x && back.y == forward[index].y && back.z == forward[index].z) << "sought backward at " << times[index];
        }
        // What cannot be, refused with why.
        const auto refused = [&](std::string_view from, std::string_view to, std::string_view saying) {
            std::string written = text;
            expect(fatal(written.find(from) != std::string::npos)) << from;
            written.replace(written.find(from), from.size(), to);
            auto document = hanim::document::read(written, studio::extensions());
            std::string said;
            if (!document) said = hanim::document::to_text(document.error());
            else {
                document->directory = project.directory;
                const auto made = studio::Studio::open(*document);
                expect(!made.has_value()) << to;
                if (!made) said = hanim::document::to_text(made.error());
            }
            expect(said.contains(saying)) << to << ": " << said;
        };
        refused(R"("plus": [0, 0.06, 0], "turned": true } },)", R"("plus": [0, 0.06, 0], "lag": 0.2 } },)", "`lag` is the camera's");
        refused(R"("joint": "hand_r", "plus": [0, 0.06, 0])", R"("joint": "tail", "plus": [0, 0.06, 0])", "no joint `tail`");
        refused(R"("node": "figure", "joint": "hand_r",)", R"("node": "stand", "joint": "hand_r",)", "only a figure has joints");
        refused(R"("name": "catch", "joint": "hand_l", "to": [0.35, 1.2, 0.45])", R"("name": "catch", "joint": "hand_l", "to": "light")", "holds");
        refused(R"({ "do": "wait", "duration": 1.2 })", R"({ "do": "place_to", "node": "stand", "to": { "node": "light" } }, { "do": "place_to", "node": "light", "to": { "node": "stand" } })", "held by what it holds");
        refused(R"("duration": 0.45, "ease": "in_out_cubic" })", R"("spring": {} })", "not a spring");
    };
    "one that goes breathes where it stands, unless told not to; a hand with no fingers is refused"_test = [] {
        const Project project("breathes");
        const std::string text = read_text(examples / "character-walk.animation.xdef.json");
        const auto head_at = [&](const std::string& written, double time) {
            auto document = hanim::document::read(written, studio::extensions());
            expect(fatal(document.has_value())) << (document ? "" : hanim::document::to_text(document.error()));
            document->directory = examples;
            auto stage = studio::Studio::open(*document);
            expect(fatal(stage.has_value())) << (stage ? "" : hanim::document::to_text(stage.error()));
            const auto states = stage->characters(seconds(time));
            return joint(states->front(), "head").world.translation;
        };
        std::string held = text;
        const std::string_view gaits = R"("gaits": ["walk", "run"],)";
        held.replace(held.find(gaits), gaits.size(), R"("gaits": ["walk", "run"], "breath": 0,)");
        // Before it sets out it stands: with its breath it is not quite where it is without.
        const float apart = mlibs::math::length(head_at(text, 0.3) - head_at(held, 0.3));
        expect(apart > 0.001f && apart < 0.05f) << apart;
        std::string handed = text;
        handed.replace(handed.find(gaits), gaits.size(), R"("gaits": ["walk", "run"], "hands": [{ "hand": "hand_r", "curl": 0.8 }],)");
        auto document = hanim::document::read(handed, studio::extensions());
        expect(fatal(document.has_value()));
        document->directory = examples;
        const auto refused = studio::Studio::open(*document);
        expect(fatal(!refused.has_value()));
        expect(refused.error().front().text.contains("fingers")) << refused.error().front().text;
    };
}};
