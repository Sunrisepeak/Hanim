// hanim.document alone, as a page's player has it (no extensions): a document read, made and recorded at any moment in
// any order; every problem at once, each where it is; a formula, a graph and a world refused with what to do instead;
// objects made of other objects' outlines (`combine`, the extension `outlines()`), followed through their moves and
// morphs, and refused without it.
import std;
import hanim.document;
import mlibs.geom;
import mrender.raster;
import mcpplibs.mtest;
import mlibs.testing;

using namespace mcpplibs::mtest;
namespace document = hanim::document;
using hanim::seconds;

namespace {

constexpr std::string_view ball = R"json({"version": 1, "size": [320, 200], "objects": [
    {"id": "ball", "shape": {"circle": 20}, "fill": "#ff8800", "at": [40, 100]},
    {"id": "box", "shape": {"rect": [40, 20]}, "fill": "#2288ff", "at": [200, 60]}],
  "program": {"do": "sequence", "items": [{"do": "move_to", "object": "ball", "to": [240, 100], "duration": 1, "ease": "linear"},
                                          {"do": "fade_out", "object": "box", "duration": 0.5}]}})json";

bool says(const document::Problems& problems, std::string_view where, std::string_view text) {
    return std::ranges::any_of(problems, [&](const document::Problem& problem) { return problem.where == where && problem.text.contains(text); });
}

// The document at a moment: its display list, as bytes.
std::string at(document::Player& player, double time) {
    mrender::DisplayList list;
    const auto recorded = player.record(seconds(time), list);
    expect(recorded.has_value()) << (recorded ? "" : recorded.error());
    return mrender::encode(list);
}
std::optional<document::Player> opened(std::string_view text);
// A host with the geometry that combines outlines, and no other extension.
const document::Extensions& geometry() {
    static const document::Extensions made{.formula_reads = {}, .function_reads = {}, .surface_reads = {}, .text = {}, .formula = {}, .graph = {},
                                           .formulas = {}, .world = {}, .links = document::links()};
    return made;
}

// The stage at a moment as pixels, over nothing.
struct Picture {
    mrender::raster::Surface surface{320, 200};
    Picture(document::Player& player, double time) {
        mrender::DisplayList list;
        const auto recorded = player.record(seconds(time), list);
        expect(recorded.has_value()) << (recorded ? "" : recorded.error());
        mrender::CpuRenderer renderer;
        (void)renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0, 0, 0, 0}});
    }
    // Whether the pixel there is covered (its alpha more than half).
    [[nodiscard]] bool at(int x, int y) const { return surface.row(y)[x].a > 127; }
    [[nodiscard]] int red(int x, int y) const { return surface.row(y)[x].r; }
};
// A card and a disc that goes across it, and what `how` makes of them, one second.
std::string window(std::string_view how, std::string_view extra = "") {
    return std::format(R"json({{"version": 1, "size": [320, 200], "objects": [
        {{"id": "card", "shape": {{"rect": [160, 100]}}, "fill": "#2288ff", "at": [160, 100]}},
        {{"id": "lens", "shape": {{"circle": 30}}, "fill": "#ff8800", "at": [40, 100]}},
        {{"id": "window", "shape": {{"combine": {{"how": "{}", "of": ["card", "lens"]{}}}}}, "fill": "#ff0000"}}],
      "program": {{"do": "move_to", "object": "lens", "to": [280, 100], "duration": 1, "ease": "linear"}}}})json", how, extra);
}

// A dot that goes right and then down, a pen that takes its height while it goes its own way across, a stroke between
// the two and the way the pen has gone.
constexpr std::string_view relations = R"json({"version": 1, "size": [320, 200], "objects": [
    {"id": "dot", "shape": {"circle": 8}, "fill": "#ff8800", "at": [40, 40]},
    {"id": "pen", "shape": {"circle": 6}, "fill": "#ffffff", "at": [160, {"y": "dot"}]},
    {"id": "tie", "shape": {"line": ["dot", "pen"]}, "stroke": {"color": "#00ff00", "width": 4}},
    {"id": "way", "shape": {"trace": {"of": "pen", "from": "start"}}, "stroke": {"color": {"linear": [[160, 0], [280, 0]], "stops": ["#ff0000", "#0000ff"]}, "width": 6}}],
  "program": {"do": "sequence", "items": [{"do": "marker", "name": "start"},
    {"do": "parallel", "items": [{"do": "move_to", "object": "dot", "to": [40, 160], "duration": 1, "ease": "linear"},
                                 {"do": "move_by", "object": "pen", "by": [120, 0], "duration": 1, "ease": "linear"}]},
    {"do": "wait", "duration": 1}]}})json";

std::optional<document::Player> opened(std::string_view text) {
    auto read = document::read(text, geometry());
    if (!(expect(read.has_value()) << (read ? "" : document::to_text(read.error())))) return std::nullopt;
    auto player = document::Player::open(std::move(*read));
    if (!(expect(player.has_value()) << (player ? "" : document::to_text(player.error())))) return std::nullopt;
    return std::move(*player);
}

}  // namespace

UTest cases{"hanim.document", [] {
    "a document made and recorded with no extensions: any moment, in any order, the same"_test = [] {
        auto player = opened(ball);
        expect(fatal(player.has_value()));
        expect(eq(player->duration().count(), 1.5));
        const std::string start = at(*player, 0), middle = at(*player, 0.5), end = at(*player, 1.5);
        expect(start != middle && middle != end);
        expect(at(*player, 0.5) == middle && at(*player, 0) == start) << "back and forth: the same lists";
        expect(at(*player, -1) == start && at(*player, 9) == end) << "held at the program's ends";
        auto another = opened(ball);
        expect(fatal(another.has_value()));
        expect(at(*another, 0.5) == middle) << "another player, straight to the moment";
    };

    "every problem at once, each where it is"_test = [] {
        const auto read = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": -1}, "fill": "#zz"}],
                                                 "program": {"do": "move_to", "object": "b", "to": [1, 2]}})json", {});
        expect(fatal(!read.has_value()));
        expect(std::ranges::count_if(read.error(), [](const auto& problem) { return problem.where.starts_with("/objects/0"); }) == 2 &&
               std::ranges::any_of(read.error(), [](const auto& problem) { return problem.where.starts_with("/program"); }))
            << document::to_text(read.error());
    };

    "without a host's extensions a formula, a graph and a surface are refused where they are, saying what to do"_test = [] {
        const auto formula = document::read(R"json({"version": 1, "objects": [{"id": "f", "shape": {"formula": {"latex": "x^2"}}}]})json", {});
        expect(!formula && says(formula.error(), "/objects/0/shape/formula/latex", "draw it as a path")) << (formula ? "read" : document::to_text(formula.error()));
        const auto graph = document::read(R"json({"version": 1, "objects": [{"id": "g", "shape": {"graph": {"functions": [{"y": "x^2"}]}}}]})json", {});
        expect(!graph && says(graph.error(), "/objects/0/shape/graph/functions/0/y", "draw it as paths")) << (graph ? "read" : document::to_text(graph.error()));
        // A world is read by a host with a 3D scene alone: a page refuses the document, its steps too.
        const std::string_view stood = R"json({"version": 1, "objects": [], "world": {"nodes": [{"id": "n", "mesh": {"box": [1, 1, 1]}}]}, "program": {"do": "wait", "duration": 1}})json";
        const auto world = document::read(stood, {});
        expect(!world && says(world.error(), "/world", "a host with a 3D scene") && world.error().size() == 1) << (world ? "read" : document::to_text(world.error()));
        const auto camera = document::read(R"json({"version": 1, "objects": [], "world": {"camera": {"at": [0, 0, 4]}, "nodes": []}, "program": {"do": "camera_to", "at": [1, 0, 4]}})json", {});
        expect(!camera && says(camera.error(), "/world", "a host with a 3D scene") && says(camera.error(), "/program", "a host's with a 3D scene")) << (camera ? "read" : document::to_text(camera.error()));
        // Read by a host that shows none (the reader alone), it is refused when it is made.
        const document::Extensions reads{.reads_world = document::world_reader};
        const auto read = document::read(stood, reads);
        expect(fatal(read.has_value())) << (read ? "" : document::to_text(read.error()));
        auto engine = hanim::Engine::make();
        const auto built = document::build(*engine, *read, reads);
        expect(!built && says(built.error(), "/world", "a host with a 3D scene")) << (built ? "made" : document::to_text(built.error()));
    };

    "a fill between colours, an emitter and a view are functions of time: the same lists in any order; the view moves all but what is pinned"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "ball", "shape": {"circle": 20}, "fill": {"radial": [0, 0, 20], "stops": ["#ffffff", "#ff8800"]}, "at": [40, 100]},
            {"id": "frame", "shape": {"rect": [300, 4]}, "fill": "#2288ff", "at": [160, 190], "pinned": true}],
          "emitters": [{"on": "ball", "rate": 60, "life": 0.5, "speed": [20, 10], "size": [4, 0], "color": "#ffcc66"},
                       {"at": [160, 100], "start": "there", "count": 24, "gravity": [0, 200]}],
          "program": {"do": "sequence", "items": [{"do": "move_to", "object": "ball", "to": [240, 100], "duration": 1, "ease": "linear"}, {"do": "marker", "name": "there"},
                                                  {"do": "view_to", "at": [240, 100], "zoom": 4, "degrees": 30, "duration": 1}]}})json");
        expect(fatal(player.has_value()));
        std::map<double, std::string> kept;
        for (const double time : {0.0, 0.5, 1.2, 1.6, 2.0}) kept[time] = at(*player, time);
        for (const double time : {2.0, 0.5, 1.6, 0.0, 1.2}) expect(at(*player, time) == kept[time]) << time;
        mrender::DisplayList before, after;
        expect(fatal(player->record(seconds(0.99), before).has_value() && player->record(seconds(1.2), after).has_value()));
        const auto circles = [](const mrender::DisplayList& list) { return std::ranges::count_if(list.commands(), [](const mrender::Command& each) { return std::holds_alternative<mrender::FillRoundRect>(each); }); };
        expect(circles(after) >= 24 && circles(after) > circles(before)) << "the burst begins at its marker: " << circles(before) << ", " << circles(after);
    };

    "time turned back: what no later step moves is as it was, to the bit, its particles with it; what a later step moves goes on"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "ball", "shape": {"circle": 20}, "fill": "#ff8800", "at": [40, 40]},
            {"id": "word", "shape": {"rect": [80, 10]}, "fill": "#ffffff", "at": [160, 180]}],
          "emitters": [{"on": "ball", "rate": 90, "life": 0.6, "speed": 30, "size": 4, "color": "#ffcc66"}],
          "program": {"do": "sequence", "items": [
            {"do": "move_to", "object": "ball", "to": [40, 160], "duration": 1, "ease": "in_quad"},
            {"do": "move_to", "object": "ball", "to": [240, 160], "duration": 1},
            {"do": "parallel", "items": [{"do": "rewind", "to": 0.25, "duration": 1, "ease": "linear"}, {"do": "fade_in", "object": "word", "duration": 1}]}]}})json");
        expect(fatal(player.has_value()));
        expect(eq(player->duration().count(), 3.0));
        // At the rewind's end the stage is the one of its moment, and the word that time went on for.
        const std::string there = at(*player, 0.25), back = at(*player, 3.0);
        mrender::DisplayList then, now;
        expect(fatal(player->record(seconds(0.25), then).has_value() && player->record(seconds(3), now).has_value()));
        expect(now.commands().size() > then.commands().size()) << "the word is there now";
        expect(back != there && at(*player, 2.5) != back);
        // Half way back it is at (2 + 0.25) / 2: the same list there, the word apart.
        expect(at(*player, 2.5) != at(*player, 1.125)) << "the word comes in as the rest goes back";
        const auto unknown = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": 5}, "fill": "#fff"}], "program": {"do": "rewind", "to": "nowhere"}})json", {});
        expect(fatal(unknown.has_value()));
        const auto refused = document::Player::open(*unknown);
        expect(!refused.has_value() && says(refused.error(), "/program/to", "no marker `nowhere`"));
    };

    "words are set by a host with fonts: here they are refused with the way out; what is misspelt in the rest is said where it is"_test = [] {
        const auto read = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"text": "hanim"}, "fill": {"linear": [[0, 0], [1, 0]], "stops": ["#fff"]}}],
          "emitters": [{"count": 3, "on": "b"}, {"speed": 1}], "look": {"bloom": {"radios": 3}},
          "program": {"do": "pop_in", "object": "a", "each": 0.1}})json", {});
        expect(fatal(!read.has_value()));
        expect(says(read.error(), "/objects/0/shape/text", "host with fonts") && says(read.error(), "/objects/0/fill/stops", "two colours") && says(read.error(), "/emitters/0/on", "no object `b`") &&
               says(read.error(), "/emitters/1", "somewhere") && says(read.error(), "/look/bloom/radios", "not a field") && says(read.error(), "/program/each", "split"))
            << document::to_text(read.error());
    };

    "a text that is not JSON is said at the line and column it breaks at"_test = [] {
        const auto broken = document::read("{\"version\": 1,\n  \"objects\": [}\n}", {});
        expect(fatal(!broken.has_value()));
        expect(eq(document::to_text(broken.error()), std::string("line 2, column 15: the JSON breaks here")));
        const auto cut = document::read("{\"version\": 1", {});
        expect(!cut && eq(document::to_text(cut.error()), std::string("line 1, column 14: the JSON breaks here")));
    };

    "steps one inside another without end are refused at their place, not run out of stack"_test = [] {
        const auto times = [](std::string_view piece, int count) {
            std::string out;
            for (int n = 0; n < count; ++n) out += piece;
            return out;
        };
        const auto nested = [&](int depth) {
            return mlibs::testing::on_a_thread([&] { return hanim::document::read(R"({"version":1,"objects":[{"id":"a","shape":{"circle":4},"fill":"#fff"}],"program":)" + times(R"({"do":"sequence","items":[)", depth) +
                                             R"({"do":"pulse","object":"a"})" + times("]}", depth) + "}",
                                         {}); });
        };
        for (const int depth : {100000, 200, 34}) {
            const auto deep = nested(depth);
            expect(!deep && hanim::document::to_text(deep.error()).contains("deep")) << depth << ": " << (deep ? "read" : hanim::document::to_text(deep.error()));
        }
        const auto most = nested(30);
        expect(fatal(most.has_value())) << (most ? "" : hanim::document::to_text(most.error()));
        expect(mlibs::testing::on_a_thread([&] { return hanim::document::Player::open(*most).has_value(); }));
    };

    "what others' outlines make together is followed as they move: the four ways"_test = [] {
        // At 0.5 s the disc is over the card's middle; at 0 it is left of the card, not touching it.
        struct Way {
            std::string_view how;
            bool outside, middle, disc_alone, card;  // at the start: the disc; at half: the middle; at 0: the disc's place; the card
        };
        for (const auto& [how, apart, middle, lens, card] : {Way{"unite", true, true, true, true}, Way{"subtract", false, false, false, true},
                                                             Way{"intersect", false, true, false, false}, Way{"exclude", true, false, true, true}}) {
            auto player = opened(window(how));
            expect(fatal(player.has_value()));
            const Picture start(*player, 0), half(*player, 0.5);
            expect(eq(start.at(40, 100), lens)) << how << ": the disc's own place";
            expect(eq(start.at(100, 100), card)) << how << ": the card's";
            expect(eq(half.at(160, 100), middle)) << how << ": where the two are over one another";
            expect(eq(half.at(100, 60), how != "intersect")) << how << ": the card away from the disc";
            expect(!half.at(10, 10)) << how;
            (void)apart;
        }
        auto player = opened(window("subtract"));
        expect(fatal(player.has_value()));
        expect(eq(Picture(*player, 0).red(100, 100), 255)) << "the combination's own paint";
        expect(!Picture(*player, 0).at(40, 100)) << "what it is made of is not drawn";
        auto kept = opened(window("subtract", R"(, "keep": true)"));
        expect(fatal(kept.has_value()));
        expect(Picture(*kept, 0).at(40, 100)) << "unless it keeps them";
    };

    "an emitter on an object costs what is alive of it, not the program's length"_test = [] {
        const auto document = [](std::string_view after) {
            return std::format(R"json({{"version": 1, "size": [320, 200], "objects": [{{"id": "ball", "shape": {{"circle": 20}}, "fill": "#ff8800", "at": [40, 100]}}],
              "emitters": [{{"on": "ball", "rate": 60, "life": 0.5, "speed": 30, "size": 4, "color": "#ffcc66"}}],
              "program": {{"do": "sequence", "items": [{{"do": "move_to", "object": "ball", "to": [240, 100], "duration": 1, "ease": "linear"}}, {}]}}}})json",
                               after);
        };
        auto brief = opened(document(R"({"do": "wait", "duration": 2})"));
        // A million hours: 120 places a second of them all would be terabytes.
        auto endless = opened(document(R"({"do": "loop", "count": 1000000, "item": {"do": "wait", "duration": 3600}})"));
        expect(fatal(brief.has_value() && endless.has_value()));
        for (const double time : {0.5, 1.25, 2.5, 0.25, 1.0, 0.5}) expect(at(*endless, time) == at(*brief, time)) << "its grains born where the ball was: " << time;
        expect(!at(*endless, 1.8e9).empty());
        expect(at(*endless, 0.75) == at(*brief, 0.75)) << "and back";
        // And what is alive at once is bounded where it is written.
        const auto crowd = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": 5}, "fill": "#fff"}], "emitters": [{"at": [0, 0], "rate": 100000, "life": 600}],
          "program": {"do": "wait", "duration": 1}})json", {});
        expect(!crowd.has_value() && says(crowd.error(), "/emitters/0", "at once")) << (crowd ? "accepted" : document::to_text(crowd.error()));
    };

    "a chain of relations costs its length: each is found once a moment, however many name it"_test = [] {
        // Two discs, then forty objects each made of the two before it: what is named twice and asked anew each time
        // would be asked a hundred million times.
        std::string objects = R"json({"id": "o0", "shape": {"circle": 30}, "fill": "#2288ff", "at": [100, 100]},
            {"id": "o1", "shape": {"circle": 30}, "fill": "#2288ff", "at": [130, 100]})json";
        std::string takers = R"json(, {"id": "t0", "shape": {"circle": 4}, "fill": "#fff", "at": [20, 20]}, {"id": "t1", "shape": {"circle": 4}, "fill": "#fff", "at": [24, 28]})json";
        for (int index = 2; index < 42; ++index) {
            objects += std::format(R"(, {{"id": "o{}", "shape": {{"combine": {{"how": "unite", "of": ["o{}", "o{}"]}}}}, "fill": "#2288ff"}})", index, index - 1, index - 2);
            takers += std::format(R"(, {{"id": "t{}", "shape": {{"circle": 4}}, "fill": "#fff", "at": [{{"x": "t{}"}}, {{"y": "t{}"}}]}})", index, index - 1, index - 2);
        }
        auto player = opened(std::format(R"json({{"version": 1, "size": [320, 200], "objects": [{}{}],
          "program": {{"do": "move_to", "object": "o1", "to": [160, 100], "duration": 1, "ease": "linear"}}}})json", objects, takers));
        expect(fatal(player.has_value()));
        const Picture start(*player, 0);
        expect(start.at(100, 100) && start.at(150, 100) && !start.at(175, 100));
        const Picture end(*player, 1);
        expect(end.at(100, 100) && end.at(175, 100)) << "the last of them follows the second disc";
        expect(eq(player->combined(), std::size_t{80})) << "each found once at each of the two moments: " << player->combined();
    };

    "a moment is a function of the document and the time: sought or played, and combined only when what it is made of changed"_test = [] {
        auto player = opened(window("subtract"));
        expect(fatal(player.has_value()));
        std::map<double, std::string> played;
        for (const double time : {0.0, 0.25, 0.5, 0.75, 1.0}) played[time] = at(*player, time);
        for (const double time : {1.0, 0.25, 0.75, 0.0, 0.5}) expect(at(*player, time) == played[time]) << time;
        auto another = opened(window("subtract"));
        expect(fatal(another.has_value()));
        expect(at(*another, 0.75) == played[0.75]) << "sought at once";
        const std::size_t before = another->combined();
        expect(at(*another, 0.75) == played[0.75] && eq(another->combined(), before)) << "nothing changed: nothing combined";
        (void)at(*another, 0.5);
        expect(eq(another->combined(), before + 1));
        (void)at(*another, 1);
        const std::size_t ended = another->combined();
        (void)at(*another, 2), (void)at(*another, 3);
        expect(eq(another->combined(), ended)) << "held at the end: the same outlines";
        // Seen nearer and nearer, a thousand times: found once, on the curves themselves.
        std::string zoomed = window("subtract");
        const std::string_view move = R"({"do": "move_to", "object": "lens", "to": [280, 100], "duration": 1, "ease": "linear"})";
        zoomed.replace(zoomed.find(move), move.size(), R"({"do": "view_to", "at": [70, 100], "zoom": 1000, "duration": 1})");
        auto nearer = opened(zoomed);
        expect(fatal(nearer.has_value()));
        for (int frame = 0; frame <= 30; ++frame) (void)at(*nearer, frame / 30.0);
        expect(eq(nearer->combined(), std::size_t{1}));
    };

    "the result is an object like any other: moved from where its parts are, turned about the first's place, set down elsewhere"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "card", "shape": {"rect": [60, 40]}, "fill": "#2288ff", "at": [80, 60]},
            {"id": "lens", "shape": {"circle": 10}, "fill": "#ff8800", "at": [80, 60]},
            {"id": "ring", "shape": {"combine": {"how": "subtract", "of": ["card", "lens"]}}, "fill": "#ffffff"},
            {"id": "copy", "shape": {"combine": {"how": "subtract", "of": ["card", "lens"]}}, "fill": "#ffffff", "at": [240, 150], "scale": 2}],
          "program": {"do": "move_to", "object": "ring", "to": [80, 150], "duration": 1, "ease": "linear"}})json");
        expect(fatal(player.has_value()));
        const Picture start(*player, 0), end(*player, 1);
        expect(start.at(60, 60) && !start.at(80, 60)) << "at rest it lies exactly where its parts are";
        expect(!end.at(60, 60) && end.at(60, 150) && !end.at(80, 150));
        expect(start.at(190, 150) && !start.at(240, 150)) << "`at` sets it down elsewhere, twice as large";
    };

    "it follows what its parts become: turning, growing, a morph, and another combination"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "card", "shape": {"rect": [160, 100]}, "fill": "#2288ff", "at": [160, 100]},
            {"id": "lens", "shape": {"circle": 20}, "fill": "#ff8800", "at": [160, 100]},
            {"id": "bar", "shape": {"rect": [200, 10]}, "fill": "#ff8800", "at": [160, 70]},
            {"id": "wide", "shape": {"rect": [120, 30]}, "fill": "#ff8800", "hidden": true, "at": [160, 100]},
            {"id": "hole", "shape": {"combine": {"how": "unite", "of": ["lens", "bar"]}}, "fill": "#ffffff"},
            {"id": "window", "shape": {"combine": {"how": "subtract", "of": ["card", "hole"]}}, "fill": "#ff0000"}],
          "program": {"do": "sequence", "items": [{"do": "morph", "object": "lens", "into": "wide", "duration": 1, "ease": "linear"},
                                                  {"do": "rotate_to", "object": "bar", "degrees": 90, "duration": 1, "ease": "linear"}]}})json");
        expect(fatal(player.has_value()));
        const Picture start(*player, 0), morphed(*player, 1), turned(*player, 2);
        expect(!start.at(160, 100) && !start.at(100, 70) && start.at(115, 100)) << "the disc and the bar out of it";
        expect(!morphed.at(115, 100)) << "the disc is a wide bar now";
        expect(!turned.at(160, 135) && turned.at(100, 70)) << "the bar stands upright";
        expect(start.at(100, 70) == false && morphed.at(100, 70) == false);
    };

    "a combination morphed into a shape, a shape into a combination"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "card", "shape": {"rect": [100, 100]}, "fill": "#2288ff", "at": [80, 100]},
            {"id": "lens", "shape": {"circle": 20}, "fill": "#ff8800", "at": [80, 100]},
            {"id": "window", "shape": {"combine": {"how": "subtract", "of": ["card", "lens"]}}, "fill": "#ff0000"},
            {"id": "dot", "shape": {"circle": 30}, "fill": "#00ff00", "hidden": true, "at": [240, 100]},
            {"id": "box", "shape": {"rect": [20, 20]}, "fill": "#ffffff", "at": [240, 40]}],
          "program": {"do": "sequence", "items": [{"do": "wait", "duration": 0.5},
            {"do": "morph", "object": "window", "into": "dot", "duration": 1, "ease": "linear"},
            {"do": "morph", "object": "box", "into": "window", "duration": 1, "ease": "linear"}]}})json");
        expect(fatal(player.has_value()));
        const Picture before(*player, 0.25), start(*player, 0.5), end(*player, 1.5);
        expect(before.at(40, 100) && !before.at(80, 100)) << "the window, live";
        expect(start.at(40, 100) && !start.at(80, 100)) << "the morph begins where the window is";
        expect(end.at(240, 100) && !end.at(40, 100)) << "a disc where the dot is";
        // The window's own outline went on being what its parts make: a box morphed into it arrives as that.
        const Picture arrived(*player, 2.5);
        expect(arrived.at(40, 100) && !arrived.at(80, 100) && !arrived.at(240, 40)) << "the box is the window's shape now";
        expect(at(*player, 1.0) == at(*player, 1.0));
    };

    "a morph into a combination arrives at what it is then; one from it sets out from what it is then"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "a", "shape": {"rect": [60, 60]}, "fill": "#2288ff", "at": [100, 100]},
            {"id": "b", "shape": {"circle": 20}, "fill": "#ff8800", "at": [100, 100]},
            {"id": "frame", "shape": {"combine": {"how": "subtract", "of": ["a", "b"]}}, "fill": "#ff0000"},
            {"id": "tab", "shape": {"rect": [10, 10]}, "fill": "#ffffff", "at": [240, 100]}],
          "program": {"do": "parallel", "items": [
            {"do": "move_to", "object": "b", "to": [100, 20], "duration": 2, "ease": "linear"},
            {"do": "morph", "object": "tab", "into": "frame", "duration": 1, "ease": "linear"}]}})json");
        expect(fatal(player.has_value()));
        // At 1 s the disc is half way up: the tab has the frame's shape of that moment and keeps it.
        const Picture then(*player, 1), later(*player, 2);
        expect(then.at(100, 122) && !then.at(100, 74)) << "the hole has gone up with the disc";
        expect(later.at(100, 100)) << "the combination itself goes on";
    };

    "a ring, too few, a name that is not there or has no outline: each refused where it is, with the way out"_test = [] {
        const auto refused = [](std::string_view objects, std::string_view program = R"({"do": "wait", "duration": 1})", std::string_view more = "",
                                const document::Extensions& host = geometry()) {
            const auto read = document::read(std::format(R"json({{"version": 1, "objects": [{{"id": "a", "shape": {{"circle": 9}}, "fill": "#fff"}},
                {{"id": "b", "shape": {{"circle": 9}}, "fill": "#fff"}}, {}], {}"program": {}}})json", objects, more, program), host);
            expect(!read.has_value());
            return read ? document::Problems{} : read.error();
        };
        const auto made = [](std::string_view id, std::string_view of) {
            return std::format(R"({{"id": "{}", "shape": {{"combine": {{"how": "unite", "of": {}}}}}, "fill": "#fff"}})", id, of);
        };
        const auto one = refused(made("c", R"(["a"])"));
        expect(says(one, "/objects/2/shape/combine/of", "two objects or more")) << document::to_text(one);
        const auto unknown = refused(made("c", R"(["a", "z"])"));
        expect(says(unknown, "/objects/2/shape/combine/of/1", "no object `z`")) << document::to_text(unknown);
        const auto twice = refused(made("c", R"(["a", "a"])"));
        expect(says(twice, "/objects/2/shape/combine/of/1", "twice")) << document::to_text(twice);
        const auto how = refused(R"({"id": "c", "shape": {"combine": {"how": "add", "of": ["a", "b"]}}, "fill": "#fff"})");
        expect(says(how, "/objects/2/shape/combine/how", "unite")) << document::to_text(how);
        const auto ring = refused(made("c", R"(["a", "d"])") + "," + made("d", R"(["b", "c"])"));
        expect(says(ring, "/objects/2/shape/combine", "c → d → c") || says(ring, "/objects/3/shape/combine", "d → c → d")) << document::to_text(ring);
        const auto itself = refused(made("c", R"(["a", "c"])"));
        expect(says(itself, "/objects/2/shape/combine", "c → c")) << document::to_text(itself);
        const auto morphed = refused(made("c", R"(["a", "b"])"), R"({"do": "morph", "object": "a", "into": "c"})");
        expect(says(morphed, "/objects/2/shape/combine", "a (morphs into) → c → a")) << document::to_text(morphed);
        const auto emitter = refused(made("c", R"(["a", "dust"])"), R"({"do": "wait", "duration": 1})", R"("emitters": [{"id": "dust", "at": [10, 10]}], )");
        expect(says(emitter, "/objects/2/shape/combine/of/1", "`dust` is an emitter")) << document::to_text(emitter);
        document::Extensions shows = geometry();  // (a node is known where a world is read)
        shows.reads_world = document::world_reader;
        const auto node = refused(made("c", R"(["a", "ball"])"), R"({"do": "wait", "duration": 1})", R"("world": {"nodes": [{"id": "ball", "mesh": {"sphere": 1}}]}, )", shows);
        expect(says(node, "/objects/2/shape/combine/of/1", "a node of the world")) << document::to_text(node);
        document::Extensions functions = geometry();
        functions.function_reads = [](std::string_view) { return std::optional<std::string>(); };
        const auto graph = document::read(R"json({"version": 1, "objects": [{"id": "g", "shape": {"graph": {"functions": [{"y": "x"}]}}, "stroke": {"color": "#fff"}},
            {"id": "a", "shape": {"circle": 9}, "fill": "#fff"}, {"id": "c", "shape": {"combine": {"how": "unite", "of": ["g", "a"]}}, "fill": "#fff"}],
          "program": {"do": "wait", "duration": 1}})json", functions);
        expect(!graph && says(graph.error(), "/objects/2/shape/combine/of/0", "a graph")) << (graph ? "read" : document::to_text(graph.error()));
    };

    "a host without the geometry refuses it where it is, saying what to do"_test = [] {
        const auto read = document::read(window("subtract"), {});
        expect(!read && says(read.error(), "/objects/2/shape/combine", "draw the result as a `path`")) << (read ? "read" : document::to_text(read.error()));
    };

    "a coordinate taken, a line between two and the way one has gone: found at every moment from the others"_test = [] {
        auto player = opened(relations);
        expect(fatal(player.has_value()));
        const Picture begun(*player, 0), half(*player, 0.5), end(*player, 1.0);
        expect(begun.at(160, 40) && !begun.at(160, 100)) << "the pen stands at the dot's height, nothing gone yet";
        expect(half.at(220, 100)) << "half way: the pen is down with the dot and across";
        expect(half.at(130, 100)) << "the stroke between them";
        expect(half.at(190, 70)) << "the way it has gone, a straight slant";
        expect(!half.at(250, 130)) << "not the way it has not gone yet";
        expect(end.at(250, 130) && end.at(280, 160));
        expect(end.red(172, 52) > 200 && end.red(268, 148) < 128) << "a gradient along the stroke: red where it began, blue at its end";
        std::map<double, std::string> played;
        for (const double time : {0.0, 0.27, 0.5, 0.73, 1.0, 1.6}) played[time] = at(*player, time);
        for (const double time : {1.6, 0.27, 1.0, 0.0, 0.73, 0.5}) expect(at(*player, time) == played[time]) << time;
        auto another = opened(relations);
        expect(fatal(another.has_value()));
        expect(at(*another, 0.73) == played[0.73]) << "sought at once, the way found then";
    };

    "time turned back takes the way with it; a line and a trace morph into open paths"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "dot", "shape": {"circle": 8}, "fill": "#ff8800", "at": [40, 100]},
            {"id": "way", "shape": {"trace": {"of": "dot"}}, "stroke": {"color": "#ffffff", "width": 6}},
            {"id": "tie", "shape": {"line": [[40, 40], [280, 40]]}, "stroke": {"color": "#00ff00", "width": 6}},
            {"id": "flat", "shape": {"path": "M40 160L280 160"}, "stroke": {"color": "#00ff00", "width": 6}, "hidden": true}],
          "program": {"do": "sequence", "items": [{"do": "move_to", "object": "dot", "to": [280, 100], "duration": 1, "ease": "linear"},
            {"do": "rewind", "to": 0.25, "duration": 1, "ease": "linear"},
            {"do": "morph", "object": "tie", "into": "flat", "duration": 1, "ease": "linear"}]}})json");
        expect(fatal(player.has_value()));
        expect(Picture(*player, 1.0).at(250, 100) && !Picture(*player, 2.0).at(250, 100)) << "turned back to a quarter, the way is a quarter";
        expect(Picture(*player, 2.0).at(70, 100));
        expect(at(*player, 1.5) == at(*player, 1.5));
        const Picture tie(*player, 3.0);
        expect(tie.at(160, 160) && !tie.at(160, 40)) << "the line has become the flat one";
        auto drawn = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "dot", "shape": {"circle": 8}, "fill": "#ff8800", "at": [40, 100]},
            {"id": "way", "shape": {"trace": {"of": "dot", "until": 0.5}}, "stroke": {"color": "#ffffff", "width": 6}},
            {"id": "flat", "shape": {"path": "M40 160L280 160"}, "stroke": {"color": "#00ff00", "width": 6}, "hidden": true}],
          "program": {"do": "sequence", "items": [{"do": "move_to", "object": "dot", "to": [280, 100], "duration": 1, "ease": "linear"},
            {"do": "morph", "object": "way", "into": "flat", "duration": 1, "ease": "linear"}]}})json");
        expect(fatal(drawn.has_value()));
        expect(Picture(*drawn, 1.0).at(120, 100) && !Picture(*drawn, 1.0).at(200, 100)) << "it stops where it is told to";
        const Picture way(*drawn, 2.0);
        expect(!way.at(70, 100) && way.at(250, 160)) << "and morphs into the flat one";
    };

    "what takes its place is still an object: it morphs where it stands, is part of a combination there, and its grains are born there"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "dot", "shape": {"circle": 8}, "fill": "#ff8800", "at": [60, 40]},
            {"id": "pen", "shape": {"circle": 14}, "fill": "#ffffff", "at": [200, {"y": "dot", "plus": 10}]},
            {"id": "square", "shape": {"rect": [40, 40]}, "fill": "#ffffff", "at": [20, 20], "hidden": true},
            {"id": "card", "shape": {"rect": [60, 60]}, "fill": "#2288ff", "at": [100, 150]},
            {"id": "hole", "shape": {"circle": 10}, "fill": "#ff8800", "at": [100, {"y": "dot"}]},
            {"id": "window", "shape": {"combine": {"how": "subtract", "of": ["card", "hole"]}}, "fill": "#ff0000"}],
          "emitters": [{"on": "pen", "rate": 0, "count": 30, "start": 0.5, "life": 2, "speed": 0, "size": 6, "color": "#00ff00"}],
          "program": {"do": "parallel", "items": [{"do": "move_to", "object": "dot", "to": [60, 150], "duration": 1, "ease": "linear"},
                                                  {"do": "morph", "object": "pen", "into": "square", "duration": 1, "ease": "linear"}]}})json");
        expect(fatal(player.has_value()));
        const Picture start(*player, 0), end(*player, 1);
        expect(start.at(200, 50)) << "it stands ten below the dot";
        expect(end.at(20, 160) && end.at(38, 178) && !end.at(20, 20)) << "morphed into the square: across to its place, the height still the dot's";
        expect(start.at(100, 150) && !end.at(100, 150)) << "the hole has come down into the card";
        mrender::DisplayList list;
        expect(player->record(seconds(1.0), list).has_value());
        std::size_t born = 0;
        for (const mrender::Command& command : list.commands())
            if (const auto* grain = std::get_if<mrender::FillRoundRect>(&command))
                born += std::abs(grain->rect.x + 3 - 110) < 2 && std::abs(grain->rect.y + 3 - 105) < 2;  // where it was at 0.5 s: half way across
        expect(eq(born, std::size_t{30})) << "born where the object stood then";
    };

    "what is taken is not moved by its own steps, and each refusal says what to do"_test = [] {
        const auto refused = [](std::string_view objects, std::string_view program = R"({"do": "wait", "duration": 1})", std::string_view more = "") {
            const auto read = document::read(std::format(R"json({{"version": 1, "objects": [{{"id": "a", "shape": {{"circle": 9}}, "fill": "#fff"}},
                {{"id": "b", "shape": {{"circle": 9}}, "fill": "#fff"}}, {}], {}"program": {}}})json", objects, more, program), geometry());
            expect(!read.has_value());
            return read ? document::Problems{} : read.error();
        };
        constexpr std::string_view follower = R"({"id": "c", "shape": {"circle": 5}, "fill": "#fff", "at": [20, {"y": "a"}]})";
        constexpr std::string_view tie = R"({"id": "c", "shape": {"line": ["a", "b"]}, "stroke": {"color": "#fff"}})";
        const auto moved = refused(follower, R"({"do": "move_to", "object": "c", "to": [1, 2]})");
        expect(says(moved, "/program", "`move_to` moves y, which `c` takes from `a`: move `a` instead, or move_by [dx, 0] alone")) << document::to_text(moved);
        const auto lifted = refused(follower, R"({"do": "rise_in", "object": "c"})");
        expect(says(lifted, "/program", "`rise_in` moves y")) << document::to_text(lifted);
        const auto across = refused(follower, R"({"do": "sequence", "items": [{"do": "move_by", "object": "c", "by": [30, 0]}, {"do": "move_by", "object": "c", "by": [0, 3]}]})");
        expect(across.size() == 1 && across.front().where == "/program/items/1") << "across is its own: " << document::to_text(across);
        const auto turned = refused(tie, R"({"do": "rotate_to", "object": "c", "degrees": 9})");
        expect(says(turned, "/program", "`c` is a line")) << document::to_text(turned);
        const auto placed = refused(R"({"id": "c", "shape": {"line": ["a", "b"]}, "fill": "#fff", "at": [1, 1]})");
        expect(says(placed, "/objects/2/at", "a line stands between its ends") && says(placed, "/objects/2", "no `fill`")) << document::to_text(placed);
        const auto nowhere = refused(R"({"id": "c", "shape": {"line": ["a", "z"]}, "stroke": {"color": "#fff"}})");
        expect(says(nowhere, "/objects/2/shape/line/1", "no object or node `z`")) << document::to_text(nowhere);
        const auto of_line = refused(std::string(tie) + R"(,{"id": "d", "shape": {"trace": {"of": "c"}}, "stroke": {"color": "#fff"}})");
        expect(says(of_line, "/objects/3/shape/trace/of", "`c` is a line")) << document::to_text(of_line);
        const auto carried = refused(tie, R"({"do": "wait", "duration": 1})", R"("emitters": [{"on": "c"}], )");
        expect(says(carried, "/emitters/0/on", "put it on an end")) << document::to_text(carried);
        const auto into = refused(follower, R"({"do": "morph", "object": "b", "into": "c"})");
        expect(says(into, "/program", "morph into one that stands where it is written")) << document::to_text(into);
        const auto ring = refused(R"({"id": "c", "shape": {"circle": 5}, "fill": "#fff", "at": [20, {"y": "d"}]}, {"id": "d", "shape": {"circle": 5}, "fill": "#fff", "at": [{"x": "c"}, 9]})");
        expect(says(ring, "/objects/2/at", "a ring: c → d → c")) << document::to_text(ring);
        const auto node = refused(R"({"id": "c", "shape": {"circle": 5}, "fill": "#fff", "at": {"node": "spark"}})");
        expect(says(node, "/objects/2/at/node", "this document has none")) << document::to_text(node);
        const auto words = refused(R"({"id": "c", "shape": {"circle": 5}, "fill": "#fff", "at": [{"z": 1}, 2]})");
        expect(says(words, "/objects/2/at/0", "`plus` to stand off it")) << document::to_text(words);
        const auto marker = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": 9}, "fill": "#fff"},
            {"id": "w", "shape": {"trace": {"of": "a", "from": "never"}}, "stroke": {"color": "#fff"}}], "program": {"do": "wait", "duration": 1}})json", geometry());
        expect(fatal(marker.has_value())) << (marker ? "" : document::to_text(marker.error()));
        const auto unmade = document::Player::open(*marker);
        expect(!unmade && says(unmade.error(), "/objects/1/shape/trace/from", "no marker `never`"));
        const auto bare = document::read(relations, {});
        expect(!bare && says(bare.error(), "/objects/1/at", "write numbers [x, y]") && says(bare.error(), "/objects/2/shape/line", "draw it as a `path`"))
            << (bare ? "read" : document::to_text(bare.error()));
    };

    "nothing in common is an empty outline, not a refusal; morphed from and into it too"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "a", "shape": {"circle": 20}, "fill": "#fff", "at": [60, 100]},
            {"id": "b", "shape": {"circle": 20}, "fill": "#fff", "at": [260, 100]},
            {"id": "both", "shape": {"combine": {"how": "intersect", "of": ["a", "b"]}}, "fill": "#ff0000", "stroke": {"color": "#00ff00", "width": 6}},
            {"id": "star", "shape": {"star": {"outer": 30}}, "fill": "#fff", "hidden": true, "at": [160, 100]},
            {"id": "into", "shape": {"rect": [20, 20]}, "fill": "#fff", "at": [160, 40]}],
          "program": {"do": "sequence", "items": [{"do": "morph", "object": "both", "into": "star", "duration": 1, "ease": "linear"},
                                                  {"do": "wait", "duration": 1}]}})json");
        expect(fatal(player.has_value()));
        const Picture start(*player, 0), end(*player, 1);
        expect(!start.at(160, 100) && !start.at(60, 100)) << "nothing: neither fill nor stroke";
        expect(end.at(160, 100)) << "and it grows into the star";
        auto other = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "a", "shape": {"circle": 20}, "fill": "#fff", "at": [60, 100]},
            {"id": "b", "shape": {"circle": 20}, "fill": "#fff", "at": [260, 100]},
            {"id": "both", "shape": {"combine": {"how": "intersect", "of": ["a", "b"]}}, "fill": "#ff0000"},
            {"id": "into", "shape": {"rect": [20, 20]}, "fill": "#fff", "at": [160, 40]}],
          "program": {"do": "morph", "object": "into", "into": "both", "duration": 1, "ease": "linear"}})json");
        expect(fatal(other.has_value()));
        expect(Picture(*other, 0).at(160, 40) && !Picture(*other, 1).at(160, 40)) << "a shape morphed into nothing closes away";
    };
}};
