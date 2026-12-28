// The hanim command's subject `machine` (HX6), as an agent reaches it: a machine checked and tried at moments of its
// trial; over a directory a designed subject — the design service's suite, a transition's fade written by its
// property's request and taken back to the very bytes, a transition inserted and a state's child list made for it,
// an edit that would not read refused whole, its time the spans of its states.
import std;
import mcpplibs.mtest;
import mlibs.json;
import openas;
import hanim.machine.tool;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

const std::filesystem::path examples = std::filesystem::path(__FILE__).parent_path().parent_path() / "examples";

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
        if (kind == "error") out.error = parsed->root()["code"].text().value_or("") + ": " + parsed->root()["text"].text().value_or("");
        if (kind == "data" && !out.data) out.data.emplace(std::move(*parsed));
    });
    return out;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// A fresh directory with the button's machine in it.
std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "hanim-machine-tool" / name;
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    std::filesystem::copy_file(examples / "button.machine.xdef.json", directory / "button.machine.xdef.json");
    return directory;
}

}  // namespace

UTest cases{"hanim.machine.tool", [] {
    "checked and tried: the states, the sources at a moment inside a crossfade, the bound property"_test = [] {
        const auto directory = fresh("check");
        hanim::machine::tool::Machines machines(directory);
        agent::SubjectSession session({&machines});
        const Answered checked = ask(session, R"({"op":"machine.check","file":"button.machine.xdef.json"})");
        expect(fatal(checked.data.has_value())) << checked.error;
        expect(checked["states"].size() == 3 && checked["transitions"].size() == 4 && checked["length"].number() == 3.0) << checked.data->root().dump();
        // 0.6 s: hovered since 0.5, the 0.25 s crossfade 0.4 of the way: glow at smoothstep(0.4), rest the rest.
        const Answered at = ask(session, R"({"op":"machine.at","file":"button.machine.xdef.json","time":0.6})");
        expect(fatal(at.data.has_value())) << at.error;
        double glow = -1, rest = -1;
        for (const auto& source : at["sources"].items()) {
            if (source["source"].text() == "glow") glow = source["weight"].number().value_or(-1);
            if (source["source"].text() == "rest") rest = source["weight"].number().value_or(-1);
        }
        const double along = 0.4, expected = along * along * (3 - 2 * along);
        expect(std::abs(glow - expected) < 1e-6 && std::abs(rest - (1 - expected)) < 1e-6) << glow << " " << rest;
        expect(at["bound"]["glow"].number() == 8.0);
        // Asked again, in another order, the same answer.
        const Answered later = ask(session, R"({"op":"machine.at","file":"button.machine.xdef.json","time":1.3})");
        const Answered again = ask(session, R"({"op":"machine.at","file":"button.machine.xdef.json","time":0.6})");
        expect(later.data.has_value() && again.data.has_value() && again.data->root()["data"].dump() == at.data->root()["data"].dump());
    };

    // The design service's suite: structure, a transition's fade written by its property's request and taken back byte
    // for byte, its sources, its time.
    meng::agent::cts::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                          static int made = 0;
                                          return std::make_unique<hanim::machine::tool::Machines>(fresh(std::format("suite-{}", ++made)));
                                      },
                                      .address = "button/transitions/0",
                                      .property = "fade",
                                      .value = "0.4",
                                      .picture = "button"},
                                     {.subject = "hanim.machine"});

    "designed: a fade set by its property's write and undone to the bytes; a transition inserted; a state's first child; a broken edit refused; the trial's spans"_test = [] {
        const auto directory = fresh("design");
        const auto file = directory / "button.machine.xdef.json";
        hanim::machine::tool::Machines machines(directory);
        auto book = std::make_shared<agent::Changes>();
        agent::SubjectSession person({&machines}, {.actor = {openas::Kind::person, "you", {}}, .changes = book});
        const std::string before = read(file);
        const Answered tree = ask(person, R"({"op":"tree","subject":"machine","depth":3})");
        expect(fatal(tree.data.has_value())) << tree.error;
        const Answered props = ask(person, R"({"op":"props","subject":"machine","at":"button/transitions/0"})");
        expect(fatal(props.data.has_value())) << props.error;
        std::string write;
        for (const auto& property : props["properties"].items())
            if (property["name"].text() == "fade") {
                expect(property["value"].number() == 0.25 && property["unit"].text() == "s") << property.dump();
                write = property["write"].dump();
            }
        expect(fatal(!write.empty()));
        const auto filled = agent::fill(write, {.value = "0.5"});
        expect(fatal(filled.has_value()));
        expect(ask(person, *filled).error.empty());
        expect(read(file).contains(R"("fade": 0.5)")) << "the text changed there alone";
        expect(ask(person, R"({"op":"undo"})").error.empty());
        expect(read(file) == before) << "undone to the very bytes";
        // A transition into the section, at the front: the first from `pressed` now.
        const Answered inserted = ask(person, R"({"op":"machine.insert","node":"button/transitions","index":0,"value":{"from":"pressed","to":"idle","when":{"input":"hovered","is":false}}})");
        expect(inserted.error.empty()) << inserted.error;
        const Answered checked = ask(person, R"({"op":"machine.check","file":"button.machine.xdef.json"})");
        expect(checked.data.has_value() && checked["transitions"].size() == 5);
        // A state's first child: its list made for it.
        const Answered child = ask(person, R"({"op":"machine.insert","node":"button/states/hover","value":{"name":"glint"}})");
        expect(child.error.empty()) << child.error;
        const Answered kids = ask(person, R"({"op":"tree","subject":"machine","at":"button/states/hover"})");
        expect(kids.data.has_value() && kids.data->root().dump().contains("button/states/hover/glint")) << (kids.data ? kids.data->root().dump() : kids.error);
        // A transition to a state the machine has not: refused whole, the file as it was.
        const std::string kept = read(file);
        const Answered broken = ask(person, R"({"op":"machine.set","node":"button/transitions/1","property":"to","value":"nowhere"})");
        expect(!broken.error.empty() && broken.error.contains("not a state")) << broken.error;
        expect(read(file) == kept);
        // A state renamed with the transitions that name it, as one: alone, each step would leave a machine that does not read.
        const Answered renamed = ask(person, R"({"op":"machine.edit","edits":[{"op":"machine.set","node":"button/states/idle","property":"name","value":"resting"},{"op":"machine.set","file":"button.machine.xdef.json","pointer":"/machine/initial","value":"resting"},{"op":"machine.set","node":"button/transitions/0","property":"to","value":"resting"},{"op":"machine.set","node":"button/transitions/1","property":"from","value":"resting"},{"op":"machine.set","node":"button/transitions/2","property":"to","value":"resting"}]})");
        expect(renamed.error.empty()) << renamed.error;
        expect(!read(file).contains(R"("idle")") && read(file).contains(R"("name": "resting")")) << read(file);
        expect(!ask(person, R"({"op":"machine.set","node":"button/states/resting","property":"name","value":"idle"})").error.empty());
        expect(ask(person, R"({"op":"undo"})").error.empty());
        expect(read(file) == kept) << "taken back as one, to the bytes";
        // Its time: the trial's three seconds, a span each time a state is active.
        const Answered time = ask(person, R"({"op":"time","subject":"machine","at":"button"})");
        expect(fatal(time.data.has_value())) << time.error;
        expect(time["duration"].number() == 3.0 && time["markers"].size() == 3) << time.data->root().dump();
        std::vector<std::string> spans;
        for (const auto& span : time["spans"].items()) spans.push_back(std::format("{} {:.2f}", span["address"].text().value_or(""), span["start"].number().value_or(-1)));
        expect(std::ranges::contains(spans, std::string("button/states/pressed 1.20")) && std::ranges::contains(spans, std::string("button/states/hover 1.60")))
            << time.data->root().dump();
    };
}};
