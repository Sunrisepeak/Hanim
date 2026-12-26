module hanim.skeleton;

import std;
import mlibs.hash;
import mlibs.time;
import hanim.machine;

namespace hanim::skeleton {

// ── the state machine ────────────────────────────────────────────────────

std::expected<void, Error> Machine::check(const Rig& rig) const {
    if (states.empty()) return std::unexpected(Error{"a machine has at least one state"});
    if (initial >= states.size()) return std::unexpected(Error{std::format("initial state {}: there are {}", initial, states.size())});
    for (std::size_t index = 0; index < states.size(); ++index) {
        if (states[index].space && *states[index].space >= spaces.size())
            return std::unexpected(Error{std::format("state {} ({}) plays blend space {}: there are {}", index, states[index].name, *states[index].space, spaces.size())});
        if (states[index].space && !(states[index].speed > 0)) return std::unexpected(Error{std::format("state {} ({}): a blend space's speed is above 0", index, states[index].name)});
        if (!states[index].space && states[index].clip >= rig.clips.size()) return std::unexpected(Error{std::format("state {} ({}) plays clip {}: the rig has {}", index, states[index].name, states[index].clip, rig.clips.size())});
        if (!std::isfinite(states[index].speed)) return std::unexpected(Error{std::format("state {} ({}): its speed is not a number", index, states[index].name)});
    }
    for (std::size_t index = 0; index < spaces.size(); ++index)
        for (const std::uint32_t parameter : {spaces[index].across, spaces[index].along.value_or(spaces[index].across)})
            if (parameter >= parameters.size())
                return std::unexpected(Error{std::format("blend space {} ({}) follows parameter {}: there are {}", index, spaces[index].name, parameter, parameters.size())});
    for (std::size_t index = 0; index < transitions.size(); ++index) {
        const Transition& transition = transitions[index];
        if ((transition.from != any_state && transition.from >= states.size()) || transition.to >= states.size())
            return std::unexpected(Error{std::format("transition {} names a state that is not there", index)});
        if (!(transition.fade >= 0)) return std::unexpected(Error{std::format("transition {}: a fade below 0", index)});
        for (const Condition& condition : transition.when)
            if (condition.kind != Condition::Kind::ended && condition.parameter >= parameters.size())
                return std::unexpected(Error{std::format("transition {} asks parameter {}: there are {}", index, condition.parameter, parameters.size())});
    }
    return {};
}

bool Machine::inertial() const noexcept { return std::ranges::any_of(transitions, &Transition::inertial); }

std::optional<std::uint32_t> Machine::state(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < states.size(); ++index)
        if (states[index].name == name) return static_cast<std::uint32_t>(index);
    return std::nullopt;
}
std::optional<std::uint32_t> Machine::parameter(std::string_view name) const noexcept {
    for (std::size_t index = 0; index < parameters.size(); ++index)
        if (parameters[index] == name) return static_cast<std::uint32_t>(index);
    return std::nullopt;
}

// ── the machine on hanim's ───────────────────────────────────────────────
//
// The chart: the root holds one atomic state a machine state (`s<index>`), the first one named the initial; a
// parameter is a number input (`p<index>`); a transition is the chart's, one from each state it leaves (the ones that
// leave "any state": each, but into itself), in the order given, which is the order they are tried in; `ended` is the
// dwell of the clip's length at the state's speed. What is not a condition (`go`) is an event to each state
// (`go<index>`), with the fade the input `fade` has at that instant.

namespace sc = mlibs::statechart;
namespace hm = hanim::machine;

constexpr std::uint32_t not_a_machine_transition = 0xfffffffeu;

struct Compiled {
    std::shared_ptr<const hm::Description>  description;
    std::vector<std::uint32_t>              of_chart;  // a chart transition's machine transition (not_a_machine_transition: a `go`)
    std::vector<sc::InputId>                inputs;    // by parameter
    sc::InputId                             fade{};
    std::vector<sc::EventId>                go;        // by state
    std::vector<std::vector<std::uint32_t>> triggers;  // by machine transition: the parameters whose triggers it takes
    std::vector<Space>                      spaces;    // the machine's blend spaces
};

namespace {

constexpr sc::StateId chart_state(std::uint32_t state) noexcept { return sc::StateId{static_cast<std::uint16_t>(state + 1)}; }

// What a character keeps of its writes: a quarter of a second, a checkpoint every 16, no marks (it is never sought back).
// Room for 64 (`MachineStage::reserve`) is then 48 writes in a quarter of a second, however long the character lives.
sc::Retention retention() { return {.keep = sc::flicks(0.25), .every = 16}; }

}  // namespace

std::expected<std::shared_ptr<const Compiled>, Error> compile(const Machine& machine, const Rig& rig) {
    if (auto checked = machine.check(rig); !checked) return std::unexpected(checked.error());
    if (machine.states.size() > 60000 || machine.parameters.size() > 60000 || machine.transitions.size() > 4000)
        return std::unexpected(Error{"a machine with more than 60000 states or parameters, or 4000 transitions"});
    sc::Builder chart;
    auto made = std::make_shared<Compiled>();
    for (const BlendSpace& space : machine.spaces) {
        auto ready = Space::make(space, rig);
        if (!ready) return std::unexpected(ready.error());
        made->spaces.push_back(std::move(*ready));
    }
    for (std::size_t index = 0; index < machine.parameters.size(); ++index) made->inputs.push_back(chart.number(std::format("p{}", index)));
    made->fade = chart.number("fade", 0.2);
    for (std::size_t index = 0; index < machine.states.size(); ++index) {
        chart.state(std::format("s{}", index));
        made->go.push_back(chart.event(std::format("go{}", index)));
    }
    chart.initial(sc::root, chart_state(machine.initial));
    auto description = std::make_shared<hm::Description>();
    description->plays.resize(machine.states.size() + 1);
    for (std::size_t index = 0; index < machine.states.size(); ++index) {
        const State& state = machine.states[index];
        const float duration = state.space ? 0.0f : rig.clips[state.clip].duration;
        hm::Play play{.source = static_cast<std::uint32_t>(index), .speed = state.speed, .loop = state.loop};
        if (duration > 0) play.length = hanim::seconds{duration};
        description->plays[index + 1] = play;
    }
    made->triggers.resize(machine.transitions.size());
    for (std::size_t index = 0; index < machine.transitions.size(); ++index) {
        const Transition& transition = machine.transitions[index];
        for (const Condition& condition : transition.when)
            if (condition.kind == Condition::Kind::trigger) made->triggers[index].push_back(condition.parameter);
        for (std::uint32_t from = 0; from < machine.states.size(); ++from) {
            if (transition.from == any_state ? transition.to == from : transition.from != from) continue;
            sc::Transition built{.from = chart_state(from), .to = chart_state(transition.to)};
            for (const Condition& condition : transition.when) {
                if (condition.kind == Condition::Kind::ended) {
                    const State& state = machine.states[from];
                    if (state.space)
                        return std::unexpected(Error{std::format("transition {} waits for state {} to end: a blend space goes round and has no end; leave it by a parameter or a trigger", index, state.name)});
                    built.after = sc::flicks(rig.clips[state.clip].duration / std::max(1e-6f, std::abs(state.speed)));
                    continue;
                }
                const sc::InputId input = made->inputs[condition.parameter];
                sc::Condition one;
                switch (condition.kind) {
                    case Condition::Kind::above: one = sc::Condition::compare(input, sc::Compare::greater, condition.value); break;
                    case Condition::Kind::below: one = sc::Condition::compare(input, sc::Compare::less, condition.value); break;
                    default: one = sc::Condition::compare(input, sc::Compare::not_equal, 0.0); break;
                }
                built.when = built.when.always() ? std::move(one) : (std::move(built.when) && std::move(one));
            }
            chart.transition(built);
            made->of_chart.push_back(static_cast<std::uint32_t>(index));
            // An inertial one hands over at once: what is left of the pose before is the player's.
            description->blends.push_back({.fade = hanim::seconds{transition.inertial ? 0.0f : transition.fade}, .ease = transition.ease});
        }
    }
    // A cut to a state, from any other (and from itself: it starts again).
    for (std::uint32_t to = 0; to < machine.states.size(); ++to)
        for (const sc::StateId from : {sc::root, chart_state(to)}) {
            chart.transition({.from = from, .to = chart_state(to), .on = made->go[to]});
            made->of_chart.push_back(not_a_machine_transition);
            description->blends.push_back({.fade = hanim::seconds{0.2}, .fade_input = made->fade});
        }
    auto built = chart.build();
    if (!built) return std::unexpected(Error{built.error().text()});
    description->chart = std::move(*built);
    if (auto checked = hm::check(*description); !checked) return std::unexpected(Error{checked.error().text()});
    made->description = std::move(description);
    return made;
}

MachineStage::MachineStage(std::shared_ptr<const Machine> machine, std::shared_ptr<const Compiled> compiled) : machine_(std::move(machine)), compiled_(std::move(compiled)) {
    values_.assign(machine_->parameters.size(), 0.0f);
    if (!compiled_) return;
    auto started = hm::Machine::start(compiled_->description, retention(), false);
    if (!started) return;
    run_.emplace(std::move(*started));
    reserve();
}

void MachineStage::reserve() {
    if (run_) run_->reserve(64);
}

std::uint32_t MachineStage::current() const noexcept {
    const auto head = run_ ? run_->head() : std::nullopt;
    return head ? head->state.index - 1u : machine_->initial;
}

float MachineStage::played() const noexcept {
    const auto head = run_ ? run_->head() : std::nullopt;
    return head ? static_cast<float>(mlibs::time::to_seconds(run_->instant() - run_->run().entered(head->state))) : 0.0f;
}

float MachineStage::faded() const noexcept {
    const auto head = run_ ? run_->head() : std::nullopt;
    return head ? static_cast<float>(head->progress) : 1.0f;
}

void MachineStage::write(std::uint32_t parameter, float value) {
    values_[parameter] = value;
    if (run_ && run_->run().value(compiled_->inputs[parameter]) != static_cast<double>(value)) static_cast<void>(run_->set(compiled_->inputs[parameter], static_cast<double>(value)));
}

void MachineStage::took(std::uint64_t step) {
    // A trigger's condition cleared when its transition was taken: that write may take more, which clear theirs.
    for (int round = 0; round < 64; ++round) {
        std::array<std::uint32_t, 32> cleared{};
        std::size_t count = 0;
        const sc::Chart& chart = compiled_->description->chart;
        for (const sc::Taken& taken : run_->run().taken()) {
            const std::uint32_t which = compiled_->of_chart[taken.transition];
            if (which == not_a_machine_transition) continue;
            const sc::Transition& moved = chart.transitions()[taken.transition];
            last_ = {.transition = which, .from = moved.from.index - 1u, .to = moved.to.index - 1u, .step = step};
            if (machine_->transitions[which].inertial) cut_ = machine_->transitions[which].fade;
            for (const std::uint32_t parameter : compiled_->triggers[which])
                if (count < cleared.size()) cleared[count++] = parameter;
        }
        // The triggers a step consumed, cleared together: one write at its instant (whatever they take, taken once).
        std::array<sc::Write, 32> writes{};
        std::size_t changed = 0;
        for (std::size_t index = 0; index < count; ++index) {
            values_[cleared[index]] = 0.0f;
            const sc::InputId input = compiled_->inputs[cleared[index]];
            if (run_->run().value(input) != 0.0 && std::ranges::none_of(std::span(writes.data(), changed), [&](const sc::Write& one) { return one.input == input; }))
                writes[changed++] = {.input = input, .value = 0.0};
        }
        if (changed == 0) return;
        static_cast<void>(run_->apply(std::span<const sc::Write>(writes.data(), changed)));
    }
}

std::expected<void, Error> MachineStage::set(std::string_view parameter, float value) {
    const auto index = machine_->parameter(parameter);
    if (!index) return std::unexpected(Error{std::format("no parameter {}", parameter)});
    if (!std::isfinite(value)) return std::unexpected(Error{"a parameter's value is a number"});
    write(*index, value);
    if (run_) took(steps_ + 1);
    return {};
}

std::expected<void, Error> MachineStage::go(std::string_view state, float fade, bool inertial) {
    const auto index = machine_->state(state);
    if (!index) return std::unexpected(Error{std::format("no state {}", state)});
    if (!(fade >= 0) || !std::isfinite(fade)) return std::unexpected(Error{"a fade is 0 seconds or more"});
    if (inertial && !machine_->inertial()) return std::unexpected(Error{"an inertial change goes on from the poses last shown, and a character keeps them where a transition of its machine is inertial: make one so, or mix"});
    if (!run_) return {};
    last_ = {.transition = any_state, .from = current(), .to = *index, .step = steps_};
    if (inertial) cut_ = std::exchange(fade, 0.0f);
    if (run_->run().value(compiled_->fade) != static_cast<double>(fade)) static_cast<void>(run_->set(compiled_->fade, static_cast<double>(fade)));
    static_cast<void>(run_->send(compiled_->go[*index]));
    took(steps_);
    return {};
}

void MachineStage::advance(const Rig& rig, float step, Choice& choice) {
    if (!run_) return;
    ++steps_;
    run_->advance(hanim::seconds{step});
    took(steps_);
    choice.inertial = std::exchange(cut_, 0.0f);
    std::array<Seen, sources> now{};
    std::uint32_t count = 0;
    for (const hm::Source& source : run_->sources()) {
        if (count == sources) break;
        const State& state = machine_->states[source.source];
        const double elapsed = source.elapsed.count();
        const Seen* before = nullptr;
        for (std::uint32_t index = 0; index < seen_count_; ++index)
            if (seen_[index].state == source.source && seen_[index].entered == source.entered) before = &seen_[index];
        if (state.space) {
            now[count] = {.state = source.source, .entered = source.entered, .elapsed = elapsed};
            mixed(machine_->spaces[*state.space], compiled_->spaces[*state.space], before, state.speed, static_cast<float>(source.weight), now[count], choice);
            ++count;
            continue;
        }
        const float duration = rig.clips[state.clip].duration;
        const float time = duration > 0 ? static_cast<float>(source.time.count()) : 0.0f;
        std::uint32_t laps = 0;
        if (duration > 0 && state.loop) {
            const double lap_now = std::floor(elapsed / duration), lap_before = before ? std::floor(before->elapsed / duration) : 0.0;
            laps = lap_now > lap_before ? static_cast<std::uint32_t>(lap_now - lap_before) : 0u;
        }
        choice.push({.clip = state.clip, .time = time, .before = before ? before->time : 0.0f, .laps = laps, .weight = static_cast<float>(source.weight)});
        now[count++] = {.state = source.source, .entered = source.entered, .elapsed = elapsed, .time = time};
    }
    seen_ = now;
    seen_count_ = count;
}

void MachineStage::mixed(const BlendSpace& space, const Space& made, const Seen* before, double speed, float weight, Seen& now, Choice& choice) const {
    const mlibs::math::Vec2 asked{values_[space.across], space.along ? values_[*space.along] : 0.0f};
    const double since = now.elapsed - (before ? before->elapsed : 0.0);
    now.place = asked;
    if (before && space.settle > 0) {
        const auto left = static_cast<float>(mlibs::math::det::exp(-mlibs::math::det::ln2 * since / space.settle));
        now.place = {asked.x + (before->place.x - asked.x) * left, asked.y + (before->place.y - asked.y) * left};
    }
    const Space::Shares shares = made.at(now.place);
    const double from = before ? before->phase : 0.0, to = made.advanced(from, shares, since * speed);
    for (std::uint32_t index = 0; index < shares.count; ++index) {
        const std::uint32_t sample = shares.samples[index];
        const double duration = made.duration(sample), was = made.seconds(sample, from), is = made.seconds(sample, to);
        const double laps_before = std::floor(was / duration), laps = std::floor(is / duration);
        choice.push({.clip = space.samples[sample].clip,
                     .time = static_cast<float>(is - laps * duration),
                     .before = static_cast<float>(was - laps_before * duration),
                     .laps = static_cast<std::uint32_t>(laps - laps_before),
                     .weight = weight * shares.weights[index]});
    }
    now.phase = to - std::floor(to / made.round()) * made.round();
}

void MachineStage::save(Image& image) const {
    image.put(static_cast<std::uint32_t>(values_.size()));
    for (const float value : values_) image.put(value);
    image.put(steps_);
    image.put(last_.transition), image.put(last_.from), image.put(last_.to), image.put(last_.step);
    if (inertial()) image.put(cut_);
    image.put(seen_count_);
    // Field by field: no padding in what is fingerprinted.
    for (std::uint32_t index = 0; index < seen_count_; ++index) {
        const Seen& seen = seen_[index];
        image.put(seen.state), image.put(seen.entered), image.put(seen.elapsed), image.put(seen.time);
        if (machine_->states[seen.state].space) image.put(seen.phase), image.put(seen.place.x), image.put(seen.place.y);
    }
    image.put(static_cast<std::uint8_t>(run_.has_value()));
    if (!run_) return;
    const hm::Image taken = run_->image();
    image.put(taken.now);
    image.put(static_cast<std::uint32_t>(taken.run.active.size()));
    for (std::size_t index = 0; index < taken.run.active.size(); ++index) image.put(taken.run.active[index]), image.put(taken.run.entered[index]);
    image.put(static_cast<std::uint32_t>(taken.run.values.size()));
    for (const double value : taken.run.values) image.put(value);
    const auto& entries = taken.layers.front();
    image.put(static_cast<std::uint32_t>(entries.size()));
    for (const hm::Fade& entry : entries) image.put(entry.state.index), image.put(entry.at), image.put(entry.fade), image.put(entry.ease.kind), image.put(entry.ease.p);
}

bool MachineStage::restore(Reading& reading) {
    std::uint32_t parameters = 0;
    if (!reading.take(parameters) || parameters != machine_->parameters.size()) return false;
    for (float& value : values_)
        if (!reading.take(value)) return false;
    if (!reading.take(steps_) || !reading.take(last_.transition) || !reading.take(last_.from) || !reading.take(last_.to) || !reading.take(last_.step)) return false;
    if (inertial() && !reading.take(cut_)) return false;
    if (!reading.take(seen_count_) || seen_count_ > sources) return false;
    for (std::uint32_t index = 0; index < seen_count_; ++index) {
        Seen& seen = seen_[index];
        if (!reading.take(seen.state) || !reading.take(seen.entered) || !reading.take(seen.elapsed) || !reading.take(seen.time) || seen.state >= machine_->states.size()) return false;
        if (machine_->states[seen.state].space && (!reading.take(seen.phase) || !reading.take(seen.place.x) || !reading.take(seen.place.y) || !std::isfinite(seen.phase))) return false;
    }
    std::uint8_t has = 0;
    if (!reading.take(has) || has != static_cast<std::uint8_t>(run_.has_value())) return false;
    if (!run_) return true;
    const sc::Chart& chart = compiled_->description->chart;
    hm::Image image;
    std::uint32_t states = 0, inputs = 0, entries = 0;
    if (!reading.take(image.now) || !reading.take(states) || states != chart.states()) return false;
    image.run.now = image.now;
    image.run.active.resize(states), image.run.entered.resize(states);
    for (std::uint32_t index = 0; index < states; ++index)
        if (!reading.take(image.run.active[index]) || !reading.take(image.run.entered[index])) return false;
    if (!reading.take(inputs) || inputs != chart.inputs()) return false;
    image.run.values.resize(inputs);
    for (double& value : image.run.values)
        if (!reading.take(value)) return false;
    if (!reading.take(entries) || entries == 0 || entries > hm::Machine::most) return false;
    auto& layer = image.layers.emplace_back();
    for (std::uint32_t index = 0; index < entries; ++index) {
        hm::Fade entry;
        if (!reading.take(entry.state.index) || !reading.take(entry.at) || !reading.take(entry.fade) || !reading.take(entry.ease.kind) || !reading.take(entry.ease.p)) return false;
        if (entry.state.index == 0 || entry.state.index > machine_->states.size()) return false;
        layer.push_back(entry);
    }
    auto resumed = hm::Machine::resume(compiled_->description, image, retention(), false);
    if (!resumed) return false;
    run_.emplace(std::move(*resumed));
    reserve();
    return true;
}

// ── a crowd ──────────────────────────────────────────────────────────────

Fingerprint::Fingerprint(std::span<const std::uint8_t> image) : value_(mlibs::hash::Fnv1a{}.bytes(image).value()) {}
void Fingerprint::add(const Player& player) { value_ = mlibs::hash::Fnv1a{value_}.bytes(std::as_bytes(player.skin())).value(); }

Crowd::Crowd(std::shared_ptr<const Rig> rig, std::shared_ptr<const Machine> machine, float step, unsigned workers) : Crowd(rig, machine, step, workers, compile(*machine, *rig)) {}
Crowd::Crowd(std::shared_ptr<const Rig> rig, std::shared_ptr<const Machine> machine, float step, unsigned workers, Ready ready)
    : CrowdOf(std::move(rig), MachineStage(machine, ready ? *ready : nullptr), step, workers), machine_(std::move(machine)) {
    if (!ready) refused_ = std::move(ready.error());
}

}  // namespace hanim::skeleton
