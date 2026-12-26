// hanim.skeleton.rig: a rig document (`rig@1`) read by name into hanim.skeleton:flat's definition, checked, with its clips.
module hanim.skeleton.rig;

import std;
import mlibs.json.reader;
import mlibs.xdef;

namespace hanim::skeleton::rig {

namespace {

using mlibs::json::Node;
using mlibs::json::Problem;

constexpr std::string_view shape = R"({ "$format": "rig@1", "rig": { "bones": [ … ], "slots": [ … ], "skins": [ … ], "clips": [ … ] } })";
constexpr std::string_view ease_forms = "a name (smoothstep, out_cubic), cubic-bezier(0.2, 0, 0, 1) or steps(4, jump-end)";

// The rig's reading: the shared reader's checks (mlibs.json.reader) and the rig's own rules. A value that is wrong
// keeps its default and is said; the document's answer is the first of those problems.
struct Reading : mlibs::json::Reader {
    using mlibs::json::Reader::Reader;

    flat::Definition         definition;
    Document                 out;
    std::vector<std::string> bone_names, slot_names, ik_names;

    // An object of these keys and `doc`. False: not an object.
    bool keys(const Node& at, std::initializer_list<std::string_view> allowed, std::string_view what) {
        std::vector<std::string_view> all(allowed);
        all.push_back("doc");
        return object(at, all, what);
    }
    float real(const Node& at, std::string_view what, float otherwise = 0) {
        const auto value = number(at, what);
        return value ? static_cast<float>(*value) : otherwise;
    }
    std::int32_t count(const Node& at, std::string_view what, std::int32_t otherwise = 0) {
        const auto value = whole(at, what, {-1'000'000, 1'000'000});
        return value ? static_cast<std::int32_t>(*value) : otherwise;
    }
    bool flag(const Node& at, std::string_view what) { return boolean(at, what).value_or(false); }
    flat::Vec2 pair(const Node& at, std::string_view what, flat::Vec2 otherwise = {}) {
        if (!at) return otherwise;
        const auto items = at.items();
        if (at.is_array() && items.size() == 2 && items[0].number() && items[1].number() && std::isfinite(*items[0].number()) && std::isfinite(*items[1].number()))
            return {static_cast<float>(*items[0].number()), static_cast<float>(*items[1].number())};
        say(at, std::format("{} is [x, y]", what));
        return otherwise;
    }
    flat::Colour colour(const Node& at) {
        if (!at) return {};
        const auto items = at.items();
        const bool four = at.is_array() && (items.size() == 3 || items.size() == 4) && std::ranges::all_of(items, [](const Node& item) {
            const auto value = item.number();
            return value && *value >= 0 && *value <= 1;
        });
        if (!four) {
            say(at, "a colour is [r, g, b] or [r, g, b, a], each 0 … 1");
            return {};
        }
        return {static_cast<float>(*items[0].number()), static_cast<float>(*items[1].number()), static_cast<float>(*items[2].number()),
                items.size() == 4 ? static_cast<float>(*items[3].number()) : 1.0f};
    }
    Ease ease(const Node& at) {
        if (!at) return {};
        const auto text = at.text();
        const auto parsed = text ? parse_ease(*text) : std::nullopt;
        if (parsed && parsed->valid()) return *parsed;
        say(at, "not an ease", std::string(ease_forms));
        return {};
    }
    std::string name(const Node& object, std::string_view what) {
        if (const auto text = object["name"].text(); text && !text->empty()) return *text;
        say(object["name"] ? object["name"] : object, std::format("{} has a `name`, a text", what));
        return {};
    }
    // The index among `names` of the name the member `key` of `object` gives (the node itself when `key` is empty).
    std::optional<std::uint32_t> by_name(const Node& node, std::span<const std::string> names, std::string_view what, std::size_t before = ~std::size_t{0}) {
        const auto text = node.text();
        if (!text) {
            say(node, std::format("a {}'s name, a text", what));
            return std::nullopt;
        }
        const auto found = std::ranges::find(names, *text);
        if (found != names.end() && static_cast<std::size_t>(found - names.begin()) < before) return static_cast<std::uint32_t>(found - names.begin());
        std::string known;
        for (std::size_t index = 0; index < std::min(names.size(), before) && index < 12; ++index) known += std::format("{}`{}`", known.empty() ? "" : ", ", names[index]);
        say(node, std::format("`{}` is no {}{}", *text, what, before == ~std::size_t{0} ? "" : " before it"), known.empty() ? std::string() : std::format("name one of {}", known));
        return std::nullopt;
    }
    std::uint32_t member(const Node& object, std::string_view key, std::span<const std::string> names, std::string_view what) {
        return by_name(object[key] ? object[key] : object, names, what).value_or(0);
    }

    void bones(const Node& at) {
        for (const Node& node : list(at, "`bones`")) {
            if (!keys(node, {"name", "parent", "length", "x", "y", "rotation", "scale", "shear", "inherit", "at"}, "a bone")) continue;
            flat::Bone bone;
            bone.name = name(node, "a bone");
            if (std::ranges::contains(bone_names, bone.name)) say(node["name"], std::format("a second bone `{}`", bone.name), "give each bone its own name");
            if (const Node parent = node["parent"])
                if (const auto index = by_name(parent, bone_names, "bone", bone_names.size())) bone.parent = static_cast<std::int32_t>(*index);
            bone.length = real(node["length"], "`length`");
            bone.position = {real(node["x"], "`x`"), real(node["y"], "`y`")};
            bone.rotation = real(node["rotation"], "`rotation` (degrees)");
            bone.scale = pair(node["scale"], "`scale`", {1, 1});
            bone.shear = pair(node["shear"], "`shear` (degrees)");
            if (bone.scale.x == 0 || bone.scale.y == 0) say(node["scale"], "a scale of 0", "a bone's scale is not 0 on either axis");
            if (const Node inherit = node["inherit"]) {
                constexpr std::array<std::pair<std::string_view, flat::Inherit>, 5> forms{{{"normal", flat::Inherit::normal},
                                                                                           {"only_translation", flat::Inherit::only_translation},
                                                                                           {"no_rotation_or_reflection", flat::Inherit::no_rotation_or_reflection},
                                                                                           {"no_scale", flat::Inherit::no_scale},
                                                                                           {"no_scale_or_reflection", flat::Inherit::no_scale_or_reflection}}};
                const auto found = std::ranges::find(forms, inherit.text().value_or(""), &std::pair<std::string_view, flat::Inherit>::first);
                if (found == forms.end()) say(inherit, "not a way to inherit", "normal, only_translation, no_rotation_or_reflection, no_scale or no_scale_or_reflection");
                else bone.inherit = found->second;
            }
            pair(node["at"], "`at`");
            bone_names.push_back(bone.name);
            definition.bones.push_back(std::move(bone));
        }
    }

    void slots(const Node& at) {
        for (const Node& node : list(at, "`slots`")) {
            if (!keys(node, {"name", "bone", "colour", "attachment", "blend", "at"}, "a slot")) continue;
            flat::Slot slot;
            slot.name = name(node, "a slot");
            if (std::ranges::contains(slot_names, slot.name)) say(node["name"], std::format("a second slot `{}`", slot.name), "give each slot its own name");
            slot.bone = member(node, "bone", bone_names, "bone");
            slot.colour = colour(node["colour"]);
            if (const Node attachment = node["attachment"]) {
                if (!attachment.is_string()) say(attachment, "`attachment` is the name of what the slot shows at setup");
                else slot.attachment = *attachment.text();
            }
            if (const Node blend = node["blend"]) {
                constexpr std::array<std::pair<std::string_view, flat::Blend>, 4> forms{
                    {{"normal", flat::Blend::normal}, {"additive", flat::Blend::additive}, {"multiply", flat::Blend::multiply}, {"screen", flat::Blend::screen}}};
                const auto found = std::ranges::find(forms, blend.text().value_or(""), &std::pair<std::string_view, flat::Blend>::first);
                if (found == forms.end()) say(blend, "not a blend", "normal, additive, multiply or screen");
                else slot.blend = found->second;
            }
            pair(node["at"], "`at`");
            slot_names.push_back(slot.name);
            definition.slots.push_back(std::move(slot));
        }
    }

    flat::Influence influence(const Node& node, bool alone) {
        if (!keys(node, {"bone", "at", "weight"}, "an influence")) return {};
        const std::uint32_t bone = member(node, "bone", bone_names, "bone");
        const flat::Vec2 at = pair(node["at"], "`at`");
        if (!node["at"]) say(node, "an influence has its place `at`, [x, y] in its bone's space");
        const float weight = real(node["weight"], "`weight`", alone ? 1.0f : 0.0f);
        if (!alone && !node["weight"]) say(node, "one of several influences has its `weight`");
        return {.bone = bone, .at = at, .weight = weight};
    }
    std::vector<flat::Vertex> vertices(const Node& at) {
        std::vector<flat::Vertex> made;
        if (!at.is_array()) {
            say(at, "`vertices` is a list: each vertex one influence { \"bone\", \"at\" } or a list of them with weights");
            return made;
        }
        for (const Node& node : at.items()) {
            flat::Vertex vertex;
            if (node.is_array()) {
                for (const Node& one : node.items()) vertex.influences.push_back(influence(one, false));
                if (vertex.influences.empty()) say(node, "a vertex has an influence at least");
            } else {
                vertex.influences.push_back(influence(node, true));
            }
            double total = 0;
            for (const flat::Influence& one : vertex.influences) total += one.weight;
            if (std::abs(total - 1.0) > 1e-3) say(node, std::format("the weights add to {}, not 1", total), "give weights that add to 1");
            made.push_back(std::move(vertex));
        }
        return made;
    }
    void picture(const std::string& path) {
        if (!path.empty() && !std::ranges::contains(out.pictures, path)) out.pictures.push_back(path);
    }

    flat::Attachment attachment(const Node& node) {
        std::size_t forms = 0;
        for (const std::string_view key : {"region", "mesh", "mask"}) forms += node[key] ? 1 : 0;
        if (forms != 1) {
            say(node, "an attachment is one of `region`, `mesh` or `mask`");
            return {};
        }
        if (const Node region = node["region"]) {
            if (!keys(region, {"path", "x", "y", "rotation", "scale", "width", "height", "colour"}, "a region")) return {};
            flat::Region made;
            made.path = region["path"].text().value_or("");
            made.position = {real(region["x"], "`x`"), real(region["y"], "`y`")};
            made.rotation = real(region["rotation"], "`rotation`");
            made.width = real(region["width"], "`width`");
            made.height = real(region["height"], "`height`");
            made.scale = pair(region["scale"], "`scale`", {1, 1});
            made.colour = colour(region["colour"]);
            if (made.width <= 0 || made.height <= 0) say(region, "a region has a `width` and a `height`, more than zero (the picture's pixels)");
            picture(made.path);
            return made;
        }
        if (const Node mesh = node["mesh"]) {
            if (!keys(mesh, {"path", "uvs", "vertices", "triangles", "colour"}, "a mesh")) return {};
            flat::Mesh made;
            made.path = mesh["path"].text().value_or("");
            made.vertices = vertices(mesh["vertices"]);
            if (!mesh["uvs"].is_array() || mesh["uvs"].size() != made.vertices.size())
                say(mesh["uvs"] ? mesh["uvs"] : mesh, std::format("a mesh has one uv ([u, v], the picture's pixels) a vertex: {} of them", made.vertices.size()));
            else
                for (const Node& uv : mesh["uvs"].items()) made.uvs.push_back(pair(uv, "a uv"));
            const Node triangles = mesh["triangles"];
            if (!triangles.is_array() || triangles.size() % 3 != 0 || triangles.size() == 0)
                say(triangles ? triangles : mesh, "`triangles` is a list of vertex indices, three a triangle");
            else
                for (const Node& index : triangles.items()) {
                    const auto value = index.integer();
                    if (!value || *value < 0 || static_cast<std::size_t>(*value) >= made.vertices.size())
                        say(index, std::format("a triangle names a vertex 0 … {}", made.vertices.size() - 1));
                    else made.triangles.push_back(static_cast<std::uint16_t>(*value));
                }
            made.colour = colour(mesh["colour"]);
            picture(made.path);
            return made;
        }
        const Node mask = node["mask"];
        if (!keys(mask, {"vertices", "until", "inverted"}, "a mask")) return {};
        flat::Mask made;
        made.vertices = vertices(mask["vertices"]);
        if (made.vertices.size() < 3) say(mask["vertices"], "a mask's outline has three vertices at least");
        if (const Node until = mask["until"])
            if (const auto slot = by_name(until, slot_names, "slot")) made.until = slot_names[*slot];
        made.inverted = flag(mask["inverted"], "`inverted`");
        return made;
    }

    void skins(const Node& at) {
        std::vector<std::string> names;
        for (const Node& node : list(at, "`skins`")) {
            if (!keys(node, {"name", "attachments"}, "a skin")) continue;
            flat::Skin skin;
            skin.name = name(node, "a skin");
            if (std::ranges::contains(names, skin.name)) say(node["name"], std::format("a second skin `{}`", skin.name));
            for (const Node& entry : list(node["attachments"], "`attachments`")) {
                if (!keys(entry, {"slot", "name", "region", "mesh", "mask"}, "an attachment")) continue;
                const auto slot = by_name(entry["slot"] ? entry["slot"] : entry, slot_names, "slot");
                const std::string shown = name(entry, "an attachment");
                if (slot && skin.find(*slot, shown)) say(entry["name"], std::format("slot `{}` has a second attachment `{}` in this skin", slot_names[*slot], shown));
                skin.entries.push_back({.slot = slot.value_or(0), .name = shown, .attachment = attachment(entry)});
            }
            names.push_back(skin.name);
            definition.skins.push_back(std::move(skin));
        }
    }

    std::vector<std::uint32_t> bone_list(const Node& at) {
        std::vector<std::uint32_t> made;
        if (!at.is_array() || at.size() == 0) say(at, "`bones` is a list of bone names, one at least");
        else
            for (const Node& item : at.items()) made.push_back(by_name(item, bone_names, "bone").value_or(0));
        return made;
    }

    void constraints(const Node& rig) {
        for (const Node& node : list(rig["ik"], "`ik`")) {
            if (!keys(node, {"name", "bones", "target", "mix", "bend", "stretch", "compress", "order"}, "an IK")) continue;
            flat::Ik ik;
            ik.name = name(node, "an IK");
            if (std::ranges::contains(ik_names, ik.name)) say(node["name"], std::format("a second IK `{}`", ik.name));
            ik.bones = bone_list(node["bones"]);
            ik.target = member(node, "target", bone_names, "bone");
            ik.mix = real(node["mix"], "`mix`", 1);
            ik.bend = count(node["bend"], "`bend`", 1);
            ik.stretch = flag(node["stretch"], "`stretch`");
            ik.compress = flag(node["compress"], "`compress`");
            ik.order = count(node["order"], "`order`");
            if (ik.bend != 1 && ik.bend != -1) say(node["bend"], "`bend` is 1 or -1: the side the elbow takes");
            ik_names.push_back(ik.name);
            definition.ik.push_back(std::move(ik));
        }
        for (const Node& node : list(rig["transforms"], "`transforms`")) {
            if (!keys(node, {"name", "bones", "target", "mix_rotate", "mix_x", "mix_y", "mix_scale_x", "mix_scale_y", "offset_rotation", "offset", "offset_scale", "order"},
                      "a transform constraint"))
                continue;
            flat::Transform one;
            one.name = name(node, "a transform constraint");
            one.bones = bone_list(node["bones"]);
            one.target = member(node, "target", bone_names, "bone");
            one.mix_rotate = real(node["mix_rotate"], "`mix_rotate`", 1);
            one.mix_x = real(node["mix_x"], "`mix_x`", 1);
            one.mix_y = real(node["mix_y"], "`mix_y`", 1);
            one.mix_scale_x = real(node["mix_scale_x"], "`mix_scale_x`");
            one.mix_scale_y = real(node["mix_scale_y"], "`mix_scale_y`");
            one.offset_rotation = real(node["offset_rotation"], "`offset_rotation`");
            one.offset = pair(node["offset"], "`offset`");
            one.offset_scale = pair(node["offset_scale"], "`offset_scale`");
            one.order = count(node["order"], "`order`");
            definition.transforms.push_back(std::move(one));
        }
        for (const Node& node : list(rig["paths"], "`paths`")) {
            if (!keys(node, {"name", "bones", "bone", "points", "curve", "position", "spacing", "mix_rotate", "mix_x", "mix_y", "offset_rotation", "order"}, "a path constraint"))
                continue;
            flat::Path one;
            one.name = name(node, "a path constraint");
            one.bones = bone_list(node["bones"]);
            one.bone = member(node, "bone", bone_names, "bone");
            std::vector<flat::Vec2> points;
            if (!node["points"].is_array()) say(node["points"] ? node["points"] : node, "`points` is a list of [x, y] in the path's bone's space");
            else
                for (const Node& point : node["points"].items()) points.push_back(pair(point, "a point"));
            if (flag(node["curve"], "`curve`")) {
                if (points.size() < 4 || (points.size() - 1) % 3 != 0) say(node["points"], "a curve's points are p0 c1 c2 p1 c1 c2 p2 …: 3n + 1 of them, n ≥ 1");
                else points = flat::flatten(points);
            }
            if (points.size() < 2) say(node["points"], "a path has two points at least");
            one.points = std::move(points);
            one.position = real(node["position"], "`position`");
            one.spacing = real(node["spacing"], "`spacing`");
            one.mix_rotate = real(node["mix_rotate"], "`mix_rotate`", 1);
            one.mix_x = real(node["mix_x"], "`mix_x`", 1);
            one.mix_y = real(node["mix_y"], "`mix_y`", 1);
            one.offset_rotation = real(node["offset_rotation"], "`offset_rotation`");
            one.order = count(node["order"], "`order`");
            definition.paths.push_back(std::move(one));
        }
    }

    // Keys in time order, each at zero or more seconds; `last` the latest.
    template <class Key, class Each>
    void keys_of(const Node& at, std::vector<Key>& made, float& last, Each&& each) {
        if (!at.is_array() || at.size() == 0) {
            say(at, "`keys` is a list, one key at least");
            return;
        }
        float before = -1;
        for (const Node& node : at.items()) {
            Key key{};
            key.time = real(node["time"], "`time`");
            if (!node["time"] || key.time < 0) say(node["time"] ? node["time"] : node, "a key has its `time`, zero or more seconds");
            else if (key.time < before) say(node["time"], "keys are in time order", "give each key a time no earlier than the one before it");
            before = key.time;
            last = std::max(last, key.time);
            each(node, key);
            made.push_back(std::move(key));
        }
    }

    void clips(const Node& at) {
        for (const Node& node : list(at, "`clips`")) {
            if (!keys(node, {"name", "duration", "bones", "slots", "deforms", "ik", "at"}, "a clip")) continue;
            flat::Clip clip;
            clip.name = name(node, "a clip");
            if (out.clip(clip.name)) say(node["name"], std::format("a second clip `{}`", clip.name));
            float last = 0;
            for (const Node& track : list(node["bones"], "a clip's `bones`")) {
                if (!keys(track, {"bone", "channel", "keys"}, "a bone's track")) continue;
                flat::BoneTrack made;
                made.bone = member(track, "bone", bone_names, "bone");
                constexpr std::array<std::pair<std::string_view, flat::Channel>, 4> channels{
                    {{"translate", flat::Channel::translate}, {"scale", flat::Channel::scale}, {"shear", flat::Channel::shear}, {"rotate", flat::Channel::rotate}}};
                const auto found = std::ranges::find(channels, track["channel"].text().value_or(""), &std::pair<std::string_view, flat::Channel>::first);
                if (found == channels.end()) say(track["channel"] ? track["channel"] : track, "a bone's track has its `channel`", "translate, scale, shear or rotate");
                else made.channel = found->second;
                keys_of(track["keys"], made.keys, last, [&](const Node& each, flat::Key& key) {
                    if (!keys(each, {"time", "value", "ease"}, "a key")) return;
                    if (made.channel == flat::Channel::rotate) key.value = {real(each["value"], "a rotate key's `value` (degrees)"), 0};
                    else key.value = pair(each["value"], "a key's `value`", made.channel == flat::Channel::scale ? flat::Vec2{1, 1} : flat::Vec2{});
                    key.ease = ease(each["ease"]);
                });
                clip.bones.push_back(std::move(made));
            }
            for (const Node& track : list(node["slots"], "a clip's `slots`")) {
                if (!keys(track, {"slot", "attachment", "colour"}, "a slot's track")) continue;
                flat::SlotTrack made;
                made.slot = member(track, "slot", slot_names, "slot");
                if (const Node attachments = track["attachment"])
                    keys_of(attachments, made.attachment, last, [&](const Node& each, flat::AttachmentKey& key) {
                        if (!keys(each, {"time", "name"}, "an attachment key")) return;
                        if (const auto shown = each["name"].text()) key.name = *shown;
                        else say(each, "an attachment key has its `name` (an empty one shows nothing)");
                    });
                if (const Node colours = track["colour"])
                    keys_of(colours, made.colour, last, [&](const Node& each, flat::ColourKey& key) {
                        if (!keys(each, {"time", "value", "ease"}, "a colour key")) return;
                        key.value = colour(each["value"]);
                        key.ease = ease(each["ease"]);
                    });
                clip.slots.push_back(std::move(made));
            }
            for (const Node& track : list(node["deforms"], "a clip's `deforms`")) {
                if (!keys(track, {"slot", "attachment", "keys"}, "a deform track")) continue;
                flat::DeformTrack made;
                made.slot = member(track, "slot", slot_names, "slot");
                if (const auto attachment = track["attachment"].text()) made.attachment = *attachment;
                else say(track, "a deform track names the `attachment` it bends");
                keys_of(track["keys"], made.keys, last, [&](const Node& each, flat::DeformKey& key) {
                    if (!keys(each, {"time", "offsets", "ease"}, "a deform key")) return;
                    if (!each["offsets"].is_array()) say(each, "a deform key has its `offsets`: [x, y] an influence");
                    for (const Node& offset : each["offsets"].items()) key.offsets.push_back(pair(offset, "an offset"));
                    key.ease = ease(each["ease"]);
                });
                clip.deforms.push_back(std::move(made));
            }
            for (const Node& track : list(node["ik"], "a clip's `ik`")) {
                if (!keys(track, {"ik", "keys"}, "an IK track")) continue;
                flat::IkTrack made;
                made.ik = member(track, "ik", ik_names, "IK");
                keys_of(track["keys"], made.keys, last, [&](const Node& each, flat::IkKey& key) {
                    if (!keys(each, {"time", "mix", "bend", "ease"}, "an IK key")) return;
                    key.mix = real(each["mix"], "`mix`", 1);
                    key.bend = count(each["bend"], "`bend`", 1);
                    key.ease = ease(each["ease"]);
                    if (key.bend != 1 && key.bend != -1) say(each["bend"], "`bend` is 1 or -1");
                });
                clip.iks.push_back(std::move(made));
            }
            clip.duration = real(node["duration"], "`duration` (seconds)", last);
            if (clip.duration < 0) say(node["duration"], "`duration` is zero or more seconds");
            pair(node["at"], "`at`");
            out.clips.push_back(std::move(clip));
        }
    }

    // The whole `rig`, section after section; a section is read only when those before it have no problem (what it
    // names, they declare).
    void read(const Node& rig) {
        if (!keys(rig, {"bones", "slots", "skins", "ik", "transforms", "paths", "clips"}, "a rig")) return;
        if (!rig["bones"].is_array() || rig["bones"].size() == 0) {
            say(rig["bones"] ? rig["bones"] : rig, "a rig has its `bones`, one at least");
            return;
        }
        if (problems.empty()) bones(rig["bones"]);
        if (problems.empty()) slots(rig["slots"]);
        if (problems.empty()) skins(rig["skins"]);
        if (problems.empty()) constraints(rig);
        if (problems.empty()) clips(rig["clips"]);
    }

    // flat::Rig::make's own refusal ("bones[2] `arm`: …", "ik[0] …") at the pointer it names.
    void refused(const Node& rig, const flat::Error& error) {
        const std::string& text = error.text;
        const auto open = text.find('['), close = text.find(']');
        if (open != std::string::npos && close != std::string::npos && open < close) {
            const std::string section = text.substr(0, open), index = text.substr(open + 1, close - open - 1);
            if (const Node at = rig.at(std::format("/{}/{}", section, index))) {
                say(at, text);
                return;
            }
        }
        say(rig, text);
    }
};

}  // namespace

const flat::Clip* Document::clip(std::string_view name) const noexcept {
    const auto found = std::ranges::find(clips, name, &flat::Clip::name);
    return found == clips.end() ? nullptr : &*found;
}

std::expected<Document, Problem> read(std::string_view text, std::string_view file) {
    auto document = mlibs::json::Document::parse(text, std::string(file));
    if (!document) return std::unexpected(document.error());
    Reading reading(*document);
    const auto answer = [&] { return std::unexpected(reading.problems.front()); };
    const Node root = document->root();
    // A reader's first check (D-209): the snapshot names its format.
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "rig", 1)) {
        reading.say(root["$format"] ? root["$format"] : root, *wrong, std::string(shape));
        return answer();
    }
    for (const auto& [key, value] : root.members())
        if (key != "$format" && key != "rig") reading.say(value, std::format("a rig document has no key `{}`", key), std::string(shape));
    const Node rig = root["rig"];
    if (!rig.is_object()) reading.say(rig ? rig : root, "a rig document holds its `rig`", std::string(shape));
    if (!reading.problems.empty()) return answer();
    reading.read(rig);
    if (!reading.problems.empty()) return answer();
    auto made = flat::Rig::make(std::move(reading.definition));
    if (!made) {
        reading.refused(rig, made.error());
        return answer();
    }
    reading.out.rig = std::move(*made);
    return std::move(reading.out);
}

}  // namespace hanim::skeleton::rig
