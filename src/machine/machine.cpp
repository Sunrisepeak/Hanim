// Animation state machines (hanim.machine).
module hanim.machine;

import std;
import mlibs.hash;

namespace hanim::machine {

namespace {

constexpr std::size_t mark_every = 32;  // writes between two marks (a mark: the layers at an instant, for a seek back)

bool finite(seconds value) { return std::isfinite(value.count()); }

// What a machine's run keeps between two frames: the transitions taken (a trial's spans, a host's last move) and
// their effects (the layers' entries), room for a seek forward over many writes and dwells.
constexpr sc::RunOptions run_options{.taken = 256, .effects = 1024};

// Whether an ease only rises over [0, 1] (sampled finely; the curves that overshoot or step back fail it).
bool monotone(const Ease& ease) {
    double last = ease(0.0);
    for (int step = 1; step <= 1024; ++step) {
        const double now = ease(step / 1024.0);
        if (now < last) return false;
        last = now;
    }
    return ease(1.0) > ease(0.0);
}

}  // namespace

double Map::apply(double input) const noexcept {
    if (kind == Kind::identity) return input;
    double u = (input - from0) / (from1 - from0);
    if (clamp || kind == Kind::curve) u = std::clamp(u, 0.0, 1.0);
    const double shaped = kind == Kind::curve ? ease(u) : u;
    return to0 + (to1 - to0) * shaped;
}

std::optional<double> Map::invert(double property) const noexcept {
    if (kind == Kind::identity) return property;
    if (to1 == to0) return std::nullopt;
    double v = (property - to0) / (to1 - to0);
    if (clamp || kind == Kind::curve) v = std::clamp(v, 0.0, 1.0);
    double u = v;
    if (kind == Kind::curve) {
        // The ease rises (checked when bound both ways): its inverse by bisection, the same steps everywhere.
        double low = 0, high = 1;
        for (int step = 0; step < 60; ++step) {
            const double middle = (low + high) / 2;
            (ease(middle) < v ? low : high) = middle;
        }
        u = (low + high) / 2;
    }
    return from0 + (from1 - from0) * u;
}

std::expected<void, Error> check(const Description& description) {
    const sc::Chart& chart = description.chart;
    if (description.plays.size() > chart.states() || description.blends.size() > chart.transitions().size())
        return std::unexpected(Error{Errc::table, std::format("{} plays for {} states, {} blends for {} transitions", description.plays.size(), chart.states(),
                                                              description.blends.size(), chart.transitions().size())});
    for (const sc::StateId layer : description.layers)
        if (layer.index >= chart.states() || chart.kind(layer) != sc::StateKind::compound)
            return std::unexpected(Error{Errc::layer, std::format("state {}", layer.index < chart.states() ? std::string(chart.name(layer)) : std::to_string(layer.index))});
    const auto fine = [](const Blend& blend) { return finite(blend.fade) && blend.fade.count() >= 0; };
    if (!fine(description.blend)) return std::unexpected(Error{Errc::blend, "the default blend"});
    for (std::size_t index = 0; index < description.blends.size(); ++index)
        if (!fine(description.blends[index])) return std::unexpected(Error{Errc::blend, std::format("transition {}", index)});
    for (std::size_t index = 0; index < description.plays.size(); ++index)
        if (const auto& play = description.plays[index]; play && (!std::isfinite(play->speed) || (play->length && (!finite(*play->length) || play->length->count() <= 0))))
            return std::unexpected(Error{Errc::blend, std::format("the play of state {}", index)});
    for (const Binding& binding : description.bindings) {
        const std::string where = std::format("the binding of `{}`", binding.property);
        if (binding.input.index >= chart.inputs() || chart.kind(binding.input) == sc::InputKind::trigger) return std::unexpected(Error{Errc::binding, where});
        const Map& map = binding.map;
        if (map.kind != Map::Kind::identity && (map.from0 == map.from1 || !std::isfinite(map.from0) || !std::isfinite(map.from1) || !std::isfinite(map.to0) || !std::isfinite(map.to1)))
            return std::unexpected(Error{Errc::binding, where + ": its stretch"});
        if (binding.both_ways && map.kind == Map::Kind::curve && !monotone(map.ease)) return std::unexpected(Error{Errc::binding, where + ": both ways over a curve that turns back"});
        if (binding.both_ways && map.kind != Map::Kind::identity && map.to0 == map.to1) return std::unexpected(Error{Errc::binding, where + ": both ways onto one value"});
    }
    return {};
}

std::expected<Machine, Error> Machine::start(std::shared_ptr<const Description> description, sc::Retention retention, bool seekable) {
    if (!description) return std::unexpected(Error{Errc::table, "no description"});
    if (auto checked = check(*description); !checked) return std::unexpected(std::move(checked.error()));
    return Machine(std::move(description), retention, seekable);
}

Machine::Machine(std::shared_ptr<const Description> description, sc::Retention retention, bool seekable)
    : description_(std::move(description)), recording_(description_->chart, retention, 0, run_options), seekable_(seekable) {
    if (description_->layers.empty()) layers_.push_back({.state = sc::root});
    for (const sc::StateId layer : description_->layers) layers_.push_back({.state = layer});
    sources_.reserve(layers_.size() * most);
    enter_initial();
    marks_.push_back({.at = 0, .changes = 0, .layers = layers_});
    sample();
}

Machine::Machine(std::shared_ptr<const Description> description, sc::Retention retention, bool seekable, const sc::Run& from, const Image& image)
    : description_(std::move(description)), recording_(description_->chart, retention, from), now_(image.now), seekable_(seekable) {
    for (std::size_t index = 0; index < image.layers.size(); ++index) {
        Layer layer{.state = index < description_->layers.size() ? description_->layers[index] : sc::root};
        if (description_->layers.empty()) layer.state = sc::root;
        for (const Fade& fade : image.layers[index])
            if (layer.count < most) layer.entries[layer.count++] = {.state = fade.state, .at = fade.at, .fade = fade.fade, .ease = fade.ease};
        layers_.push_back(layer);
    }
    sources_.reserve(layers_.size() * most);
    marks_.push_back({.at = now_, .changes = 0, .layers = layers_});
    sample();
}

std::expected<Machine, Error> Machine::resume(std::shared_ptr<const Description> description, const Image& image, sc::Retention retention, bool seekable) {
    if (!description) return std::unexpected(Error{Errc::table, "no description"});
    if (auto checked = check(*description); !checked) return std::unexpected(std::move(checked.error()));
    const std::size_t layers = std::max<std::size_t>(1, description->layers.size());
    if (image.layers.size() != layers) return std::unexpected(Error{Errc::table, std::format("an image of {} layers for a description of {}", image.layers.size(), layers)});
    sc::Run from(description->chart, image.now, run_options);
    if (image.run.now != image.now || !from.restore(image.run)) return std::unexpected(Error{Errc::table, "an image of another chart's tables"});
    for (const auto& entries : image.layers)
        for (const Fade& fade : entries)
            if (fade.state.index >= description->chart.states() || fade.fade < 0) return std::unexpected(Error{Errc::table, "an image's entry of a state the chart has not"});
    return Machine(std::move(description), retention, seekable, from, image);
}

Image Machine::image() const {
    Image out{.run = run().image(), .layers = {}, .now = now_};
    for (const Layer& layer : layers_) {
        std::vector<Fade>& entries = out.layers.emplace_back();
        for (std::size_t index = 0; index < layer.count; ++index) entries.push_back({layer.entries[index].state, layer.entries[index].at, layer.entries[index].fade, layer.entries[index].ease});
    }
    return out;
}

std::optional<Head> Machine::head(std::size_t layer) const noexcept {
    if (layer >= layers_.size() || layers_[layer].count == 0) return std::nullopt;
    const Entry& entry = layers_[layer].entries[layers_[layer].count - 1];
    const double progress = layers_[layer].count == 1 ? 1.0 : this->progress(entry, now_);
    return Head{.state = entry.state, .at = entry.at, .progress = progress, .eased = layers_[layer].count == 1 ? 1.0 : entry.ease(progress)};
}

sc::Flicks Machine::fade_of(const Blend& blend, sc::Flicks at) const noexcept {
    double fade = blend.fade.count();
    if (blend.fade_input) {
        // The input's value at the instant: its last write at or before it (the run's present value when none is kept).
        const auto changes = recording_.changes();
        std::optional<double> given;
        for (std::size_t index = changes.size(); index-- > 0;)
            if ((changes[index].kind == sc::Change::Kind::set || changes[index].kind == sc::Change::Kind::stage) && changes[index].index == blend.fade_input->index &&
                changes[index].at <= at) {
                given = changes[index].value;
                break;
            }
        const double value = given ? *given : run().value(*blend.fade_input);
        if (std::isfinite(value) && value >= 0) fade = value;
    }
    return mlibs::time::from_seconds(fade);
}

void Machine::enter_initial() {
    const sc::Chart& chart = description_->chart;
    for (Layer& layer : layers_) {
        layer.count = 0;
        if (!run().active(layer.state)) continue;
        for (const sc::StateId child : chart.children(layer.state))
            if (run().active(child)) {
                layer.entries[0] = {.state = child, .at = run().entered(child)};
                layer.count = 1;
            }
    }
}

double Machine::progress(const Entry& entry, sc::Flicks at) const noexcept {
    if (entry.fade <= 0) return 1;
    return std::clamp(static_cast<double>(at - entry.at) / static_cast<double>(entry.fade), 0.0, 1.0);
}

void Machine::hand(Layer& layer, sc::StateId child, sc::Flicks at, const Blend& blend) {
    if (layer.count == 0) {  // entered from outside: nothing to fade from
        layer.entries[0] = {.state = child, .at = at};
        layer.count = 1;
        return;
    }
    // A state passed through in no time showed nothing: its fade is where it began, and it leaves no trace.
    while (layer.count > 1 && layer.entries[layer.count - 1u].at == at && layer.entries[layer.count - 1u].fade > 0) --layer.count;
    // The entries a finished fade has covered go; a full layer lets the one go that shows least now, so what shows
    // most — the oldest, where a fade is interrupted again and again — stays.
    std::size_t keep_from = 0;
    for (std::size_t index = layer.count; index-- > 1;)
        if (progress(layer.entries[index], at) >= 1) {
            keep_from = index;
            break;
        }
    std::copy(layer.entries.begin() + static_cast<std::ptrdiff_t>(keep_from), layer.entries.begin() + layer.count, layer.entries.begin());
    layer.count = static_cast<std::uint8_t>(layer.count - keep_from);
    if (layer.count == most) {
        std::size_t least = 0;
        double rest = 1, smallest = std::numeric_limits<double>::infinity();
        for (std::size_t index = layer.count; index-- > 0;) {
            const double share = index == 0 ? 1.0 : layer.entries[index].ease(progress(layer.entries[index], at));
            if (share * rest < smallest) smallest = share * rest, least = index;
            rest *= 1 - share;
        }
        std::copy(layer.entries.begin() + static_cast<std::ptrdiff_t>(least) + 1, layer.entries.begin() + layer.count, layer.entries.begin() + static_cast<std::ptrdiff_t>(least));
        --layer.count;
    }
    const sc::Flicks fade = fade_of(blend, at);
    layer.entries[layer.count++] = {.state = child, .at = at, .fade = fade, .ease = blend.ease};
    if (fade <= 0) {  // a cut: the new entry alone
        layer.entries[0] = layer.entries[layer.count - 1];
        layer.count = 1;
    }
}

void Machine::take(std::span<const sc::Effect> effects) {
    // The run's effects, a step at a time in SCXML's order — its exits, its transitions, its entries. A layer whose
    // state a step exits and does not enter again is left empty; a child of a layer's state the step enters is the
    // layer's new entry, handed over by the step's transition whose domain holds it. The kernel says what is exited and
    // entered; nothing here works it out again.
    const Description& description = *description_;
    const sc::Chart& chart = description.chart;
    std::size_t first = 0, end = 0;  // the step's transitions: effects [first, end)
    const auto close_step = [&] {
        for (Layer& layer : layers_)
            if (layer.leaving) {
                layer.count = 0;
                layer.leaving = false;
            }
    };
    for (std::size_t index = 0; index < effects.size(); ++index) {
        const sc::Effect& effect = effects[index];
        const bool step_begins = index > 0 && ((effect.kind == sc::Effect::Kind::exit && effects[index - 1].kind != sc::Effect::Kind::exit) ||
                                               (effect.kind == sc::Effect::Kind::transition && effects[index - 1].kind == sc::Effect::Kind::enter));
        if (step_begins) close_step();
        switch (effect.kind) {
            case sc::Effect::Kind::exit:
                for (Layer& layer : layers_)
                    if (layer.state.index == effect.index) layer.leaving = true;
                break;
            case sc::Effect::Kind::transition:
                if (step_begins || index == 0 || effects[index - 1].kind != sc::Effect::Kind::transition) first = index;
                end = index + 1;
                break;
            case sc::Effect::Kind::enter: {
                const sc::StateId state{effect.index};
                for (Layer& layer : layers_) {
                    if (layer.state == state) layer.leaving = false;
                    if (chart.parent(state) != layer.state) continue;
                    // The step's transition that entered it: the one whose domain holds it.
                    std::size_t by = end;
                    for (std::size_t at = first; at < end; ++at) {
                        const sc::StateId domain = chart.domain(effects[at].index);
                        if (state != domain && chart.within(state, domain)) {
                            by = at;
                            break;
                        }
                    }
                    const std::size_t transition = by < end ? effects[by].index : description.blends.size();
                    hand(layer, state, effect.at, transition < description.blends.size() ? description.blends[transition] : description.blend);
                }
                break;
            }
        }
    }
    close_step();
    // Effects past what the run keeps (a chain of transitions that did not settle) are not here: each layer is put
    // where the run is, its active child handed over at the instant it was entered.
    if (recording_.run().effects_lost() > 0) follow_run();
}

void Machine::follow_run() {
    const sc::Chart& chart = description_->chart;
    for (Layer& layer : layers_) {
        if (!run().active(layer.state)) {
            layer.count = 0;
            continue;
        }
        for (const sc::StateId child : chart.children(layer.state))
            if (run().active(child) && (layer.count == 0 || layer.entries[layer.count - 1].state != child)) hand(layer, child, run().entered(child), description_->blend);
    }
}

void Machine::sample() {
    const Description& description = *description_;
    sources_.clear();
    for (std::size_t index = 0; index < layers_.size(); ++index) {
        const Layer& layer = layers_[index];
        const std::size_t begin = sources_.size();
        // The nested crossfade: entry k weighs w_k · Π_{j>k} (1 − w_j); the first is the base (w = 1).
        double rest = 1;
        for (std::size_t k = layer.count; k-- > 0;) {
            const Entry& entry = layer.entries[k];
            const double w = k == 0 ? 1.0 : entry.ease(progress(entry, now_));
            const double weight = w * rest;
            rest *= 1 - w;
            if (weight <= 0 || entry.state.index >= description.plays.size() || !description.plays[entry.state.index]) continue;
            const Play& play = *description.plays[entry.state.index];
            double time = mlibs::time::to_seconds(now_ - entry.at) * play.speed;
            if (play.length) {
                const double length = play.length->count();
                if (play.loop) {
                    time = std::fmod(time, length);
                    if (time < 0) time += length;
                } else {
                    time = std::clamp(time, 0.0, length);
                }
            }
            sources_.push_back({.layer = static_cast<std::uint16_t>(index), .state = entry.state, .source = play.source, .time = seconds{time}, .weight = weight,
                                .elapsed = seconds{mlibs::time::to_seconds(now_ - entry.at) * play.speed}, .entered = entry.at});
        }
        // Oldest first, as the entries are.
        std::reverse(sources_.begin() + static_cast<std::ptrdiff_t>(begin), sources_.end());
    }
}

std::expected<void, sc::Error> Machine::written(std::expected<void, sc::Error> wrote) {
    if (!wrote) return wrote;
    ++writes_;
    if (now_ < recording_.latest() || recording_.run().now() > now_) {
        // A write behind what was played: a new branch from here, the later marks forgotten.
        std::erase_if(marks_, [&](const Mark& mark) { return mark.at > now_; });
        return seek(now());
    }
    if (auto reached = recording_.seek(now_); !reached) return reached;
    take(recording_.run().effects());
    sample();
    return {};
}

std::expected<void, sc::Error> Machine::set(sc::InputId input, double value) { return written(recording_.set(now_, input, value)); }

std::expected<void, sc::Error> Machine::fire(sc::InputId trigger) { return written(recording_.fire(now_, trigger)); }

std::expected<void, sc::Error> Machine::send(sc::EventId event) { return written(recording_.send(now_, event)); }

std::expected<void, sc::Error> Machine::apply(std::span<const sc::Write> writes, std::optional<sc::EventId> event) { return written(recording_.apply(now_, writes, event)); }

void Machine::advance(seconds by) { advance_to(now_ + mlibs::time::from_seconds(by.count())); }

void Machine::advance_to(sc::Flicks to) {
    if (seekable_ && writes_ - marks_.back().changes >= mark_every) {
        marks_.push_back({.at = now_, .changes = writes_, .layers = layers_});
        // A mark older than the earliest instant kept is no use (a seek cannot start from it) but for the newest of them, which a seek to the earliest does.
        std::size_t useless = 0;
        while (useless + 1 < marks_.size() && marks_[useless + 1].at <= recording_.earliest()) ++useless;
        if (useless > 0) marks_.erase(marks_.begin(), marks_.begin() + static_cast<std::ptrdiff_t>(useless));
    }
    if (to <= now_) return;
    if (!recording_.seek(to)) return;  // not reached: nothing kept there (it is after the earliest kept, so this does not happen)
    take(recording_.run().effects());
    now_ = to;
    sample();
}

std::expected<void, sc::Error> Machine::seek(seconds at) {
    const sc::Flicks to = mlibs::time::from_seconds(at.count());
    if (to < now_ || recording_.run().now() != now_) {
        // Back: the nearest mark at or before it (still kept), its layers, then on to the instant.
        const Mark* from = nullptr;
        for (const Mark& mark : marks_)
            if (mark.at <= to && mark.at >= recording_.earliest()) from = &mark;
        if (!from) return std::unexpected(sc::Error{sc::Errc::not_kept, std::format("{} s; the earliest instant a seek reaches is the oldest mark kept", at.count())});
        if (auto reached = recording_.seek(from->at); !reached) return reached;
        layers_ = from->layers;
        now_ = from->at;
    }
    if (auto reached = recording_.seek(to); !reached) return reached;
    take(recording_.run().effects());
    now_ = to;
    sample();
    return {};
}

void Machine::bound(std::span<double> out) const noexcept {
    const auto& bindings = description_->bindings;
    for (std::size_t index = 0; index < bindings.size() && index < out.size(); ++index) out[index] = bindings[index].map.apply(run().value(bindings[index].input));
}

std::expected<void, Error> Machine::property_changed(std::size_t index, double value) {
    const auto& bindings = description_->bindings;
    if (index >= bindings.size()) return std::unexpected(Error{Errc::binding, std::format("binding {} of {}", index, bindings.size())});
    const Binding& binding = bindings[index];
    if (!binding.both_ways) return std::unexpected(Error{Errc::binding, std::format("`{}` is bound one way: the input drives it", binding.property)});
    auto input = binding.map.invert(value);
    if (!input || !std::isfinite(value)) return std::unexpected(Error{Errc::binding, std::format("`{}` cannot take {}", binding.property, value)});
    // A boolean takes the nearer of its two values.
    if (description_->chart.kind(binding.input) == sc::InputKind::boolean) *input = *input >= 0.5 ? 1.0 : 0.0;
    if (auto wrote = set(binding.input, *input); !wrote) return std::unexpected(Error{Errc::binding, wrote.error().text()});
    return {};
}

std::uint64_t Machine::digest() const noexcept {
    mlibs::hash::Fnv1a hash(run().digest());
    for (const Source& source : sources_) hash.u64(source.layer).u64(source.state.index).u64(source.source).f64(source.time.count()).f64(source.weight);
    return hash.value();
}

}  // namespace hanim::machine
