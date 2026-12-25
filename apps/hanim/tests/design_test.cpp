// hanim's animation documents as a designed subject (meng.agent.design@1; the plan's H1, H2): the design service's
// suite on a directory holding a copy of an example; edits spliced at a pointer, the rest of the text byte for byte
// and an edit's inverse giving it back; the same write by a node and by a file and pointer; a write the document
// would not read refused with nothing written; without a directory, the `hanim` command's subject is not designed.
import std;
import hanim.studio;
import openas;
import meng.agent.cts;
import meng.agent.documents;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.hash;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace contract = meng::agent::cts;
namespace studio = hanim::studio;
namespace documents = meng::agent::documents;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

// A directory of its own holding a copy of an example, made anew each time.
std::filesystem::path fresh(std::string_view example) {
    static int made = 0;
    const auto directory = temp_dir() / std::format("design-{}", ++made);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / std::format("{}.animation.xdef.json", example), directory / std::format("{}.animation.xdef.json", example));
    return directory;
}

// A project whose animation is made in code: one object a function of its makes, two written out with a line beside them,
// all given to another function of its.
std::filesystem::path made_in_code() {
    static int made = 0;
    const auto directory = temp_dir() / std::format("code-{}", ++made);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory / "src");
    std::ofstream(directory / "mcpp.toml", std::ios::binary) << "[package]\nnamespace = \"demo\"\nname = \"three\"\nversion = \"0.1.0\"\n\n"
                                                                "[package.metadata.openmui.entries]\nthree = \"src/three.ts#three\"\n";
    std::ofstream(directory / "src" / "three.ts", std::ios::binary) << R"(// Three dots in a row.
import { animation, type Animation } from "hanim";

const dot = (id: string, x: number) => ({ id, shape: { circle: 12 }, fill: "#c0c8e0", at: [x, 50] as [number, number] });
const row = (seconds: number, objects: Animation["objects"]): Animation => ({
  size: [200, 100],
  objects,
  program: { do: "wait", duration: seconds },
});

export const three = animation(row(1, [
  dot("one", 40),
  // the one in the middle
  { id: "two", shape: { circle: 12 }, fill: "#ff8a3d", at: [100, 50] },
  { id: "last", shape: { circle: 12 }, fill: "#3dd28a", at: [160, 50] },
]));
)";
    return directory;
}

// Two shots made in code: a dot of the first is as big as a name of its module says.
std::filesystem::path two_shots() {
    static int made = 0;
    const auto directory = temp_dir() / std::format("shots-{}", ++made);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory / "src");
    std::ofstream(directory / "mcpp.toml", std::ios::binary) << "[package]\nnamespace = \"demo\"\nname = \"shots\"\nversion = \"0.1.0\"\n\n"
                                                                "[package.metadata.openmui.entries]\none = \"src/one.ts#one\"\ntwo = \"src/two.ts#two\"\n";
    std::ofstream(directory / "src" / "one.ts", std::ios::binary) << R"(import { animation } from "hanim";

const R = 12;

export const one = animation({
  size: [200, 100],
  objects: [
    { id: "dot", shape: { circle: R }, fill: "#c0c8e0", at: [40, 50] },
    { id: "plain", shape: { circle: 8 }, fill: "#ff8a3d", at: [100, 50] },
  ],
  program: { do: "wait", duration: 1 },
});
)";
    std::ofstream(directory / "src" / "two.ts", std::ios::binary) << R"(import { animation } from "hanim";

export const two = animation({
  size: [200, 100],
  objects: [
    { id: "plain", shape: { circle: 12 }, fill: "#3dd28a", at: [160, 50] },
  ],
  program: { do: "wait", duration: 1 },
});
)";
    return directory;
}

std::string read_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

std::vector<std::string> asked(agent::Session& session, std::string_view line) {
    std::vector<std::string> out;
    session.request(line, [&](std::string_view record) { out.emplace_back(record); });
    return out;
}

constexpr std::string_view document = R"({
  "objects": [
    { "id": "a", "at": [1, 2] },
    { "id": "b", "at": [3, 4], "fill": "#ffffff" }
  ],
  "program": { "do": "sequence", "items": [] }
}
)";

}  // namespace

static UTest cases{"studio.design", [] {
    contract::declare_design({.make = [] { return std::make_unique<studio::Documents>(fresh("bounce")); },
                              .address = "bounce/objects/ball",
                              .property = "fill",
                              .value = R"("#3366ff")",
                              .picture = "bounce",
                              .x = 120,
                              .y = 70,
                              .time = 0,
                              .drawn = "bounce/objects/ball"},
                             {.subject = "hanim.documents"});
    // A document with a world: its nodes placed in three dimensions (the facet `world`), a pixel of the crate.
    contract::declare_design({.make = [] { return std::make_unique<studio::Documents>(fresh("world-orbit")); },
                              .address = "world-orbit/world/crate",
                              .property = "color",
                              .value = R"("#3366ff")",
                              .picture = "world-orbit",
                              .x = 169,
                              .y = 157,
                              .time = 0,
                              .drawn = "world-orbit/world/crate",
                              .world = "world-orbit/world"},
                             {.subject = "hanim.documents.world"});
    // The same suite with the documents written off the caller's thread (a window's): every reading, the sources and
    // the history see each edit at once, written yet or not.
    contract::declare_design({.make =
                                  [] {
                                      auto made = std::make_unique<studio::Documents>(fresh("bounce"));
                                      made->write_behind(true);
                                      return made;
                                  },
                              .address = "bounce/objects/ball",
                              .property = "fill",
                              .value = R"("#3366ff")",
                              .picture = "bounce",
                              .x = 120,
                              .y = 70,
                              .time = 0,
                              .drawn = "bounce/objects/ball"},
                             {.subject = "hanim.documents.behind"});
    // The same of a project whose animation is made in code (D-425): one object a function makes and two written out,
    // all given to a function of its own. What is set, put in, taken out and moved is written in the module.
    contract::declare_design({.make = [] { return std::make_unique<studio::Documents>(made_in_code()); },
                              .address = "src/three.ts#three/objects/two",
                              .property = "fill",
                              .value = R"("#3366ff")",
                              .picture = "src/three.ts#three",
                              .x = 100,
                              .y = 50,
                              .time = 0,
                              .drawn = "src/three.ts#three/objects/two"},
                             {.subject = "hanim.documents.code"});

    "a world's node placed (`place`): its `at` and `rotation` in one batch, a size as the scale times its change, undone whole"_test = [] {
        const auto directory = fresh("world-orbit");
        const auto file = directory / "world-orbit.animation.xdef.json";
        const std::string before = read_text(file);
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "ana", {}}});
        const auto placed = asked(session, R"({"op":"place","subject":"document","of":"world-orbit/world","at":"world-orbit/world/crate","position":[0.5,0.25,0],"rotation":[0,0.7071068,0,0.7071068]})");
        expect(placed.back().contains("\"exitCode\":0")) << placed.front();
        const std::string after = read_text(file);
        expect(after.contains("\"at\": [0.5, 0.25, 0]") && after.contains("\"rotation\": [0, 0.7071068, 0, 0.7071068]")) << after.substr(after.find("\"crate\""), 160);
        const auto changes = asked(session, R"({"op":"changes"})");
        expect(changes.front().contains("\"batch\":1") && !changes.front().contains("\"batch\":2")) << "one batch: " << changes.front();
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(read_text(file) == before) << "taken back whole, to the byte";
        // The ball is 0.7 across: made 1.4, its scale (none: 1) is 2.
        expect(asked(session, R"({"op":"place","of":"world-orbit/world","at":"world-orbit/world/ball","size":[1.4,1.4,1.4]})").back().contains("\"exitCode\":0"));
        expect(read_text(file).contains("\"scale\": 2")) << read_text(file).substr(read_text(file).find("\"ball\""), 160);
        const auto nowhere = asked(session, R"({"op":"place","of":"world-orbit/world","at":"world-orbit/world/moon","position":[0,0,0]})");
        expect(nowhere.front().contains("not-found") && nowhere.front().contains("\"next\"")) << nowhere.front();
        const auto flat = asked(session, R"({"op":"place","of":"bounce","at":"bounce/objects/ball","position":[0,0,0]})");
        expect(flat.front().contains("not-found")) << "no world there: " << flat.front();
    };

    "written behind: an edit read at once, on disk once flushed, its undo too — in order, the bytes it had"_test = [] {
        const auto directory = fresh("bounce");
        const auto file = directory / "bounce.animation.xdef.json";
        const std::string before = read_text(file);
        studio::Documents documents(directory);
        documents.write_behind(true);
        agent::SubjectSession session({&documents});
        for (const std::string_view fill : {R"("#000001")", R"("#000002")", R"("#3366ff")"}) {
            const auto said = asked(session, std::format(R"({{"op":"document.set","node":"bounce/objects/ball","property":"fill","value":{}}})", fill));
            expect(said.back().contains("\"exitCode\":0")) << said.back();
        }
        const auto props = asked(session, R"({"op":"props","subject":"document","at":"bounce/objects/ball"})");
        expect(props.front().contains(R"(#3366ff)")) << "read at once: the latest edit";
        expect(documents.sources()->texts().at("bounce.animation.xdef.json").contains("#3366ff")) << "the sources see it too";
        documents.flush();
        expect(read_text(file).contains(R"("fill": "#3366ff")")) << "on disk once flushed, the last of three";
        for (int step = 0; step < 3; ++step) expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        documents.flush();
        expect(read_text(file) == before) << "three edits undone: the very bytes it had";
    };

    "written behind into a directory named with a trailing separator: read at once, on disk once flushed"_test = [] {
        const auto directory = fresh("bounce");
        studio::Documents documents(std::filesystem::path(directory) += std::filesystem::path::preferred_separator);
        documents.write_behind(true);
        agent::SubjectSession session({&documents});
        const auto said = asked(session, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#000003"})");
        expect(said.back().contains("\"exitCode\":0")) << said.back();
        expect(documents.sources()->texts().at("bounce.animation.xdef.json").contains("#000003")) << "the sources see the edit before the disk";
        documents.flush();
        expect(read_text(directory / "bounce.animation.xdef.json").contains(R"("fill": "#000003")"));
    };

    "a write the disk would not keep stays what readers get, and is tried again: the next settle says why until it can"_test = [] {
        const auto directory = fresh("bounce");
        const auto file = directory / "held.animation.xdef.json";
        std::filesystem::create_directories(file / "inside");  // a directory where the file would be: no write replaces it
        documents::Writes writes;
        writes.write(file, std::string("{}"));
        writes.flush();
        expect(writes.read(file) == std::optional<std::string>("{}")) << "its readers have the text";
        expect(writes.waiting().files == 1u && writes.waiting().why.contains("held.animation.xdef.json")) << writes.waiting().why;
        const auto refused = writes.settle(directory);
        expect(!refused.has_value() && refused.error().contains("held.animation.xdef.json") && refused.error().contains("not on disk yet"))
            << (refused ? std::string("settled") : refused.error());
        std::filesystem::remove_all(file);
        expect(writes.settle(directory).has_value()) << "written once it can be";
        expect(read_text(file) == "{}");
    };

    "a document has no null values: null takes a member out, keeps an absent one absent, and is refused for an element"_test = [] {
        // The splicing itself is mlibs.ts:source's (source_test); this is hanim's rule over it.
        const auto added = documents::assign(document, "/objects/0/fill", R"("#000000")");
        expect(added.has_value() && added->contains(R"({ "id": "a", "at": [1, 2], "fill": "#000000" })")) << (added ? *added : added.error());
        expect(documents::assign(*added, "/objects/0/fill", "null") == std::string(document)) << "a member added, then taken out";
        expect(documents::assign(document, "/objects/0/ease", "null") == std::string(document)) << "absent, and to be absent";
        expect(!documents::assign(document, "/objects/1", "null").has_value()) << "an element is taken out with remove";
        expect(!documents::assign(document, "/objects/5/fill", "1").has_value() && !documents::assign(document, "/nowhere/x", "null").has_value());
    };

    "the same write by a node and by a file and its pointer: the same text, the rest byte for byte"_test = [] {
        const auto one = fresh("bounce"), other = fresh("bounce");
        const auto before = read_text(one / "bounce.animation.xdef.json");
        studio::Documents by_node(one), by_file(other);
        agent::SubjectSession first({&by_node}), second({&by_file});
        const auto node = asked(first, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#3366ff"})");
        const auto file = asked(second, R"({"op":"document.set","file":"bounce.animation.xdef.json","pointer":"/objects/1/fill","value":"#3366ff"})");
        expect(node.back().contains("\"exitCode\":0") && file.back().contains("\"exitCode\":0")) << node.front() << file.front();
        const auto after = read_text(one / "bounce.animation.xdef.json");
        expect(after == read_text(other / "bounce.animation.xdef.json")) << "the same text either way";
        expect(after.size() == before.size() && after != before) << "one value changed, of the same length";
        expect(node.front().contains(R"("before":"#ff6a3d")")) << node.front();
    };

    "a write the document would not read is refused, and nothing is written"_test = [] {
        const auto directory = fresh("bounce");
        const auto before = read_text(directory / "bounce.animation.xdef.json");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto refused = asked(session, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"not a colour"})");
        expect(refused.front().contains("\"code\":\"invalid-argument\"") && refused.front().contains("/objects/1/fill")) << refused.front();
        expect(read_text(directory / "bounce.animation.xdef.json") == before);
        const auto outside = asked(session, R"({"op":"document.set","file":"../elsewhere.animation.xdef.json","pointer":"/size","value":[1,1]})");
        expect(outside.front().contains("no document of this directory")) << outside.front();
    };

    "structure by the kinds' requests: a step inserted into the program, moved, and taken out"_test = [] {
        const auto directory = fresh("bounce");
        const auto before = read_text(directory / "bounce.animation.xdef.json");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const auto inserted = asked(session, R"({"op":"document.insert","node":"bounce/program","index":0,"value":{"do":"wait","duration":0.25}})");
        expect(inserted.back().contains("\"exitCode\":0")) << inserted.front();
        const auto tree = asked(session, R"({"op":"tree","subject":"document","at":"bounce/program"})");
        expect(tree.front().contains(R"("address":"bounce/program/0","kind":"step","label":"wait · 0.25 s")")) << tree.front();
        expect(asked(session, R"({"op":"document.move","node":"bounce/program/0","into":"bounce/program","index":7})").back().contains("\"exitCode\":0"));
        expect(asked(session, R"({"op":"document.remove","node":"bounce/program/6"})").back().contains("\"exitCode\":0"));
        expect(read_text(directory / "bounce.animation.xdef.json") == before) << "in, to the end, and out: as it was";
    };

    "several edits as one change (`document.edit`): each on the text the ones before left, written once, undone whole; one refused, none written"_test = [] {
        const auto directory = fresh("bounce");
        const auto before = read_text(directory / "bounce.animation.xdef.json");
        studio::Documents documents(directory);
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession session({&documents}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        // A step inserted, then a fill set and the new step moved by the address the insert made.
        const auto done = asked(session, R"({"op":"document.edit","edits":[
            {"op":"document.insert","node":"bounce/program","index":0,"value":{"do":"wait","duration":0.25}},
            {"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#ff6600"},
            {"op":"document.move","node":"bounce/program/0","into":"bounce/program","index":2}]})");
        expect(fatal(done.back().contains("\"exitCode\":0"))) << done.front();
        const std::string after = read_text(directory / "bounce.animation.xdef.json");
        expect(after.contains("#ff6600") && after.contains("0.25") && after != before) << after;
        const auto tree = asked(session, R"({"op":"tree","subject":"document","at":"bounce/program"})");
        expect(tree.front().contains(R"("address":"bounce/program/1","kind":"step","label":"wait · 0.25 s")")) << tree.front();
        // One change in the book, three places; the person's undo takes all three back to the byte.
        const auto changes = asked(session, R"({"op":"changes","subject":"document"})");
        expect(changes.front().contains("bounce/objects/ball") && changes.front().contains("bounce/program")) << changes.front();
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(read_text(directory / "bounce.animation.xdef.json") == before) << "taken back whole";
        // A later edit the document would not read: nothing written, the refusal saying which edit.
        const auto refused = asked(session, R"({"op":"document.edit","edits":[
            {"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#00ff00"},
            {"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"not a colour"}]})");
        expect(refused.front().contains("\"code\":\"invalid-argument\"")) << refused.front();
        expect(read_text(directory / "bounce.animation.xdef.json") == before) << "none of them written";
        const auto unknown = asked(session, R"({"op":"document.edit","edits":[{"op":"document.render"}]})");
        expect(unknown.front().contains("edits/0") && unknown.front().contains("document.set, .insert, .remove or .move")) << unknown.front();
    };

    "a node found in its document's text: the line and column its value begins at"_test = [] {
        const auto directory = fresh("bounce");
        std::ofstream(directory / "two.animation.xdef.json", std::ios::binary) << document;
        studio::Documents documents{directory};
        const auto found = documents.source_of("two/objects/b");
        expect(fatal(found.has_value())) << (found ? "" : found.error());
        expect(eq(found->path, std::string("two.animation.xdef.json")));
        expect(found->line == 4 && found->column == 5) << found->line << ":" << found->column;
        expect(!documents.source_of("two/objects/c").has_value());
    };

    "a copy into another document: its source as written, under a name of its own; where a name of it is not known there, its values"_test = [] {
        // Between two data documents.
        const auto data = fresh("bounce");
        const std::string other = R"({"version": 1, "size": [64, 32], "objects": [{"id": "disc", "shape": {"circle": 6}, "fill": "#000000", "at": [8, 16]}], "program": {"do": "wait", "duration": 1}})";
        std::ofstream(data / "two.animation.xdef.json", std::ios::binary) << other;
        {
            studio::Documents documents(data);
            agent::SubjectSession session({&documents});
            const auto copied = asked(session, R"({"op":"document.insert","node":"two/objects","from":"bounce/objects/ball"})");
            expect(fatal(copied.back().contains("\"exitCode\":0"))) << copied.front();
            const std::string two = read_text(data / "two.animation.xdef.json");
            expect(two.contains("\"ball\"") && two.contains("\"disc\"")) << two;
            expect(!copied.front().contains("copied_as_values")) << copied.front();
            expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
            expect(eq(read_text(data / "two.animation.xdef.json"), other)) << "taken back to the byte";
        }
        // Between two shots made in code.
        const auto shots = two_shots();
        const auto two = shots / "src" / "two.ts";
        const std::string before = read_text(two);
        studio::Documents documents(shots);
        agent::SubjectSession session({&documents});
        const auto plain = asked(session, R"({"op":"document.insert","node":"src/two.ts#two/objects","from":"src/one.ts#one/objects/plain"})");
        expect(fatal(plain.back().contains("\"exitCode\":0"))) << plain.front();
        expect(read_text(two).contains(R"({ id: "plain-2", shape: { circle: 8 }, fill: "#ff8a3d", at: [100, 50] })")) << read_text(two);
        expect(!plain.front().contains("copied_as_values")) << plain.front();
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(eq(read_text(two), before)) << "taken back to the byte";
        const auto dot = asked(session, R"({"op":"document.insert","node":"src/two.ts#two/objects","from":"src/one.ts#one/objects/dot"})");
        expect(fatal(dot.back().contains("\"exitCode\":0"))) << dot.front();
        expect(dot.front().contains(R"("unknown":"R")") && dot.front().contains("copied_as_values")) << dot.front();
        const std::string after = read_text(two);
        expect(after.contains("circle: 12 }, fill: \"#c0c8e0\"") && !after.contains("circle: R")) << after;
        expect(asked(session, R"({"op":"undo"})").back().contains("\"exitCode\":0"));
        expect(eq(read_text(two), before)) << "taken back to the byte";
    };

    "a picture asked right after a change is sharp, and whole once the document has stood"_test = [] {
        const auto directory = fresh("bounce");
        std::ofstream(directory / "moving.animation.xdef.json", std::ios::binary) << R"({"version": 1, "size": [64, 32], "background": "#ffffff", "look": {"shutter": {"angle": 180}, "rate": 30},
  "objects": [{"id": "disc", "shape": {"circle": 6}, "fill": "#000000", "at": [8, 16]}],
  "program": {"do": "move_by", "object": "disc", "by": [48, 0], "duration": 0.1, "ease": "linear"}})";
        studio::Documents documents{directory};
        double now = 0;
        documents.clock([&now] { return now; });
        agent::SubjectSession session({&documents});
        const agent::PreviewAsk ask_moving{.at = "moving", .asset = {}, .time = 0.04, .format = {}, .scale = 1};
        const auto first = documents.preview(ask_moving);
        expect(fatal(first.has_value())) << (first ? "" : first.error());
        expect(!first->sharp) << "nothing has changed";
        expect(asked(session, R"({"op":"document.set","node":"moving/objects/disc","property":"fill","value":"#202020"})").back().contains("\"exitCode\":0"));
        now = 0.2;
        const auto soon = documents.preview(ask_moving);
        expect(soon.has_value() && soon->sharp) << "right after";
        now = 0.4;
        const auto later = documents.preview(ask_moving);
        expect(later.has_value() && !later->sharp) << "once it has stood";
    };

    "diff: the documents' state before an insertion and a fill against now, by address"_test = [] {
        const auto directory = fresh("bounce");
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const std::string before = std::format(R"({{"bounce.animation.xdef.json":{}}})", agent::json_text(read_text(directory / "bounce.animation.xdef.json")));
        expect(asked(session, R"({"op":"document.insert","node":"bounce/program","index":0,"value":{"do":"wait","duration":0.25}})").back().contains("\"exitCode\":0"));
        expect(asked(session, R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#3366ff"})").back().contains("\"exitCode\":0"));
        const std::string answer = asked(session, std::format(R"({{"op":"diff","subject":"document","from":{}}})", before)).front();
        expect(answer.contains(R"("address":"bounce/objects/ball","change":"changed","property":"fill")") && answer.contains(R"("after":"#3366ff")")) << answer;
        expect(answer.contains(R"("change":"added")") && answer.contains(R"("whole":true)")) << "the step inserted, the steps after it by their places: " << answer;
        const std::string bad = asked(session, R"({"op":"diff","subject":"document","from":{"bounce.animation.xdef.json":"{"}})").front();
        expect(bad.contains("\"code\":\"invalid-argument\"")) << bad;
    };

    "assets: the files the documents name beside them, by name, content and the world nodes naming them"_test = [] {
        const auto directory = fresh("bounce");
        const std::string_view scene = R"({"version": 1, "size": [64, 64], "world": {"camera": {"at": [0, 1, 3], "look": [0, 0, 0], "fov": 45}, "light": [0, -1, 0],
  "nodes": [{"id": "model", "mesh": {"gltf": "model.glb"}}, {"id": "copy", "mesh": {"gltf": "model.glb"}, "at": [1, 0, 0]}, {"id": "box", "mesh": {"box": [1, 1, 1]}}]},
  "objects": [], "program": {"do": "sequence", "items": []}}
)";
        (void)mcpplibs::os::fs::write_atomic(directory / "scene.animation.xdef.json", scene);
        (void)mcpplibs::os::fs::write_atomic(directory / "model.glb", std::string_view("glTF bytes as a file holds them"));
        studio::Documents documents(directory);
        agent::SubjectSession session({&documents});
        const std::string listed = asked(session, R"({"op":"assets","subject":"document"})").front();
        const std::string hash = "sha256:" + mlibs::hash::sha256_hex("glTF bytes as a file holds them");
        expect(listed.contains(std::format(R"({{"id":"model.glb","kind":"scene","label":"model.glb","hash":"{}")", hash))) << listed;
        expect(listed.contains(R"("used_by":["scene/world/model","scene/world/copy"])")) << "both nodes, the box not: " << listed;
        expect(asked(session, R"({"op":"assets","subject":"document","at":"bounce"})").front().contains(R"("assets":[])")) << "the bounce names none";
    };

    "the time of a document is its steps' spans; a pixel names its object and the steps moving it"_test = [] {
        studio::Documents documents(fresh("bounce"));
        agent::SubjectSession session({&documents});
        const auto time = asked(session, R"({"op":"time","subject":"document","at":"bounce"})");
        expect(time.front().contains(R"("markers":[{"name":"landed")") && time.front().contains(R"("address":"bounce/program/0")")) << time.front();
        const auto drawn = asked(session, R"({"op":"at","subject":"document","of":"bounce","x":120,"y":70,"time":0.1})");
        expect(drawn.front().contains(R"("address":"bounce/objects/ball")") && drawn.front().contains(R"("bounce/program/0")")) << drawn.front();
    };

    "without a directory the command's subject is not designed, and still edits a file it is given"_test = [] {
        studio::Documents documents;
        expect(documents.design() == nullptr);
        agent::SubjectSession session({&documents});
        expect(!asked(session, R"({"op":"subjects"})").front().contains("\"design\""));
        const auto directory = fresh("bounce");
        const auto file = (directory / "bounce.animation.xdef.json").generic_string();
        const auto set = asked(session, std::format(R"({{"op":"document.set","file":{},"pointer":"/background","value":"#000000"}})", agent::json_text(file)));
        expect(set.back().contains("\"exitCode\":0") && read_text(file).contains(R"("background": "#000000")")) << set.front();
    };
}};
