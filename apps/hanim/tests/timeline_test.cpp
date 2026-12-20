// The hanim command's subject `timeline`, as an agent reaches it: a timeline checked and read at a moment; a clip split, the
// file written as the edit leaves it; the edit taken back to the very bytes; a dry run that writes nothing; refusals that say
// why — every answer through the tool kernel's session, as the command line and MCP give it.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import hanim.timeline;
import hanim.timeline.tool;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

constexpr std::string_view promo = R"({"$format": "timeline@1", "timeline": {
  "rate": 30,
  "tracks": [
    {"name": "picture", "kind": "video", "clips": [
      {"name": "title", "source": "views/title.view.xdef.json", "at": "0f", "length": "3s"},
      {"name": "fight", "source": "showcase/fighting", "at": "3s", "length": "120f", "in": "10s", "speed": 0.5}
    ]},
    {"name": "music", "kind": "audio", "clips": [
      {"name": "theme", "source": "menu.music.xdef.ts", "at": "0s", "length": "5s", "level": 0.8}
    ]}
  ]
}})";

struct Answered {
    std::optional<mlibs::json::Document> data;
    std::string                          error;
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data->root()["data"][key]; }
};

Answered ask(agent::SubjectSession& session, const std::string& line) {
    Answered out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        expect(fatal(parsed.has_value())) << record;
        const auto kind = parsed->root()["kind"].text();
        if (kind == "error") out.error = parsed->root()["code"].text().value_or("");
        if (kind == "data" && !out.data) out.data.emplace(std::move(*parsed));
    });
    return out;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::string quoted(const std::filesystem::path& path) {
    std::string out;
    for (const char c : path.generic_string()) out += c == '\\' || c == '"' ? std::string{'\\', c} : std::string(1, c);
    return "\"" + out + "\"";
}

// A fresh directory with the promo's timeline in it.
std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / std::format("hanim-timeline-tool-{}", name);
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "promo.timeline.xdef.json", std::ios::binary) << promo;
    return directory / "promo.timeline.xdef.json";
}

}  // namespace

UTest cases{"hanim.timeline.tool", [] {
    "checked, read at a moment: its tracks and clips; what plays at 1s"_test = [] {
        const auto file = fresh("read");
        hanim::timeline::tool::Timelines timelines;
        agent::SubjectSession session({&timelines});
        const auto checked = ask(session, std::format(R"({{"op":"timeline.check","file":{}}})", quoted(file)));
        expect(fatal(checked.data.has_value())) << checked.error;
        expect(eq(checked["tracks"].size(), std::size_t{2}));
        expect(eq(checked["tracks"][0]["clips"].size(), std::size_t{2}));
        const auto now = ask(session, std::format(R"({{"op":"timeline.at","file":{},"time":"1s"}})", quoted(file)));
        expect(fatal(now.data.has_value())) << now.error;
        expect(eq(now["playing"].size(), std::size_t{2})) << "the title and the theme";
        expect(now["playing"][0]["clip"].text() == "title");
    };

    "a clip split: the file as the edit leaves it; taken back, the very bytes it had; a dry run writes nothing"_test = [] {
        const auto file = fresh("edit");
        const std::string before = read(file);
        hanim::timeline::tool::Timelines timelines;
        agent::SubjectSession session({&timelines});
        const auto dry = ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"split","track":0,"clip":0,"at":"1s","dry_run":true}})", quoted(file)));
        expect(fatal(dry.data.has_value())) << dry.error;
        expect(read(file) == before) << "a dry run only says";
        const auto split = ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"split","track":0,"clip":0,"at":"1s"}})", quoted(file)));
        expect(fatal(split.data.has_value())) << split.error;
        const auto after = ask(session, std::format(R"({{"op":"timeline.check","file":{}}})", quoted(file)));
        expect(fatal(after.data.has_value()));
        expect(eq(after["tracks"][0]["clips"].size(), std::size_t{3})) << "the title in two";
        const auto undone = ask(session, std::format(R"({{"op":"timeline.undo","file":{}}})", quoted(file)));
        expect(fatal(undone.data.has_value())) << undone.error;
        expect(read(file) == before) << "taken back to the very bytes";
        expect(!ask(session, std::format(R"({{"op":"timeline.undo","file":{}}})", quoted(file))).error.empty()) << "nothing left to take back";
    };

    "refusals say why: a clip that is not there, an edit that is not one, a time that is not one, a file that does not read"_test = [] {
        const auto file = fresh("refused");
        hanim::timeline::tool::Timelines timelines;
        agent::SubjectSession session({&timelines});
        expect(!ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"split","track":0,"clip":9,"at":"1s"}})", quoted(file))).error.empty());
        expect(!ask(session, std::format(R"({{"op":"timeline.edit","file":{},"edit":"fold","track":0,"clip":0}})", quoted(file))).error.empty());
        expect(!ask(session, std::format(R"({{"op":"timeline.at","file":{},"time":"soon"}})", quoted(file))).error.empty());
        std::ofstream(file, std::ios::binary) << R"({"$format": "timeline@1", "timeline": {"tracks": [{"name": "a", "kind": "vidoe"}]}})";
        expect(!ask(session, std::format(R"({{"op":"timeline.check","file":{}}})", quoted(file))).error.empty()) << "a kind of track that is not one";
    };

    // Over a directory, a designed subject: the design service's suite — structure, a clip's start written by its
    // property's request and taken back byte for byte, its sources, its time.
    meng::agent::cts::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                          static int made = 0;
                                          // In the timeline's one written form (an edit writes the whole file so).
                                          const auto file = fresh(std::format("suite-{}", ++made));
                                          auto read_back = hanim::timeline::read_timeline(read(file), "promo.timeline.xdef.json");
                                          expect(fatal(read_back.has_value()));
                                          std::ofstream(file, std::ios::binary | std::ios::trunc) << hanim::timeline::write_timeline(*read_back);
                                          return std::make_unique<hanim::timeline::tool::Timelines>(file.parent_path());
                                      },
                                      .address = "promo/0/1",
                                      .property = "at",
                                      .value = "4",
                                      .picture = "promo"},
                                     {.subject = "hanim.timeline"});

    "over a directory: a clip's start set by its property's write is one change, undone to the very bytes; an undo after another's edit is stale"_test = [] {
        const auto file = fresh("design");
        hanim::timeline::tool::Timelines designed(file.parent_path());
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession person({&designed}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        agent::SubjectSession helper({&designed}, {.actor = {openas::Kind::agent, "helper", {}}, .changes = book});
        const std::string before = read(file);
        // The fight clip: tracks and clips by index, its start in seconds, written by a move.
        const Answered props = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/1"})");
        expect(fatal(props.data.has_value()));
        std::string write;
        for (const auto& property : props["properties"].items())
            if (property["name"].text() == "at") {
                expect(property["value"].number() == 3.0 && property["unit"].text() == "s") << property.dump();
                write = property["write"].dump();
            }
        expect(fatal(!write.empty()));
        const auto moved = agent::fill(write, {.value = "4.5"});
        expect(fatal(moved.has_value()));
        expect(ask(person, *moved).error.empty());
        expect(read(file) != before);
        const Answered now = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/1"})");
        for (const auto& property : now["properties"].items())
            if (property["name"].text() == "at") expect(property["value"].number() == 4.5) << property.dump();
        // Its time: each clip a span; the fight's from 4.5 s.
        const Answered time = ask(person, R"({"op":"time","subject":"timeline","at":"promo"})");
        expect(fatal(time.data.has_value()));
        expect(time["spans"].size() == 3 && time["spans"][1]["start"].number() == 4.5) << time.data->root().dump();
        // One edit, one step back: the very bytes the file had.
        expect(ask(person, R"({"op":"undo"})").error.empty());
        expect(read(file) == before) << "undone to the very bytes";
        // The person moves it again; the helper then moves the title: the person's undo would undo the helper's too.
        expect(ask(person, *moved).error.empty());
        expect(ask(helper, std::format(R"({{"op":"timeline.edit","file":"promo.timeline.xdef.json","edit":"move","track":0,"clip":0,"at_seconds":0.5}})")).error.empty());
        const Answered refused = ask(person, R"({"op":"undo"})");
        expect(!refused.error.empty()) << "refused: the file moved on since";
        const Answered title = ask(person, R"({"op":"props","subject":"timeline","at":"promo/0/0"})");
        for (const auto& property : title["properties"].items())
            if (property["name"].text() == "at") expect(property["value"].number() == 0.5) << "the helper's edit stands";
    };
}};
