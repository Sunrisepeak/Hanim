module hanim.studio;

import std;
import mlibs.math;
import mlibs.names;
import hanim.document;
import hanim.skeleton;
import hanim.skeleton.gltf;
import mrender.asset;
import :character;

namespace hanim::studio {

namespace {

mlibs::math::Vec3 vector_of(const Vec3& one) { return {static_cast<float>(one.x), static_cast<float>(one.y), static_cast<float>(one.z)}; }

// A name a file has, or the problem with the nearest it has.
template <class Names>
std::string no_such(std::string_view what, std::string_view name, const Names& names) {
    std::vector<std::string_view> all(names.begin(), names.end());
    std::string out = std::format("the file has no {} `{}`", what, name);
    if (const auto near = mlibs::names::nearest(name, all); !near.empty()) out += ": " + near;
    else if (all.empty()) out += " (it has none)";
    return out;
}

// Its two legs and hips by its ankles' names (`feet`, else foot_l and foot_r): a leg whose end is its root: not found.
skeleton::Going walking_on(const CharacterSpec& spec, const skeleton::Rig& rig) {
    skeleton::Going out;
    const std::array<std::array<std::string_view, 2>, 2> usual{{{"foot_l", "foot_r"}, {"LeftFoot", "RightFoot"}}};
    std::array<std::string, 2> feet = spec.feet;
    for (const auto& pair : usual)
        if (feet[0].empty() && rig.skeleton.find(pair[0])) feet = {std::string(pair[0]), std::string(pair[1])};
    for (std::size_t side = 0; side < 2; ++side) {
        const auto foot = feet[side].empty() ? std::nullopt : rig.skeleton.find(feet[side]);
        const std::int32_t shin = foot ? rig.skeleton.parents()[*foot] : -1;
        const std::int32_t thigh = shin >= 0 ? rig.skeleton.parents()[static_cast<std::size_t>(shin)] : -1;
        const std::int32_t hips = thigh >= 0 ? rig.skeleton.parents()[static_cast<std::size_t>(thigh)] : -1;
        if (hips < 0) continue;
        out.legs[side] = {.root = static_cast<std::uint32_t>(thigh), .middle = static_cast<std::uint32_t>(shin), .end = *foot, .pole = {0, 0, 1}};
        out.hips = static_cast<std::uint32_t>(hips);
    }
    return out;
}

// Where it goes and on which gaits, by the file's names.
skeleton::Going going(const CharacterSpec& spec, const skeleton::Rig& rig, const mlibs::math::Mat4& placed, const std::string& at, Problems& problems) {
    skeleton::Going out;
    std::vector<std::string> gaits = spec.gaits;
    if (gaits.empty())
        for (const auto& kind : {std::array<std::string_view, 3>{"Walk_Loop", "walk", "Walk"}, std::array<std::string_view, 3>{"Jog_Fwd_Loop", "run", "Run"}, std::array<std::string_view, 3>{"Sprint_Loop", "sprint", "Sprint"}})
            for (const std::string_view name : kind)
                if (rig.clip(name)) {
                    gaits.emplace_back(name);
                    break;
                }
    const auto clips = rig.clips | std::views::transform(&skeleton::Clip::name);
    if (gaits.empty()) problems.push_back({at + "/gaits", "it goes on a clip that walks: name it in `gaits` (\"gaits\": [\"Walk_Loop\"])"});
    for (std::size_t index = 0; index < gaits.size(); ++index) {
        const auto clip = rig.clip(gaits[index]);
        if (!clip) problems.push_back({std::format("{}/gaits/{}", at, index), no_such("clip", gaits[index], clips)});
        out.gaits.push_back(clip.value_or(0));
    }
    // It stands as its first play on the whole has it.
    for (const CharacterSpec::Play& play : spec.plays)
        if (play.on.empty()) {
            out.standing = rig.clip(play.clip);
            break;
        }
    const skeleton::Going legs = walking_on(spec, rig);
    out.legs = legs.legs, out.hips = legs.hips;
    for (std::size_t side = 0; side < 2; ++side)
        if (legs.legs[side].end == legs.legs[side].root)
            problems.push_back({at + "/feet", spec.feet[side].empty() ? std::string("it walks on two feet: name its ankles in `feet` ([\"foot_l\", \"foot_r\"])") : no_such("joint with a leg above it", spec.feet[side], rig.skeleton.names())});
    const auto back = mlibs::math::inverse(placed);
    if (!back) problems.push_back({at + "/goes", "a node of no size goes nowhere: give it a `scale` above 0"});
    for (std::size_t index = 0; index < spec.goes.size(); ++index) {
        const CharacterSpec::Go& go = spec.goes[index];
        std::uint32_t gait = 0;
        if (!go.gait.empty()) {
            const auto found = std::ranges::find(gaits, go.gait);
            if (found == gaits.end()) problems.push_back({std::format("{}/goes/{}/gait", at, index), no_such("gait", go.gait, gaits)});
            else gait = static_cast<std::uint32_t>(found - gaits.begin());
        }
        const mlibs::math::Vec3 world{static_cast<float>(go.to.x), placed.at(3, 1), static_cast<float>(go.to.y)};
        mlibs::math::Vec3 to = back ? mlibs::math::point(*back, world) : mlibs::math::Vec3{};
        to.y = 0;
        out.goes.push_back({.start = go.start, .to = to, .gait = gait});
    }
    return out;
}

}  // namespace

mlibs::math::Mat4 Character::moved(double time) const noexcept {
    const skeleton::Motion motion = performer_->placed(time);
    return mlibs::math::translation(motion.moved) * mlibs::math::rotation(motion.turned);
}

std::expected<Character, Problems> Character::make(const CharacterSpec& spec, Read imported, mrender::scene::Id base,
                                                   std::span<const std::pair<std::string, Read>> more, const mlibs::math::Mat4& placed,
                                                   std::span<const std::pair<std::string, std::vector<std::string>>> own, const std::string& where) {
    Character out;
    Problems problems;
    out.file_ = std::move(imported);
    out.instances_ = out.file_->instances;
    for (mrender::scene::Instance& instance : out.instances_) instance.id += base;
    auto made = skeleton::gltf::rig(*out.file_);
    if (!made) return std::unexpected(Problems{{where + "/mesh", std::format("no character: {}", made.error().text)}});
    auto bent = skeleton::gltf::Bent::of(*out.file_, *made);
    if (!bent) return std::unexpected(Problems{{where + "/mesh", bent.error().text}});
    out.bent_ = std::move(*bent);
    // What the skin bends, and what hangs on a joint (a hat, a sword): the nearest joint above its node.
    std::map<std::uint32_t, std::uint32_t> joint_of;
    for (std::size_t joint = 0; joint < made->nodes.size(); ++joint) joint_of.emplace(made->nodes[joint], static_cast<std::uint32_t>(joint));
    for (const auto& skinning : out.file_->skinned) out.skinned_.push_back(skinning.instance);
    std::vector<mlibs::math::Mat4> rest(made->rig.skeleton.size());
    skeleton::model(made->rig.skeleton, made->rig.skeleton.rest(), rest);
    for (std::size_t instance = 0; instance < out.file_->placed.size(); ++instance) {
        if (std::ranges::contains(out.skinned_, static_cast<std::uint32_t>(instance))) continue;
        for (auto node = static_cast<std::int32_t>(out.file_->placed[instance].node); node >= 0; node = out.file_->nodes[static_cast<std::size_t>(node)].parent)
            if (const auto found = joint_of.find(static_cast<std::uint32_t>(node)); found != joint_of.end()) {
                if (const auto back = mlibs::math::inverse(rest[found->second])) out.carried_.push_back({static_cast<std::uint32_t>(instance), found->second, *back * out.file_->instances[instance].world});
                break;
            }
    }
    // The other files' clips, joint by joint by name.
    for (const auto& [file, other] : more) {
        const std::string place = std::format("{}/character/clips/{}", where, &file - &more.front().first);
        auto theirs = skeleton::gltf::rig(*other);
        if (!theirs) {
            problems.push_back({place, std::format("`{}` has no skeleton to take clips of: {}", file, theirs.error().text)});
            continue;
        }
        std::size_t unfit = 0;
        for (const skeleton::Clip& clip : theirs->rig.clips) {
            if (made->rig.clip(clip.name)) continue;  // the node's own, or an earlier file's, of one name
            skeleton::Clip mine = skeleton::fitted(clip, theirs->rig.skeleton, made->rig.skeleton, out.unfitted_);
            if (std::ranges::any_of(mine.joints, [](const skeleton::JointChannels& joint) { return !joint.rotation.empty() || !joint.translation.empty(); })) made->rig.clips.push_back(std::move(mine));
            else ++unfit;
        }
        if (unfit) problems.push_back({place, std::format("{} clips of `{}` move no joint of the names this skeleton has (`document.character` names them)", unfit, file)});
    }
    // The document's names made the rig's numbers.
    const auto rig = std::make_shared<const skeleton::Rig>(std::move(made->rig));
    skeleton::Performance does;
    const std::string at = where + "/character";
    const auto joint = [&](const std::string& name, const std::string& place) -> std::uint32_t {
        if (const auto found = rig->skeleton.find(name)) return *found;
        problems.push_back({place + "/joint", no_such("joint", name, rig->skeleton.names())});
        return 0;
    };
    const auto each = [&](std::string_view list, const auto& items, const auto& read) {
        for (std::size_t index = 0; index < items.size(); ++index) read(items[index], std::format("{}/{}/{}", at, list, index));
    };
    each("plays", spec.plays, [&](const CharacterSpec::Play& play, const std::string& place) {
        const auto clip = rig->clip(play.clip);
        if (!clip) problems.push_back({place + "/clip", no_such("clip", play.clip, rig->clips | std::views::transform(&skeleton::Clip::name))});
        skeleton::Performance::Play played{.clip = clip.value_or(0), .start = play.start, .speed = play.speed, .loop = play.loop, .fade = play.fade, .mix = static_cast<float>(play.mix)};
        if (!play.on.empty()) {
            if (const auto found = rig->skeleton.find(play.on)) played.on = *found;
            else problems.push_back({place + "/on", no_such("joint", play.on, rig->skeleton.names())});
        }
        if (play.until) played.until = *play.until;
        does.plays.push_back(std::move(played));
    });
    const auto when_of = [](const auto& one) {
        skeleton::Performance::When when{.fade = one.fade};
        if (one.start) when.start = *one.start;
        if (one.until) when.until = *one.until;
        return when;
    };
    if (!spec.goes.empty()) does.going = going(spec, *rig, placed, at, problems);
    each("hands", spec.hands, [&](const CharacterSpec::Hand& hand, const std::string& place) {
        const auto found = rig->skeleton.find(hand.hand);
        if (!found) return problems.push_back({place + "/hand", no_such("joint", hand.hand, rig->skeleton.names())});
        std::array<float, 5> curls{};
        for (std::size_t finger = 0; finger < 5; ++finger) curls[finger] = static_cast<float>(hand.curl[finger]);
        auto posed = skeleton::curled(rig->skeleton, *found, curls);
        if (!posed) return problems.push_back({place + "/hand", posed.error().text});
        does.grips.push_back({.posed = std::move(*posed), .when = when_of(hand)});
    });
    // Standing, it breathes: by default one that goes, else one asked to.
    if (spec.breath || !spec.goes.empty()) {
        const CharacterSpec::Breath breath = spec.breath.value_or(CharacterSpec::Breath{});
        skeleton::Performance::Still still{.amount = static_cast<float>(breath.amount), .seed = breath.seed};
        for (const std::string_view name : {"spine_02", "chest", "spine_03", "upper_chest", "spine"})
            if ((still.chest = rig->skeleton.find(name))) break;
        const skeleton::Going legs = does.going ? *does.going : walking_on(spec, *rig);
        if (legs.hips < rig->skeleton.size() && legs.legs[0].end != legs.legs[0].root) still.hips = legs.hips, still.legs = {legs.legs[0], legs.legs[1]};
        does.still = std::move(still);
    }
    each("turns", spec.turns, [&](const CharacterSpec::Turn& turn, const std::string& place) {
        skeleton::Performance::Turn keyed{.joint = joint(turn.joint, place), .keys = {}};
        for (const CharacterSpec::Key& key : turn.keys) keyed.keys.push_back({key.time, key.to, key.ease.empty() ? ease::linear : parse_ease(key.ease).value_or(ease::linear)});
        does.turns.push_back(std::move(keyed));
    });
    // A goal that is a node this character ever holds is found on its pose; any other is given each moment.
    const auto held = [&](const CharacterSpec::Goal& goal) -> std::optional<skeleton::Performance::Own> {
        const auto found = std::ranges::find(own, goal.node, &std::pair<std::string, std::vector<std::string>>::first);
        if (goal.node.empty() || found == own.end()) return std::nullopt;
        skeleton::Performance::Own out;
        for (const std::string& name : found->second)
            if (const auto by = rig->skeleton.find(name)) out.by.push_back(*by);  // (a joint it has not is said of the point)
        return out;
    };
    each("looks", spec.looks, [&](const CharacterSpec::Look& look, const std::string& place) {
        const auto mine = held(look.at);
        does.looks.push_back({.joint = joint(look.joint, place), .shared = static_cast<std::uint32_t>(look.joints), .place = static_cast<std::uint32_t>(out.goals_.size()),
                              .mix = static_cast<float>(look.mix), .most = static_cast<float>(look.most), .facing = vector_of(look.facing), .when = when_of(look), .own = mine});
        out.goals_.push_back(look.at), out.own_.push_back(mine ? 1 : 0);
    });
    each("reaches", spec.reaches, [&](const CharacterSpec::Reach& reach, const std::string& place) {
        const auto mine = held(reach.to);
        does.reaches.push_back({.joint = joint(reach.joint, place), .bends = static_cast<std::uint32_t>(reach.joints), .place = static_cast<std::uint32_t>(out.goals_.size()),
                                .mix = static_cast<float>(reach.mix), .pole = vector_of(reach.pole), .when = when_of(reach), .own = mine});
        out.goals_.push_back(reach.to), out.own_.push_back(mine ? 1 : 0);
    });
    if (!problems.empty()) return std::unexpected(std::move(problems));
    auto performer = skeleton::Performer::make(rig, std::move(does));
    if (!performer) return std::unexpected(Problems{{where + "/character", performer.error().text}});
    out.performer_.emplace(std::move(*performer));
    return out;
}

}  // namespace hanim::studio
