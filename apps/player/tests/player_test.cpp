// hanim.player as an agent, and a page, use it: the agent contract on the subject; a document played by the page's
// clock, sought and ended, its pictures those of the document read alone; a machine's inputs written, its crossfade
// drawn, at rest nothing drawn again, sought back to the pixel; every problem of what does not open at once.
import std;
import hanim.document;
import hanim.player;
import meng.agent.cts;
import mlibs.json;
import mrender.vector;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace contract = meng::agent::cts;
using hanim::player::Drawn;
using hanim::player::Players;

namespace {

constexpr std::string_view ball = R"json({"version": 1, "size": [200, 100], "background": "#ffffff", "objects": [
    {"id": "ball", "shape": {"circle": 10}, "fill": "#ff8800", "at": [20, 50]}],
  "program": {"do": "sequence", "items": [{"do": "move_to", "object": "ball", "to": [180, 50], "duration": 1, "ease": "linear"}, {"do": "marker", "name": "there"}]}})json";

// A stage of one colour that holds still: a source whose picture says which one it is.
std::string plate(std::string_view colour) {
    return std::format(R"json({{"version": 1, "size": [40, 20], "background": "#000000", "objects": [{{"id": "plate", "shape": {{"rect": [40, 20]}}, "fill": "{}", "at": [20, 10]}}],
        "program": {{"do": "wait", "duration": 1}}}})json", colour);
}
constexpr std::string_view button = R"json({"$format": "machine@1", "machine": {
    "sources": ["rest", "glow", "squash"],
    "inputs": [{"name": "hovered", "type": "boolean"}, {"name": "press", "type": "trigger"}, {"name": "tone", "type": "choice", "choices": ["calm", "loud"]}],
    "states": [{"name": "idle", "play": {"source": "rest"}}, {"name": "hover", "play": {"source": "glow"}}, {"name": "pressed", "play": {"source": "squash", "length": 0.4, "loop": false}}],
    "initial": "idle",
    "transitions": [{"from": "idle", "to": "hover", "when": {"input": "hovered", "is": true}, "fade": 0.5, "ease": "linear"},
                    {"from": "hover", "to": "idle", "when": {"not": {"input": "hovered", "is": true}}, "fade": 0},
                    {"from": "hover", "to": "pressed", "when": {"input": "press", "fired": true}, "fade": 0},
                    {"from": "pressed", "to": "hover", "after": 0.4, "fade": 0}],
    "bindings": [{"property": "glow", "input": "hovered", "map": {"from": [0, 1], "to": [0, 8]}}]}})json";

struct Answered {
    std::optional<mlibs::json::Document> data;
    std::string                          error;
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data ? data->root()["data"][key] : mlibs::json::Node{}; }
};
// A page: its players, a session over them, and the picture drawn last.
struct Page {
    Players players;
    meng::agent::SubjectSession session{{&players}};
    mrender::raster::Surface surface;

    Answered ask(std::string_view line) {
        Answered out;
        session.request(line, [&](std::string_view record) {
            auto parsed = mlibs::json::Document::parse(record, "record");
            expect(fatal(parsed.has_value())) << record;
            const auto kind = parsed->root()["kind"].text();
            if (kind == "error") out.error = parsed->root()["text"].text().value_or("");
            if (kind == "data") out.data.emplace(std::move(*parsed));
        });
        return out;
    }
    Drawn draw(float scale = 1) {
        const auto drawn = players.draw(1, scale, surface);
        expect(drawn.has_value()) << (drawn ? "" : drawn.error());
        return drawn.value_or(Drawn::none);
    }
};
// A document's picture at a moment, read and drawn without the player.
std::uint64_t alone(std::string_view text, double time, float scale = 1) {
    auto read = hanim::document::read(text, {});
    expect(fatal(read.has_value())) << (read ? "" : hanim::document::to_text(read.error()));
    auto player = hanim::document::Player::open(std::move(*read));
    expect(fatal(player.has_value()));
    mrender::DisplayList list;
    expect(player->record(hanim::seconds(time), list).has_value());
    const auto& document = player->document();
    mrender::raster::Surface surface(static_cast<int>(document.width * scale), static_cast<int>(document.height * scale));
    const auto& behind = document.background;
    mrender::CpuRenderer renderer;
    renderer.render(list, surface, {}, {.scale = scale, .background = {behind.r, behind.g, behind.b, behind.a}});
    return surface.hash();
}
std::string opening(std::string_view document, std::string_view sources = {}) {
    return std::format(R"({{"op":"player.open","document":{}{}}})", document, sources.empty() ? "" : std::format(R"(,"sources":{})", sources));
}
std::string opening_button() { return opening(button, std::format(R"({{"rest":{},"glow":{},"squash":{}}})", plate("#ff0000"), plate("#0000ff"), plate("#00ff00"))); }

UTest cases{"hanim.player", [] {
    "the agent contract on the player: what it has passes, what it says it has not is unsupported"_test = [] {
        const contract::Probe probe{
            .make = []() -> std::unique_ptr<meng::agent::Subject> {
                auto players = std::make_unique<Players>();
                meng::agent::SubjectSession({players.get()}).request(opening(ball), [](std::string_view) {});
                return players;
            },
            .read = R"({"op":"player.state","player":1})",
            .change = R"({"op":"player.seek","player":1,"time":0.4})",
            .undo = R"({"op":"player.seek","player":1,"time":0})",
            .script = {R"({"op":"player.play","player":1,"speed":2})", R"({"op":"player.seek","player":1,"time":0.25})", R"({"op":"player.pause","player":1})", R"({"op":"player.state","player":1})"},
        };
        contract::declare(probe, {.subject = "hanim.player"});
    };

    "a document played by the page's clock: its pictures are the document's own, it ends at its end and draws no more"_test = [] {
        Page page;
        const auto opened = page.ask(opening(ball));
        expect(opened.error.empty()) << opened.error;
        expect(eq(opened["player"].number().value_or(0), 1.0) && opened["kind"].text() == "animation" && opened["duration"].number() == 1.0);
        expect(opened["markers"][0]["name"].text() == "there" && opened["markers"][0]["time"].number() == 1.0);
        expect(page.draw() == Drawn::changed);
        expect(eq(page.surface.hash(), alone(ball, 0)));
        expect(page.draw() == Drawn::same) << "held: nothing moved";
        page.players.tick(3);
        expect(page.ask(R"({"op":"player.play","player":1})")["playing"].boolean() == true);
        page.players.tick(3.25);
        expect(page.draw() == Drawn::changed && page.surface.hash() == alone(ball, 0.25)) << "a quarter of a second on";
        expect(page.draw(2) == Drawn::changed && page.surface.width() == 400 && page.surface.hash() == alone(ball, 0.25, 2)) << "at another scale";
        page.players.tick(9);
        expect(!page.players.playing(1)) << "past its end";
        expect(page.draw() == Drawn::changed && page.surface.hash() == alone(ball, 1));
        const auto ended = page.ask(R"({"op":"player.state","player":1})");
        expect(ended["ended"].boolean() == true && ended["playing"].boolean() == false && ended["time"].number() == 1.0);
        page.ask(R"({"op":"player.seek","player":1,"time":0.25})");
        expect(page.draw() == Drawn::changed && page.surface.hash() == alone(ball, 0.25)) << "sought back: the same picture";
        page.ask(R"({"op":"player.close","player":1})");
        expect(page.draw() == Drawn::none);
        expect(page.ask(R"({"op":"player.state","player":1})").error.contains("no player 1"));
    };

    "a Lottie file played beside hanim's documents, what of it is not drawn said at its place"_test = [] {
        constexpr std::string_view slide = R"json({"v": "5.7.0", "fr": 10, "ip": 0, "op": 10, "w": 100, "h": 40, "layers": [
            {"ty": 4, "ind": 1, "ip": 0, "op": 10, "st": 0, "ks": )json"  // OWNER-OK: a file as a page gives it, not read here
            R"json({"p": {"a": 1, "k": [{"t": 0, "s": [10, 20], "o": {"x": [0], "y": [0]}, "i": {"x": [1], "y": [1]}}, {"t": 10, "s": [90, 20]}]}},
             "shapes": [{"ty": "gr", "it": [{"ty": "rc", "p": {"a": 0, "k": [0, 0]}, "s": {"a": 0, "k": [20, 20]}, "r": {"a": 0, "k": 0}}, {"ty": "fl", "c": {"a": 0, "k": [0, 0, 1, 1]}, "o": {"a": 0, "k": 100}}, {"ty": "tr"}]}],
             "ef": [{"ty": 29, "nm": "blur"}]}]})json";
        Page page;
        const auto opened = page.ask(opening(slide));
        expect(opened.error.empty()) << opened.error;
        expect(opened["kind"].text() == "lottie" && opened["duration"].number() == 1.0 && opened["size"][0].number() == 100.0);
        expect(eq(opened["refused"].size(), std::size_t{1}) && opened["refused"][0]["where"].text().value_or("").starts_with("/layers/0/ef")) << opened["refused"].dump();
        page.ask(R"({"op":"player.seek","player":1,"time":0.5})");
        expect(page.draw() == Drawn::changed);
        expect(page.surface.at(50, 20) == mrender::raster::Rgba8{0, 0, 255, 255} && page.surface.at(10, 20).a == 0) << "halfway across, the stage clear";
        page.ask(R"({"op":"player.seek","player":1,"time":0})");
        expect(page.draw() == Drawn::changed && page.surface.at(10, 20) == mrender::raster::Rgba8{0, 0, 255, 255});
    };

    "a machine's inputs: its crossfade drawn, at rest nothing drawn again, a moment sought back the same to the pixel"_test = [] {
        Page page;
        const auto opened = page.ask(opening_button());
        expect(opened.error.empty()) << opened.error;
        expect(opened["kind"].text() == "machine" && opened["duration"].is_null() && opened["inputs"][2]["choices"][1].text() == "loud");
        const auto pixel = [&] { return page.surface.at(20, 10); };
        const auto same = [&](mrender::raster::Rgba8 wanted) { return std::abs(pixel().r - wanted.r) <= 1 && std::abs(pixel().g - wanted.g) <= 1 && std::abs(pixel().b - wanted.b) <= 1; };
        page.ask(R"({"op":"player.play","player":1})");
        page.players.tick(5);
        expect(page.draw() == Drawn::changed && same({255, 0, 0, 255})) << "idle plays the red plate";
        const auto hovered = page.ask(R"({"op":"player.set","player":1,"input":"hovered","value":true})");
        expect(hovered["active"][0].text() == "hover" && hovered["bound"]["glow"].number() == 8.0);
        page.players.tick(5.25);
        expect(page.draw() == Drawn::changed && same({128, 0, 128, 255})) << std::format("halfway through the fade: {} {} {}", pixel().r, pixel().g, pixel().b);
        const std::uint64_t halfway = page.surface.hash();
        page.players.tick(7);
        expect(page.draw() == Drawn::changed && same({0, 0, 255, 255})) << "hover plays the blue one";
        page.ask(R"({"op":"player.fire","player":1,"input":"press"})");
        expect(page.draw() == Drawn::changed && same({0, 255, 0, 255})) << "pressed: the green one, cut to";
        page.players.tick(7.5);
        expect(page.draw() == Drawn::changed && same({0, 0, 255, 255})) << "handed back after its 0.4 s";
        page.ask(R"({"op":"player.seek","player":1,"time":5.25})");
        expect(page.draw() == Drawn::changed && page.surface.hash() == halfway) << "sought back into the fade";
        page.ask(R"({"op":"player.set","player":1,"input":"tone","value":"loud"})");
        expect(page.ask(R"({"op":"player.state","player":1})")["inputs"]["tone"].text() == "loud");
        expect(page.ask(R"({"op":"player.set","player":1,"input":"tone","value":"shrill"})").error.contains(R"(["calm","loud"])"));
        expect(page.ask(R"({"op":"player.set","player":1,"input":"hover","value":true})").error.contains("`hovered`"));
        expect(page.ask(R"({"op":"player.set","player":1,"input":"press","value":true})").error.contains("player.fire"));
    };

    "what does not open says every problem, each where it is"_test = [] {
        Page page;
        const auto broken = page.ask(opening(button, std::format(R"({{"rest":{},"glow":{{"version": 1, "objects": [{{"id": "a", "shape": {{"circle": -1}}}}], "program": {{"do": "wait", "duration": 1}}}}}})", plate("#ff0000"))));
        expect(broken.error.contains("/sources/glow/objects/0/shape/circle: ") && broken.error.contains("/sources/squash: the machine plays it")) << broken.error;
        expect(ge(broken["problems"].size(), std::size_t{3})) << "the circle, its missing paint, the source not given";
        const auto formula = page.ask(opening(R"json({"version": 1, "objects": [{"id": "f", "shape": {"formula": {"latex": "x^2"}}, "fill": "#fff"}], "program": {"do": "fade_in", "object": "f"}})json"));
        expect(formula.error.contains("draw it as a path")) << formula.error;
        expect(page.ask(R"({"op":"player.open"})").error.contains("document"));
        expect(page.draw() == Drawn::none) << "nothing was opened";
    };
}};

}  // namespace
