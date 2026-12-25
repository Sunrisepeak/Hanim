// hanim's design adapter (hanim.studio:sources) keeps the design adapter's contract (meng.agent.sources@1): a
// directory of animation documents read the same twice, its own texts no change, an edit to the timing seen in
// what runs and taken back, a document that does not read refused with nothing written.
import std;
import meng.agent.cts;
import meng.agent.documents;
import hanim.studio;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace contract = meng::agent::cts;

namespace {

std::filesystem::path here() { return std::filesystem::path(std::source_location::current().file_name()).parent_path(); }

std::string example(std::string_view name) { return mcpplibs::os::fs::read(here().parent_path() / "examples" / name).value_or(""); }
std::string bounce() { return example("bounce.animation.xdef.json"); }

// A directory of its own with these examples in it, the same first state each time.
std::unique_ptr<meng::agent::Sources> made_of(std::initializer_list<std::string_view> names) {
    static int made_so_far = 0;
    const auto directory = temp_dir() / std::format("documents-{}", ++made_so_far);
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    std::filesystem::create_directories(directory, error);
    for (const std::string_view name : names) (void)mcpplibs::os::fs::write_atomic(directory / name, example(name));
    return std::make_unique<hanim::studio::DocumentSources>(directory);
}
std::unique_ptr<meng::agent::Sources> made() { return made_of({"bounce.animation.xdef.json"}); }

constexpr std::string_view reach = "character-reach.animation.xdef.json";
std::unique_ptr<meng::agent::Sources> character() { return made_of({reach, "mannequin.glb"}); }

std::string with(std::string text, std::string_view was, std::string_view is) {
    if (const auto at = text.find(was); at != std::string::npos) text.replace(at, was.size(), is);
    return text;
}
std::string slower() { return with(bounce(), R"("duration": 1.2)", R"("duration": 2.4)"); }

}  // namespace

static UTest cases{"hanim.studio.sources", [] {
    contract::declare_sources({.make = made,
                               .change = {{"bounce.animation.xdef.json", slower()}},
                               .refused = {{"bounce.animation.xdef.json", R"({"version": 1, "objects": [{"id": "ball", "shape": {"circle": "wide"}}]})"}}},
                              {.subject = "hanim.studio.sources"});
    // A document that names a file beside it (a character's glTF), what changes only a joint.
    contract::declare_sources({.make = character,
                               .change = {{std::string(reach), with(example(reach), R"("degrees": -18)", R"("degrees": 30)")}},
                               .refused = {{std::string(reach), with(example(reach), "mannequin.glb", "nobody.glb")}}},
                              {.subject = "hanim.studio.sources.character"});

    "the files the documents name are given and brought: a character's glTF, no other of the directory"_test = [] {
        auto sources = character();
        const auto files = sources->files();
        expect(files.size() == 1u && files.contains("mannequin.glb"));
        const auto bytes = sources->file_bytes("mannequin.glb");
        expect(fatal(bytes.has_value()));
        expect(*bytes == example("mannequin.glb"));
        expect(!sources->file_bytes(reach).has_value()) << "a document is among its texts";
        // Brought to a directory without it, the document then reads there.
        auto empty = made_of({});
        const std::map<std::string, std::string> texts{{std::string(reach), example(reach)}};
        expect(!empty->apply(texts, meng::agent::Sources::Reason::edit).has_value());
        expect(fatal(empty->bring_file("mannequin.glb", *bytes).has_value()));
        const auto applied = empty->apply(texts, meng::agent::Sources::Reason::edit);
        expect(applied.has_value()) << (applied ? "" : applied.error());
        expect(empty->files() == files);
    };

    "a new document is written, one no longer among them removed; one that does not read names its place"_test = [] {
        auto sources = made();
        auto texts = sources->texts();
        expect(eq(texts.size(), std::size_t{1}));
        texts["drop.animation.xdef.json"] = bounce();
        texts.erase("bounce.animation.xdef.json");
        const auto applied = sources->apply(texts, meng::agent::Sources::Reason::edit);
        expect(applied && applied->contains("drop.animation.xdef.json") && applied->contains(R"("removed":["bounce.animation.xdef.json"])")) << (applied ? *applied : applied.error());
        expect(sources->texts().size() == 1u && sources->texts().contains("drop.animation.xdef.json"));
        const auto stray = sources->apply({{"notes.txt", "hello"}}, meng::agent::Sources::Reason::edit);
        expect(!stray && stray.error().contains("no animation document")) << "only the directory's animation documents";
    };

    "written behind, a document reads as its latest write while the writer lands it (found on Windows, run 50647708199)"_test = [] {
        // The writer takes a text off what waits only once it is on disk; a reader that read the disk before looking
        // at what waits could miss a write landing in between — the text before it, or (Windows, a file being
        // replaced) none. Many writes, each read after a wait swept across the end of the writer's turn (0.6 to 1.4
        // times a write's measured length), where it lands the text.
        const auto directory = temp_dir() / "documents-behind";
        std::error_code error;
        std::filesystem::remove_all(directory, error);
        std::filesystem::create_directories(directory, error);
        const auto file = directory / "bounce.animation.xdef.json";
        (void)mcpplibs::os::fs::write_atomic(file, bounce());
        meng::agent::documents::Writes writes;
        hanim::studio::DocumentSources sources(directory, &writes);
        const auto began = std::chrono::steady_clock::now();
        for (int turn = 0; turn < 20; ++turn) {
            writes.write(file, bounce());
            writes.flush();
        }
        const auto length = (std::chrono::steady_clock::now() - began) / 20;
        int stale = 0;
        for (int turn = 0; turn < 3000; ++turn) {
            const std::string text = bounce() + std::format("\n// {}", turn);
            writes.write(file, text);
            const auto until = std::chrono::steady_clock::now() + length * (60 + turn % 80) / 100;
            while (std::chrono::steady_clock::now() < until) {
            }
            const auto now = sources.texts();
            if (const auto found = now.find("bounce.animation.xdef.json"); found == now.end() || found->second != text) ++stale;
        }
        writes.flush();
        expect(eq(stale, 0)) << "every read gives the latest write, landed or waiting";
        expect(eq(mcpplibs::os::fs::read(file).value_or(""), bounce() + "\n// 2999")) << "the last write on disk";
    };
    "a merge as documents are made: two objects changed on two sides both kept, ours' text form kept; the same property apart a conflict by node"_test = [] {
        const std::string base = bounce();
        const auto replaced = [](std::string text, std::string_view from, std::string_view to) {
            const auto at = text.find(from);
            expect(fatal(at != std::string::npos)) << from;
            return text.replace(at, from.size(), to);
        };
        // Ours: the ground's colour; theirs: the box's colour, from the same document.
        const std::string ground = R"("fill": "#2a3a4a")";
        const std::string ours = replaced(base, ground, R"("fill": "#000000")");
        const auto box = mcpplibs::os::fs::read(here().parent_path() / "examples" / "bounce.animation.xdef.json").value_or("");
        auto made_sources = made();
        auto& sources = *made_sources;
        const std::string file = "bounce.animation.xdef.json";
        // Theirs changes the third object's fill wherever it is written: found by its pointer and spliced.
        auto theirs_text = meng::agent::documents::assign(base, "/objects/2/fill", R"("#ff00ff")");
        expect(fatal(theirs_text.has_value()));
        const auto merged = sources.merge({{file, base}}, {{file, ours}}, {{file, *theirs_text}});
        expect(fatal(merged.has_value() && merged->has_value()));
        expect((*merged)->conflicts.empty());
        const auto expected = meng::agent::documents::assign(ours, "/objects/2/fill", R"("#ff00ff")");
        expect(fatal(expected.has_value()));
        expect(eq((*merged)->texts.at(file), *expected)) << "ours' text with theirs' change spliced in: byte for byte";
        // The ground's colour changed two ways: a conflict at its node, `document.set` to take theirs.
        const std::string apart = replaced(base, ground, R"("fill": "#ffffff")");
        const auto clash = sources.merge({{file, base}}, {{file, ours}}, {{file, apart}});
        expect(fatal(clash.has_value() && clash->has_value()));
        expect(eq((*clash)->conflicts.size(), std::size_t{1}));
        const auto& conflict = (*clash)->conflicts.front();
        expect(conflict.address == "bounce/objects/ground" && conflict.property == "fill" && conflict.ours == R"("#000000")" && conflict.theirs == R"("#ffffff")")
            << conflict.address << " " << conflict.property;
        expect(conflict.take_theirs == R"({"op":"document.set","file":"bounce.animation.xdef.json","pointer":"/objects/0/fill","value":"#ffffff"})") << conflict.take_theirs;
        expect(eq((*clash)->texts.at(file), ours)) << "ours kept there";
        (void)box;
    };
}};
