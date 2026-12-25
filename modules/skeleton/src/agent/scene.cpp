module hanim.skeleton.agent;

import std;
import mlibs.quote;
import openas;
import meng.agent;
import mlibs.json;

namespace hanim::skeleton::agent {
namespace {

using meng::agent::vector_json;
std::string quad(const Quat& value) { return std::format("[{},{},{},{}]", value.x, value.y, value.z, value.w); }
Vec3 place_of(const Mat4& matrix) { return {matrix.at(3, 0), matrix.at(3, 1), matrix.at(3, 2)}; }

constexpr std::array<std::string_view, 4> kinds{"above", "below", "trigger", "ended"};
constexpr std::array<std::string_view, 3> holds{"free", "held", "let_go"};

constexpr std::array<std::string_view, parts> part_names{"feet", "stepping", "hips", "way", "facing"};

std::string moment_json(const Rig& rig, const Moments& moments, const Moments::Moment& moment) {
    return std::format("{{\"clip\":{},\"time\":{}}}", mlibs::quote::json(rig.clips[moments.matching().takes[moment.take].clip].name), moment.time);
}

// What a stage has to say of itself: a machine its state, its last transition and its parameters…
std::string stage_json(const Rig&, const MachineStage& stage) {
    const Machine& machine = stage.machine();
    std::string parameters = "{";
    for (std::size_t parameter = 0; parameter < machine.parameters.size(); ++parameter)
        parameters += std::format("{}{}:{}", parameter ? "," : "", mlibs::quote::json(machine.parameters[parameter]), stage.parameters()[parameter]);
    parameters += "}";
    std::string last = "null";
    if (stage.last().to != any_state) {
        std::string why = "[";
        if (stage.last().transition != any_state)
            for (const Condition& condition : machine.transitions[stage.last().transition].when)
                why += std::format("{}{{\"kind\":\"{}\",\"parameter\":{},\"value\":{}}}", why.size() > 1 ? "," : "", kinds[static_cast<std::size_t>(condition.kind)],
                                   condition.kind == Condition::Kind::ended ? std::string("null") : mlibs::quote::json(machine.parameters[condition.parameter]), condition.value);
        why += "]";
        last = std::format("{{\"from\":{},\"to\":{},\"step\":{},\"by\":\"{}\",\"when\":{}}}", stage.last().from == any_state ? std::string("null") : mlibs::quote::json(machine.states[stage.last().from].name),
                           mlibs::quote::json(machine.states[stage.last().to].name), stage.last().step, stage.last().transition == any_state ? "play" : "transition", why);
    }
    return std::format("\"state\":{},\"played\":{},\"faded\":{},\"last\":{},\"parameters\":{}", mlibs::quote::json(machine.states[stage.current()].name), stage.played(), stage.faded(), last, parameters);
}
// … one that finds its poses the moment it plays, what it was asked and its last search.
std::string stage_json(const Rig& rig, const MatchingStage& stage) {
    const MatchingStage::Searched& last = stage.last();
    const std::string searched = last.found == MatchingStage::nowhere ? std::string("null")
                                                                       : std::format("{{\"step\":{},\"from\":{},\"found\":{},\"kept_for\":{},\"cost\":{},\"taken\":{}}}", last.step,
                                                                                     last.from == MatchingStage::nowhere ? std::string("null") : moment_json(rig, stage.moments(), stage.moments().at(last.from)),
                                                                                     moment_json(rig, stage.moments(), stage.moments().at(last.found)), last.kept_for, last.cost, last.taken);
    return std::format("\"moment\":{},\"wanted\":{},\"going\":{},\"searched\":{}", moment_json(rig, stage.moments(), stage.playing()), vector_json(stage.wanted()), vector_json(stage.going()), searched);
}

template <typename Stage>
std::string character_json(const CrowdOf<Stage>& crowd, std::size_t index) {
    const auto& character = crowd.characters()[index];
    std::string layers = "[";
    const auto& rig = *crowd.rig();
    for (std::size_t layer = 0; layer < Player::layers; ++layer) {
        const Layer& on = character.player.layered()[layer];
        if (on.weight <= 0) continue;
        layers += std::format("{}{{\"layer\":{},\"clip\":{},\"weight\":{},\"additive\":{},\"mask\":{},\"time\":{}}}", layers.size() > 1 ? "," : "", layer, mlibs::quote::json(rig.clips[on.clip].name),
                              on.weight, on.additive, on.mask ? mlibs::quote::json(rig.skeleton.names()[*on.mask]) : std::string("null"), on.time);
    }
    layers += "]";
    std::string playing = "[";
    const Choice& chosen = character.player.chosen();
    for (std::uint32_t item = 0; item < chosen.count; ++item)
        playing += std::format("{}{{\"clip\":{},\"time\":{},\"weight\":{}}}", item ? "," : "", mlibs::quote::json(rig.clips[chosen.playing[item].clip].name), chosen.playing[item].time, chosen.playing[item].weight);
    playing += "]";
    const Motion& placed = character.player.placed();
    std::string feet = "[";
    if (const Standing* standing = character.player.standing())
        for (std::size_t foot = 0; foot < standing->feet.size(); ++foot) {
            const Stance::Step& step = character.player.stance().steps()[foot];
            feet += std::format("{}{{\"joint\":{},\"hold\":\"{}\",\"at\":{},\"clear\":{}}}", foot ? "," : "", mlibs::quote::json(rig.skeleton.names()[standing->feet[foot].leg.end]), holds[static_cast<std::size_t>(step.hold)],
                                vector_json(place_of(character.player.world(standing->feet[foot].leg.end))), step.clear);
        }
    feet += "]";
    return std::format("{{\"character\":{},{},\"settling\":{},\"playing\":{},\"layers\":{},\"feet\":{},\"at\":{},\"turned\":{}}}", index, stage_json(rig, character.stage),
                       character.player.settling(), playing, layers, feet, vector_json(placed.moved), quad(placed.turned));
}

}  // namespace

namespace {
std::expected<void, Error> told(MachineStage& stage, const Scene::Input& input) {
    if (input.kind == Scene::Input::Kind::play) return stage.go(input.name, input.value, input.inertial);
    if (input.kind == Scene::Input::Kind::set) return stage.set(input.name, input.value);
    return std::unexpected(Error{"a machine runs these characters: skeleton.set a parameter, or skeleton.play a state"});
}
std::expected<void, Error> told(MatchingStage& stage, const Scene::Input& input) {
    if (input.kind != Scene::Input::Kind::go) return std::unexpected(Error{"these characters find their next pose and have no states or parameters: skeleton.go says where"});
    stage.go(input.velocity, input.facing);
    return {};
}
}  // namespace

Scene::Scene(Characters crowd, meng::agent::StepLimits options)
    : Carded<>({.name = "skeleton", .interface_name = "hanim.skeleton@0.1", .capabilities = meng::agent::stepped_world(), .operations = catalog,
                .listing = hanim::skeleton::agent::listing, .guide = hanim::skeleton::agent::guide}),
      options_(options), history_({}, std::move(crowd), options.keep, options.every) {}

std::expected<void, Error> Scene::give(Characters& characters, const Input& input) {
    return std::visit([&](auto& crowd) -> std::expected<void, Error> {
        if (input.character >= crowd.characters().size()) return std::unexpected(Error{std::format("no character {}", input.character)});
        auto& character = crowd.characters()[input.character];
        if (input.kind == Input::Kind::blend) return character.player.layer(input.layer, input.blend);
        return told(character.stage, input);
    }, characters);
}

std::expected<void, Error> Scene::apply(Input input) {
    input.frame = frame();
    auto given = give(history_.world(), input);
    if (given) history_.given(std::move(input));
    return given;
}

std::int64_t Scene::Stepping::frame(const World& world) const { return std::visit([](const auto& crowd) { return static_cast<std::int64_t>(crowd.steps()); }, world); }
Scene::Stepping::Image Scene::Stepping::save(const World& world) const { return std::visit([](const auto& crowd) { return crowd.save(); }, world); }
bool Scene::Stepping::restore(World& world, const Image& image) const { return std::visit([&](auto& crowd) { return crowd.restore(image).has_value(); }, world); }
std::expected<void, std::string> Scene::Stepping::advance(World& world, std::span<const Input> inputs) {
    for (const Input& input : inputs) (void)give(world, input);
    std::visit([](auto& crowd) { crowd.step(); }, world);
    return {};
}

void Scene::step() { (void)history_.step(); }

std::string Scene::status() const {
    return meng::agent::frames_status(frame(), earliest(), frame(), std::format("\"hash\":\"{:016x}\"", state_hash()));
}

namespace {
// What the characters choose among: a machine's states and parameters, or how many moments.
std::string choice_json(const Crowd& crowd) {
    const Machine& machine = *crowd.machine();
    std::string states = "[", parameters = "[";
    for (std::size_t index = 0; index < machine.states.size(); ++index) states += (index ? "," : "") + mlibs::quote::json(machine.states[index].name);
    for (std::size_t index = 0; index < machine.parameters.size(); ++index) parameters += (index ? "," : "") + mlibs::quote::json(machine.parameters[index]);
    return std::format("\"states\":{}],\"parameters\":{}]", states, parameters);
}
std::string choice_json(const CrowdOf<MatchingStage>& crowd) {
    const auto characters = crowd.characters();
    return std::format("\"moments\":{}", characters.empty() ? 0 : characters.front().stage.moments().size());
}

template <typename Crowds>
std::string observed_of(const Crowds& crowd, std::optional<std::int64_t> budget) {
    const Rig& rig = *crowd.rig();
    std::string clips = "[";
    for (std::size_t index = 0; index < rig.clips.size(); ++index) {
        const Clip& clip = rig.clips[index];
        clips += std::format("{}{{\"name\":{},\"duration\":{},\"raw_bytes\":{},\"compressed_bytes\":{},\"error\":{},\"root_motion\":{}}}", index ? "," : "", mlibs::quote::json(clip.name), clip.duration,
                             clip.bytes(), clip.compressed ? clip.compressed->bytes() : 0, clip.compressed ? clip.compressed->error() : 0.0f, clip.root_motion.has_value());
    }
    std::string out = std::format("{{\"frame\":{},\"hash\":\"{:016x}\",\"rig\":{{\"joints\":{},\"clips\":{}],{}}},\"characters\":[", crowd.steps(), crowd.state_hash(), rig.skeleton.size(), clips, choice_json(crowd));
    return meng::agent::listed_within(std::move(out), crowd.characters().size(), budget, [&](std::size_t index) { return character_json(crowd, index); });
}
}  // namespace

std::string Scene::observed(const Characters& characters, std::optional<std::int64_t> budget) const {
    return std::visit([&](const auto& crowd) { return observed_of(crowd, budget); }, characters);
}

void Scene::operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) {
    const auto invalid = [&](std::string_view why) { answer.fail(openas::error_code::invalid_argument, why); };
    const Rig& rig = *std::visit([](const auto& crowd) { return crowd.rig(); }, history_.world());
    const std::size_t count = std::visit([](const auto& crowd) { return crowd.characters().size(); }, history_.world());
    const auto character_said = [&](std::uint32_t character) { return std::visit([&](const auto& crowd) { return character_json(crowd, character); }, history_.world()); };
    const auto player_of = [&](std::uint32_t character) -> const Player& { return std::visit([&](const auto& crowd) -> const Player& { return crowd.characters()[character].player; }, history_.world()); };
    const auto character_of = [&]() -> std::optional<std::uint32_t> {
        const auto value = request["character"].integer();
        if (!value || *value < 0 || static_cast<std::size_t>(*value) >= count) return std::nullopt;
        return static_cast<std::uint32_t>(*value);
    };
    const std::string no_character = std::format("no character {}: there are {} (0 … {}); skeleton.observe lists them", request["character"].integer().value_or(-1), count, count - 1);
    const auto joint_of = [&](std::string_view name) -> std::expected<std::uint32_t, std::string> {
        const auto text = request[name].text();
        if (!text) return std::unexpected(std::format("`{}`: a joint's name", name));
        const auto joint = rig.skeleton.find(*text);
        if (!joint) return std::unexpected(std::format("no joint {}: skeleton.sample without a joint lists every one", *text));
        return *joint;
    };

    // A direction or a speed on the ground: [x, z].
    const auto level_of = [&](std::string_view name) -> std::optional<Vec3> {
        const auto given = request[name];
        const auto across = given[0].number(), along = given[1].number();
        if (given.size() != 2 || !across || !along || !std::isfinite(*across) || !std::isfinite(*along)) return std::nullopt;
        return Vec3{static_cast<float>(*across), 0, static_cast<float>(*along)};
    };

    // What characters of the other kind are asked is not this kind's.
    const bool finds = std::holds_alternative<CrowdOf<MatchingStage>>(history_.world());
    if (finds && (operation == "skeleton.play" || operation == "skeleton.set"))
        return answer.fail(openas::error_code::not_found, "these characters find their next pose among the moments of their clips and have no states or parameters: skeleton.go says where to go");
    if (!finds && (operation == "skeleton.go" || operation == "skeleton.considered"))
        return answer.fail(openas::error_code::not_found, "a machine runs these characters: skeleton.set a parameter or skeleton.play a state; skeleton.observe says the last transition and what it asked");

    if (operation == "skeleton.observe") {
        const auto budget = request["budget"].integer();
        return meng::agent::answer_within(answer, budget, observed(history_.world(), budget), "every character");
    }
    if (operation == "skeleton.play") {
        const auto character = character_of();
        if (!character) return invalid(no_character);
        const auto state = request["state"].text();
        if (!state) return invalid("`state`: a state of the machine (skeleton.observe lists them)");
        const auto played = apply({.kind = Input::Kind::play, .character = *character, .name = std::string(*state), .value = static_cast<float>(request["fade"].number().value_or(0.2)),
                                   .inertial = request["inertial"].boolean().value_or(false)});
        if (!played) return invalid(played.error().text + ": skeleton.observe lists the states");
        return answer.data(character_said(*character));
    }
    if (operation == "skeleton.set") {
        const auto character = character_of();
        if (!character) return invalid(no_character);
        const auto parameter = request["parameter"].text();
        const auto value = request["value"].number();
        if (!parameter || !value) return invalid("`parameter` (a name) and `value` (a number)");
        const auto set = apply({.kind = Input::Kind::set, .character = *character, .name = std::string(*parameter), .value = static_cast<float>(*value)});
        if (!set) return invalid(set.error().text + ": skeleton.observe lists the parameters");
        return answer.data(character_said(*character));
    }
    if (operation == "skeleton.go") {
        const auto character = character_of();
        if (!character) return invalid(no_character);
        const auto velocity = level_of("velocity");
        if (!velocity) return invalid("`velocity`: [x, z], metres a second in the world ([0, 0] stands)");
        if (request["facing"] && !level_of("facing")) return invalid("`facing`: [x, z], a direction in the world");
        const auto went = apply({.kind = Input::Kind::go, .character = *character, .velocity = *velocity, .facing = level_of("facing")});
        if (!went) return invalid(went.error().text);
        return answer.data(character_said(*character));
    }
    if (operation == "skeleton.considered") {
        const auto character = character_of();
        if (!character) return invalid(no_character);
        const auto most = request["count"].integer().value_or(5);
        if (most < 1 || most > 100) return invalid("`count` is 1 … 100");
        const MatchingStage& stage = std::get<CrowdOf<MatchingStage>>(history_.world()).characters()[*character].stage;
        std::string among = "[";
        for (const Considered& one : stage.considered(static_cast<std::size_t>(most))) {
            std::string by = "{";
            for (std::size_t part = 0; part < parts; ++part) by += std::format("{}\"{}\":{}", part ? "," : "", part_names[part], one.by_part[part]);
            among += std::format("{}{{\"moment\":{},\"cost\":{},\"by_part\":{}}},\"played\":{},\"taken\":{}}}", among.size() > 1 ? "," : "", moment_json(rig, stage.moments(), one.moment), one.cost, by,
                                 one.played, one.taken);
        }
        return answer.data(std::format("{{\"character\":{},\"step\":{},\"better\":{},\"considered\":{}]}}", *character, stage.last().step, stage.following().better, among));
    }
    if (operation == "skeleton.blend") {
        const auto character = character_of();
        if (!character) return invalid(no_character);
        const auto weight = request["weight"].number();
        if (!weight) return invalid("`weight`: 0 … 1 (0 takes the layer away)");
        Layer layer{.weight = static_cast<float>(*weight), .speed = static_cast<float>(request["speed"].number().value_or(1)), .additive = request["additive"].boolean().value_or(false)};
        if (*weight > 0) {
            const auto name = request["clip"].text();
            const auto clip = name ? rig.clip(*name) : std::nullopt;
            if (!clip) return invalid(std::format("`clip`: a clip of the rig{} (skeleton.observe lists them)", name ? std::format(", not {}", *name) : ""));
            layer.clip = *clip;
        }
        if (request["mask"]) {
            const auto joint = joint_of("mask");
            if (!joint) return invalid(joint.error());
            layer.mask = *joint;
        }
        const auto index = request["layer"].integer().value_or(0);
        if (index < 0 || index >= static_cast<std::int64_t>(Player::layers)) return invalid(std::format("`layer` is 0 … {}", Player::layers - 1));
        const auto blended = apply({.kind = Input::Kind::blend, .character = *character, .layer = static_cast<std::size_t>(index), .blend = layer});
        if (!blended) return invalid(blended.error().text);
        return answer.data(character_said(*character));
    }
    if (operation == "skeleton.joint") {
        const auto character = character_of();
        if (!character) return invalid(no_character);
        const auto joint = joint_of("joint");
        if (!joint) return invalid(joint.error());
        const Player& player = player_of(*character);
        const Mat4 world = player.world(*joint), model = player.model()[*joint];
        const Transform local = player.pose()[*joint];
        return answer.data(std::format("{{\"character\":{},\"joint\":{},\"world\":{},\"model\":{},\"local\":{{\"at\":{},\"turned\":{}}}}}", *character, mlibs::quote::json(rig.skeleton.names()[*joint]),
                                       vector_json(place_of(world)), vector_json(place_of(model)), vector_json(local.translation), quad(local.rotation)));
    }
    if (operation == "skeleton.sample") {
        const auto name = request["clip"].text();
        const auto clip = name ? rig.clip(*name) : std::nullopt;
        if (!clip) return invalid(std::format("`clip`: a clip of the rig{} (skeleton.observe lists them)", name ? std::format(", not {}", *name) : ""));
        const auto time = request["time"].number();
        if (!time || !std::isfinite(*time)) return invalid("`time`: seconds, a number");
        const Clip& played = rig.clips[*clip];
        Pose pose(rig.skeleton.size()), raw(rig.skeleton.size());
        std::vector<Mat4> model(rig.skeleton.size()), raw_model(rig.skeleton.size());
        sample(played, rig.skeleton, static_cast<float>(*time), pose);
        hanim::skeleton::model(rig.skeleton, pose, model);
        // The error compression left here: the joint's place against the clip's own channels.
        sample_raw(played, rig.skeleton, static_cast<float>(*time), raw);
        if (played.root_motion && played.root_motion->joint < raw.size()) raw[played.root_motion->joint] = pose[played.root_motion->joint];
        hanim::skeleton::model(rig.skeleton, raw, raw_model);
        const Motion moved = motion(played, rig.skeleton, 0, static_cast<float>(*time));
        const auto entry = [&](std::uint32_t joint) {
            const float off = mlibs::math::length(place_of(model[joint]) - place_of(raw_model[joint]));
            return std::format("{{\"joint\":{},\"model\":{},\"error\":{}}}", mlibs::quote::json(rig.skeleton.names()[joint]), vector_json(place_of(model[joint])), off);
        };
        const std::string head = std::format("{{\"clip\":{},\"time\":{},\"duration\":{},\"compressed\":{},\"root_motion\":{{\"moved\":{},\"turned\":{}}},", mlibs::quote::json(played.name),
                                             std::clamp(static_cast<float>(*time), 0.0f, played.duration), played.duration, played.compressed.has_value(), vector_json(moved.moved), quad(moved.turned));
        if (request["joint"]) {
            const auto joint = joint_of("joint");
            if (!joint) return invalid(joint.error());
            return answer.data(head + std::format("\"joints\":[{}],\"more\":0}}", entry(*joint)));
        }
        const auto budget = request["budget"].integer();
        const std::string out = meng::agent::listed_within(head + "\"joints\":[", rig.skeleton.size(), budget, [&](std::size_t joint) { return entry(static_cast<std::uint32_t>(joint)); });
        return meng::agent::answer_within(answer, budget, out, "every joint");
    }
    const auto where = [&] { return status(); };
    if (operation == "skeleton.step") return meng::agent::answer_steps(request, answer, options_.most_steps, [this] { step(); }, where);
    if (operation == "skeleton.seek") {
        (void)meng::agent::answer_seek(request, answer, history_, where);
        return;
    }
    if (operation == "skeleton.branch") {
        const auto steps = meng::agent::steps_asked(request, options_.most_steps);
        if (!steps) return invalid(steps.error());
        Characters future = history_.world();  // a crowd of its own: this one is not touched
        if (request["character"]) {
            const auto character = character_of();
            if (!character) return invalid(no_character);
            Input first{.character = *character};
            if (const auto velocity = level_of("velocity")) first.kind = Input::Kind::go, first.velocity = *velocity, first.facing = level_of("facing");
            else if (const auto state = request["state"].text()) first.name = std::string(*state), first.value = 0.2f;
            else return invalid("`state` or `velocity`: where the character is sent first");
            if (const auto sent = give(future, first); !sent) return invalid(sent.error().text);
        }
        for (std::int64_t played = 0; played < *steps; ++played) std::visit([](auto& crowd) { crowd.step(); }, future);
        return answer.data(observed(future, std::nullopt));
    }
}

}  // namespace hanim::skeleton::agent
