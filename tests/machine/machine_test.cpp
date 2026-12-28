// hanim.machine (HA1, D-358): a statechart's states playing sources, handed over by eased crossfades — the weights
// along a fade, an interrupted fade continuous in value and rate, layers apart, a play's time looped or held, any
// instant sought again to the same bits, and the refusals with their way out.
import std;
import hanim.core;
import hanim.machine;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace hm = hanim::machine;
namespace sc = mlibs::statechart;
using hanim::seconds;

namespace {

// A button: idle ⇄ hover on `hovered`, a 0.25 s smoothstep crossfade; hover → press on the trigger `press`, a cut;
// press → hover after its 0.4 s clip, held at its end.
struct Button {
    std::shared_ptr<hm::Description> description;
    sc::InputId hovered, press;
    sc::StateId idle, hover, pressed;
};

Button button() {
    sc::Builder b;
    Button out;
    out.hovered = b.boolean("hovered");
    out.press = b.trigger("press");
    out.idle = b.state("idle");
    out.hover = b.state("hover");
    out.pressed = b.state("pressed");
    b.transition({.from = out.idle, .to = out.hover, .when = sc::Condition::is(out.hovered)});
    b.transition({.from = out.hover, .to = out.idle, .when = !sc::Condition::is(out.hovered)});
    b.transition({.from = out.hover, .to = out.pressed, .when = sc::Condition::fired(out.press)});
    b.transition({.from = out.pressed, .to = out.hover, .after = sc::flicks(0.4)});
    auto chart = b.build();
    expect(chart.has_value()) << (chart ? "" : chart.error().text());
    out.description = std::make_shared<hm::Description>();
    out.description->chart = std::move(*chart);
    out.description->plays = {std::nullopt, hm::Play{.source = 10}, hm::Play{.source = 11, .length = seconds{1.0}},
                              hm::Play{.source = 12, .length = seconds{0.4}, .loop = false}};
    out.description->blends = {hm::Blend{.fade = seconds{0.25}}, hm::Blend{.fade = seconds{0.25}}, hm::Blend{.fade = seconds{0}}, hm::Blend{.fade = seconds{0.1}}};
    return out;
}

double weight_of(const hm::Machine& machine, std::uint32_t source) {
    double total = 0;
    for (const auto& s : machine.sources())
        if (s.source == source) total += s.weight;
    return total;
}

double sum_of(const hm::Machine& machine) {
    double total = 0;
    for (const auto& s : machine.sources()) total += s.weight;
    return total;
}

}  // namespace

static UTest cases{"hanim machine", [] {
    "a crossfade: the incoming state's weight along its ease, the outgoing's the rest, their times from their entries"_test = [] {
        const Button m = button();
        auto machine = hm::Machine::start(m.description);
        expect(machine.has_value()) << (machine ? "" : machine.error().text());
        if (!machine) return;
        expect(eq(machine->sources().size(), std::size_t{1}) && machine->sources()[0].source == 10u);
        machine->advance(seconds{1.0});
        expect(machine->set(m.hovered, 1).has_value());
        for (const double along : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            if (along > 0) machine->advance(seconds{0.25 / 4});
            const double expected = hanim::ease::smoothstep(along);
            expect(std::abs(weight_of(*machine, 11) - expected) < 1e-9) << along << ": " << weight_of(*machine, 11);
            expect(std::abs(sum_of(*machine) - 1) < 1e-12);
        }
        expect(eq(machine->sources().size(), std::size_t{1})) << "the fade done, the outgoing state gone";
        expect(std::abs(machine->sources()[0].time.count() - 0.25) < 1e-6) << "hover's clip from its entry";
    };

    "an interrupted fade blends on from the mix as it was: no jump in a weight, nor in its rate"_test = [] {
        const Button m = button();
        auto machine = *hm::Machine::start(m.description);
        expect(machine.set(m.hovered, 1).has_value());
        const double step = 1e-4;
        machine.advance(seconds{0.1 - step});
        const double before = weight_of(machine, 10);
        machine.advance(seconds{step});
        const double at = weight_of(machine, 10);
        expect(machine.set(m.hovered, 0).has_value());  // back to idle at 0.1 s, hover half faded in
        const double after_write = weight_of(machine, 10);
        machine.advance(seconds{step});
        const double after = weight_of(machine, 10);
        expect(std::abs(after_write - at) < 1e-12) << "the write itself moves no weight";
        const double rate_before = (at - before) / step, rate_after = (after - at) / step;
        expect(std::abs(rate_after - rate_before) < 0.05 * std::abs(rate_before) + 1e-3) << rate_before << " then " << rate_after;
        // Two idle entries and hover between them: three sources, summing to one.
        expect(eq(machine.sources().size(), std::size_t{3}) && std::abs(sum_of(machine) - 1) < 1e-12);
    };

    "states passed through in one instant show nothing; interrupted more often than a layer keeps entries, what shows most stays"_test = [] {
        // Four states round and round while `on`, a write turning them all the way about and more.
        sc::Builder chart;
        const sc::InputId place = chart.number("place");
        std::array<sc::StateId, 4> states{};
        for (std::size_t each = 0; each < states.size(); ++each) states[each] = chart.state(std::format("s{}", each));
        auto description = std::make_shared<hm::Description>();
        description->plays = {std::nullopt};
        for (std::uint32_t each = 0; each < states.size(); ++each) {
            // Up to the place asked, one state after another, and back down.
            if (each + 1 < states.size()) chart.transition({.from = states[each], .to = states[each + 1], .when = sc::Condition::compare(place, sc::Compare::greater, each + 0.5)}), description->blends.push_back({.fade = seconds{0.25}});
            if (each > 0) chart.transition({.from = states[each], .to = states[each - 1], .when = sc::Condition::compare(place, sc::Compare::less, each - 0.5)}), description->blends.push_back({.fade = seconds{0.25}});
            description->plays.push_back(hm::Play{.source = each});
        }
        auto built = chart.build();
        expect(fatal(built.has_value())) << (built ? "" : built.error().text());
        description->chart = std::move(*built);
        auto machine = hm::Machine::start(description);
        expect(fatal(machine.has_value())) << (machine ? "" : machine.error().text());
        machine->advance(seconds{1.0});
        expect(machine->set(place, 3).has_value());
        machine->advance(seconds{0.125});
        expect(eq(machine->sources().size(), std::size_t{2}) && std::abs(weight_of(*machine, 0) - 0.5) < 1e-9 && std::abs(weight_of(*machine, 3) - 0.5) < 1e-9)
            << "0 → 1 → 2 → 3 at once: the first fades into the last, those between show nothing";
        // Turned back and forth every frame for a second: at the instant of a write nothing that shows jumps. What a
        // full layer lets go is the least of its eight shares, so no more than an eighth.
        machine->advance(seconds{1.0});
        double furthest = 0;
        for (int frame = 0; frame < 60; ++frame) {
            std::array<double, 4> before{};
            for (std::uint32_t each = 0; each < before.size(); ++each) before[each] = weight_of(*machine, each);
            expect(machine->set(place, frame % 2 == 0 ? 2 : 3).has_value());
            for (std::uint32_t each = 0; each < before.size(); ++each) furthest = std::max(furthest, std::abs(weight_of(*machine, each) - before[each]));
            expect(machine->sources().size() <= hm::Machine::most && std::abs(sum_of(*machine) - 1) < 1e-12);
            machine->advance(seconds{1.0 / 60});
        }
        std::println("interrupted every frame for a second, a share jumps by {:.4f} at most at a write", furthest);
        expect(furthest < 0.125);
    };

    "a cut, a dwell, a play held at its end"_test = [] {
        const Button m = button();
        auto machine = *hm::Machine::start(m.description);
        expect(machine.set(m.hovered, 1).has_value());
        machine.advance(seconds{1.0});
        expect(machine.fire(m.press).has_value());
        expect(eq(machine.sources().size(), std::size_t{1}) && machine.sources()[0].source == 12u) << "a cut: the pressed state alone";
        machine.advance(seconds{0.35});
        expect(std::abs(machine.sources()[0].time.count() - 0.35) < 1e-6);
        machine.advance(seconds{0.1});  // the dwell falls due at 0.4 s: back to hover over 0.1 s
        expect(machine.run().active(m.hover));
        double held = -1;
        for (const auto& s : machine.sources())
            if (s.source == 12) held = s.time.count();
        expect(std::abs(held - 0.4) < 1e-9) << "held at its end while it fades out: " << held;
    };

    "layers: each region of a parallel state crossfades its own child"_test = [] {
        sc::Builder b;
        const auto walk = b.boolean("walk"), aim = b.boolean("aim");
        const auto body = b.parallel("body");
        const auto legs = b.state("legs", body), arms = b.state("arms", body);
        const auto stand = b.state("stand", legs), stride = b.state("stride", legs);
        const auto rest = b.state("rest", arms), point = b.state("point", arms);
        b.transition({.from = stand, .to = stride, .when = sc::Condition::is(walk)});
        b.transition({.from = rest, .to = point, .when = sc::Condition::is(aim)});
        auto chart = b.build();
        expect(chart.has_value());
        if (!chart) return;
        auto description = std::make_shared<hm::Description>();
        description->chart = std::move(*chart);
        description->plays.resize(description->chart.states());
        description->plays[stand.index] = hm::Play{.source = 1};
        description->plays[stride.index] = hm::Play{.source = 2};
        description->plays[rest.index] = hm::Play{.source = 3};
        description->plays[point.index] = hm::Play{.source = 4};
        description->layers = {legs, arms};
        description->blend = {.fade = seconds{0.2}};
        auto machine = *hm::Machine::start(description);
        expect(machine.set(walk, 1).has_value());
        machine.advance(seconds{0.1});
        expect(std::abs(weight_of(machine, 2) - 0.5) < 1e-9 && std::abs(weight_of(machine, 3) - 1) < 1e-12) << "the arms untouched";
        expect(machine.set(aim, 1).has_value());
        machine.advance(seconds{0.1});
        expect(std::abs(weight_of(machine, 2) - 1) < 1e-12 && std::abs(weight_of(machine, 4) - 0.5) < 1e-9);
        for (const auto& s : machine.sources()) expect(s.layer == (s.source <= 2 ? 0 : 1));
    };

    "a machine is a function of its inputs' timeline: played twice the same bits, any instant sought again exactly"_test = [] {
        const Button m = button();
        const auto play = [&](std::vector<std::uint64_t>* frames) {
            auto machine = *hm::Machine::start(m.description);
            // Each frame: time on, then the writes at its instant, then the machine there (an instant's state holds
            // every write at it).
            for (int frame = 0; frame < 600; ++frame) {
                machine.advance(seconds{1.0 / 120});
                if (frame % 37 == 5) expect(machine.set(m.hovered, frame % 74 == 5 ? 1 : 0).has_value());
                if (frame % 53 == 20) expect(machine.fire(m.press).has_value());
                if (frames) frames->push_back(machine.digest());
            }
            return machine;
        };
        std::vector<std::uint64_t> frames;
        auto machine = play(&frames);
        expect(machine.digest() == play(nullptr).digest());
        std::mt19937 order(11);
        for (int visit = 0; visit < 200; ++visit) {
            const int frame = static_cast<int>(order() % frames.size());
            expect(machine.seek(seconds{(frame + 1) / 120.0}).has_value());
            expect(machine.digest() == frames[static_cast<std::size_t>(frame)]) << "frame " << frame;
        }
    };

    "bindings (HA2): a property takes its input's mapped value at each safe point; both ways, its changes write the input back"_test = [] {
        sc::Builder b;
        const auto speed = b.number("speed"), open = b.boolean("open");
        (void)b.state("still");
        auto chart = b.build();
        expect(chart.has_value());
        if (!chart) return;
        auto description = std::make_shared<hm::Description>();
        description->chart = std::move(*chart);
        description->bindings = {
            {.property = "blur", .input = speed, .map = {.kind = hm::Map::Kind::range, .from0 = 0, .from1 = 10, .to0 = 0, .to1 = 8}},
            {.property = "lean", .input = speed, .map = {.kind = hm::Map::Kind::curve, .from0 = 0, .from1 = 10, .to0 = -1, .to1 = 1, .ease = hanim::ease::smoothstep}, .both_ways = true},
            {.property = "door", .input = open, .both_ways = true},
        };
        auto machine = *hm::Machine::start(description);
        std::array<double, 3> values{};
        expect(machine.set(speed, 2.5).has_value());
        machine.bound(values);
        expect(std::abs(values[0] - 2) < 1e-12 && std::abs(values[1] - (-1 + 2 * hanim::ease::smoothstep(0.25))) < 1e-12) << values[0] << " " << values[1];
        expect(machine.set(speed, 40).has_value());
        machine.bound(values);
        expect(std::abs(values[0] - 8) < 1e-12) << "clamped at the stretch's end";
        // Both ways: a person leans it to 0.3; the input follows, and the property reads back the same.
        expect(machine.property_changed(1, 0.3).has_value());
        machine.bound(values);
        expect(std::abs(values[1] - 0.3) < 1e-12) << values[1];
        expect(machine.run().value(speed) > 5 && machine.run().value(speed) < 10);
        expect(machine.property_changed(2, 0.7).has_value() && machine.run().value(open) == 1) << "a boolean takes the nearer value";
        const auto one_way = machine.property_changed(0, 3);
        expect(!one_way && one_way.error().code == hm::Errc::binding && !one_way.error().way().empty());
        // A two-way binding over a curve that turns back has no inverse: refused when started.
        auto turning = std::make_shared<hm::Description>(*description);
        turning->bindings[1].map.ease = hanim::ease::out_back;
        const auto refused = hm::Machine::start(turning);
        expect(!refused && refused.error().code == hm::Errc::binding);
    };

    "a description that does not hold is refused, each with its way out"_test = [] {
        const Button m = button();
        auto wrong = std::make_shared<hm::Description>(*m.description);
        wrong->layers = {m.idle};
        auto refused = hm::Machine::start(wrong);
        expect(!refused && refused.error().code == hm::Errc::layer && !refused.error().way().empty());
        wrong = std::make_shared<hm::Description>(*m.description);
        wrong->blends[0].fade = seconds{-1};
        refused = hm::Machine::start(wrong);
        expect(!refused && refused.error().code == hm::Errc::blend);
        wrong = std::make_shared<hm::Description>(*m.description);
        wrong->plays.resize(40);
        refused = hm::Machine::start(wrong);
        expect(!refused && refused.error().code == hm::Errc::table);
    };
    "a machine document (machine@1): its chart, what each state plays by name, fades, a binding, a trial and its spans"_test = [] {
        const auto file = hm::read(R"({ "$format": "machine@1", "machine": {
  "inputs": [{ "name": "hovered", "type": "boolean" }, { "name": "press", "type": "trigger" }],
  "states": [{ "name": "idle", "play": { "source": "rest" } },
             { "name": "hover", "play": { "source": "glow", "length": 1 } },
             { "name": "pressed", "play": { "source": "squash", "length": 0.4, "loop": false } }],
  "transitions": [{ "from": "idle", "to": "hover", "when": { "input": "hovered", "is": true }, "fade": 0.25 },
                  { "from": "hover", "to": "idle", "when": { "not": { "input": "hovered", "is": true } } },
                  { "from": "hover", "to": "pressed", "when": { "input": "press", "fired": true }, "fade": 0 },
                  { "from": "pressed", "to": "hover", "after": 0.4, "ease": "out_cubic" }],
  "blend": { "fade": 0.1 },
  "bindings": [{ "property": "glow", "input": "hovered", "map": { "from": [0, 1], "to": [0, 8] } }],
  "trial": [{ "at": 1.2, "fire": "press" }, { "at": 0.5, "set": "hovered", "value": true }],
  "length": 2.5 } })", "button.machine.xdef.json");
        expect(file.has_value()) << (file ? "" : file.error().text());
        if (!file) return;
        expect(file->sources == std::vector<std::string>{"rest", "glow", "squash"}) << "sources in the order they are named";
        const auto& d = *file->description;
        const auto pressed = d.chart.state("pressed");
        expect(pressed && d.plays[pressed->index] && d.plays[pressed->index]->source == 2u && !d.plays[pressed->index]->loop);
        expect(eq(d.blends.size(), std::size_t{4}) && d.blends[0].fade.count() == 0.25 && d.blends[1].fade.count() == 0.1 && d.blends[2].fade.count() == 0);
        expect(eq(file->trial.size(), std::size_t{2}) && file->trial[0].at.count() == 0.5) << "the trial in time order";
        // Tried to 1.0: hovering (faded in by 0.75), the glow bound to 8.
        auto at = hm::tried(*file, seconds{1.0});
        expect(at.has_value() && at->run().active(*d.chart.state("hover")));
        std::array<double, 1> glow{};
        if (at) at->bound(glow);
        expect(glow[0] == 8);
        // The spans: idle to 0.5, hover to 1.2, pressed to 1.6 (its dwell), hover again to the end.
        const auto spans = hm::spans(*file);
        expect(spans.has_value());
        if (!spans) return;
        std::vector<std::string> said;
        for (const auto& span : *spans) said.push_back(std::format("{} {:.2f}-{:.2f}", d.chart.name(span.state), span.from.count(), span.to.count()));
        expect(said == std::vector<std::string>{"idle 0.00-0.50", "hover 0.50-1.20", "pressed 1.20-1.60", "hover 1.60-2.50"}) << [&] {
            std::string all;
            for (const auto& one : said) all += one + "; ";
            return all;
        }();
    };

    "conditions as text, a batch, an internal transition (CV1.3): the same run, one change, the layers left alone"_test = [] {
        // One machine written twice: its conditions structured, and as text.
        constexpr std::string_view head = R"json({ "$format": "machine@1", "machine": {
  "inputs": [{ "name": "hovered", "type": "boolean" }, { "name": "speed", "type": "number" }],
  "events": ["tap"],
  "states": [{ "name": "idle", "play": { "source": "rest" } }, { "name": "run", "play": { "source": "run", "length": 1 } }],)json";
        const auto structured = hm::read(std::string(head) + R"json(
  "transitions": [{ "from": "idle", "to": "run", "when": { "all": [{ "input": "hovered", "is": true }, { "input": "speed", ">": 2 }] }, "fade": 0.25 },
                  { "from": "run", "to": "idle", "when": { "input": "speed", "<=": 2 } },
                  { "from": "run", "on": "tap" }] } })json", "structured.machine.xdef.json");
        const auto text = hm::read(std::string(head) + R"json(
  "transitions": [{ "from": "idle", "to": "run", "when": "hovered && speed > 2", "fade": 0.25 },
                  { "from": "run", "to": "idle", "when": "speed <= 2" },
                  { "from": "run", "on": "tap" }] } })json", "text.machine.xdef.json");
        expect(fatal(structured.has_value() && text.has_value())) << (structured ? (text ? "" : text.error().text()) : structured.error().text());
        auto one = hm::Machine::start(structured->description), two = hm::Machine::start(text->description);
        expect(fatal(one.has_value() && two.has_value()));
        const sc::Chart& chart = text->description->chart;
        const sc::InputId hovered = *chart.input("hovered"), speed = *chart.input("speed");
        const sc::StateId run = *chart.state("run");
        // Hovered and fast in one batch on one machine, one write after the other on the twin: the same run, the
        // batch one change of the recording (its writes and its commit at one instant).
        const std::array<sc::Write, 2> both{sc::Write{hovered, 1}, sc::Write{speed, 3}};
        one->advance(seconds{0.5});
        two->advance(seconds{0.5});
        expect(one->apply(both).has_value());
        expect(two->set(hovered, 1).has_value() && two->set(speed, 3).has_value());
        expect(one->run().active(run) && two->run().active(run));
        expect(eq(one->digest(), two->digest())) << "the batch takes what the two writes take, at the same instant";
        // Mid-fade, the event answered by the internal transition: nothing exited or entered, the fade goes on.
        one->advance(seconds{0.1});
        const auto before = one->head();
        expect(fatal(before.has_value()));
        expect(before->progress < 1);
        expect(one->send(*chart.event("tap")).has_value());
        const auto after = one->head();
        expect(fatal(after.has_value()));
        expect(after->state == run && after->at == before->at && after->progress == before->progress) << "an internal transition hands nothing over";
        expect(one->run().entered(run) == sc::flicks(0.5)) << "nor re-enters its state";
        // Sought back and forth through the batch and the event: the same bits.
        const std::uint64_t now = one->digest();
        expect(one->seek(seconds{0.2}).has_value() && !one->run().active(run));
        expect(one->seek(seconds{0.6}).has_value() && eq(one->digest(), now));
        // A chain that never settles (a ⇄ b while `spin` holds) takes more steps than the effects kept: the layer
        // follows the run, its newest entry the state the run stopped in.
        sc::Builder b;
        const auto spin = b.boolean("spin");
        const auto a = b.state("a"), other = b.state("b");
        b.transition({.from = a, .to = other, .when = sc::Condition::is(spin)});
        b.transition({.from = other, .to = a, .when = sc::Condition::is(spin)});
        auto spinning = std::make_shared<hm::Description>();
        auto built = b.build();
        expect(fatal(built.has_value()));
        spinning->chart = std::move(*built);
        auto looped = hm::Machine::start(spinning);
        expect(fatal(looped.has_value()));
        expect(looped->set(spin, 1).has_value() && looped->run().stalled());
        const auto stopped = looped->head();
        expect(fatal(stopped.has_value()));
        expect(looped->run().active(stopped->state)) << "the layer's newest entry is the state the run is in";
    };

    "a machine document that does not read: each problem at its pointer, with its way out"_test = [] {
        const auto problem = [](std::string_view text) {
            const auto file = hm::read(text, "x.machine.xdef.json");
            return file ? std::string() : file.error().text();
        };
        const std::string wrong_format = problem(R"({ "$format": "timeline@1", "machine": { "states": [{ "name": "a" }] } })");
        expect(wrong_format.contains("machine.format") && wrong_format.contains("/$format")) << wrong_format;
        const std::string unknown = problem(R"({ "$format": "machine@1", "machine": { "states": [{ "name": "a", "play": { "source": "s", "volume": 1 } }] } })");
        expect(unknown.contains("/machine/states/0/play/volume") && unknown.contains("`source`")) << unknown;
        const std::string not_listed = problem(R"({ "$format": "machine@1", "machine": { "sources": ["one"], "states": [{ "name": "a", "play": { "source": "two" } }] } })");
        expect(not_listed.contains("/machine/states/0/play/source") && not_listed.contains("not one of `sources`")) << not_listed;
        const std::string set_trigger = problem(R"({ "$format": "machine@1", "machine": { "inputs": [{ "name": "t", "type": "trigger" }],
  "states": [{ "name": "a" }], "trial": [{ "at": 0, "set": "t", "value": 1 }] } })");
        expect(set_trigger.contains("/machine/trial/0/set") && set_trigger.contains("fire")) << set_trigger;
        const std::string bad_ease = problem(R"({ "$format": "machine@1", "machine": { "states": [{ "name": "a" }, { "name": "b" }],
  "transitions": [{ "from": "a", "to": "b", "ease": "wiggly" }] } })");
        expect(bad_ease.contains("/machine/transitions/0/ease") && bad_ease.contains("cubic-bezier")) << bad_ease;
        const std::string chart_problem = problem(R"({ "$format": "machine@1", "machine": { "states": [{ "name": "a" }], "colour": 1 } })");
        expect(chart_problem.contains("/machine/colour") && chart_problem.contains("`bindings`")) << "the chart's reader names hanim's keys too: " << chart_problem;
    };

    "a machine's image resumed goes on to the same bits, mid-fade and with the entries it had"_test = [] {
        const Button d = button();
        auto machine = hm::Machine::start(d.description);
        expect(machine.has_value());
        if (!machine) return;
        (void)machine->set(d.hovered, 1);
        machine->advance(seconds{0.1});  // idle → hover is fading in
        (void)machine->set(d.hovered, 0);
        machine->advance(seconds{0.05});  // and back before it was done: three entries
        const hm::Image image = machine->image();
        expect(image.layers.size() == 1u && image.layers.front().size() >= 2u) << "the fades are in the image";
        auto again = hm::Machine::resume(d.description, image);
        expect(again.has_value()) << (again ? "" : again.error().text());
        if (!again) return;
        expect(again->digest() == machine->digest()) << "the same at the instant";
        const auto head = again->head();
        expect(head.has_value() && head->progress < 1.0) << "a fade still going";
        for (int step = 0; step < 90; ++step) {
            if (step == 7) (void)machine->set(d.hovered, 1), (void)again->set(d.hovered, 1);
            if (step == 40) (void)machine->fire(d.press), (void)again->fire(d.press);
            machine->advance(seconds{1.0 / 60});
            again->advance(seconds{1.0 / 60});
            expect(again->digest() == machine->digest()) << "step " << step;
        }
        // An image of another chart's tables is refused.
        hm::Image wrong = image;
        wrong.run.values.push_back(0);
        expect(!hm::Machine::resume(d.description, wrong).has_value());
    };

    "a cut's fade is an input's value at the instant it is taken, and a source says how long it has played"_test = [] {
        sc::Builder b;
        const auto fade = b.number("fade", 0.2);
        const auto go = b.event("go");
        const auto first = b.state("first"), second = b.state("second");
        b.transition({.from = first, .to = second, .on = go});
        auto chart = b.build();
        expect(chart.has_value());
        if (!chart) return;
        auto description = std::make_shared<hm::Description>();
        description->chart = std::move(*chart);
        description->plays = {std::nullopt, hm::Play{.source = 1, .length = seconds{1.0}}, hm::Play{.source = 2, .speed = 2.0}};
        description->blends = {hm::Blend{.fade = seconds{9}, .ease = hanim::ease::linear, .fade_input = fade}};
        auto machine = hm::Machine::start(description);
        expect(machine.has_value());
        if (!machine) return;
        machine->advance(seconds{0.5});
        (void)machine->set(fade, 0.5);
        (void)machine->send(go);
        machine->advance(seconds{0.25});  // half the 0.5 s fade, linear
        expect(std::abs(weight_of(*machine, 2) - 0.5) < 1e-9) << weight_of(*machine, 2);
        // The first has played 0.75 s, the second 0.25 s at speed 2: 0.5 s of its source, not wrapped (no length).
        for (const auto& source : machine->sources()) {
            if (source.source == 1) expect(std::abs(source.elapsed.count() - 0.75) < 1e-9) << source.elapsed.count();
            if (source.source == 2) expect(std::abs(source.elapsed.count() - 0.5) < 1e-9 && source.entered == machine->run().entered(second)) << source.elapsed.count();
        }
        // Sought back, and the fade is the same: taken again from the kept change, not from the input's present value.
        (void)machine->set(fade, 4.0);
        expect(machine->seek(seconds{0.6}).has_value());
        expect(std::abs(weight_of(*machine, 2) - 0.2) < 1e-9) << weight_of(*machine, 2);
        expect(machine->seek(seconds{0.75}).has_value());
        expect(std::abs(weight_of(*machine, 2) - 0.5) < 1e-9) << weight_of(*machine, 2);
    };
}};
