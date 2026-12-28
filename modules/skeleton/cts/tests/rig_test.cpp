// hanim.skeleton's rig documents and masks (HX7): a rig@1 document read by name into the same rig and clip as written
// by hand; each problem at its JSON pointer with its way out; a mask's items in draw order (what it cuts, where it
// ends, masks that do not nest), sampled over a clip; and the mask laid as a track matte by mrender: the arm seen
// inside the window and not outside it, at the ends and the middle of the clip.
import std;
import mlibs.math;
import hanim.skeleton;
import hanim.skeleton.rig;
import mrender.raster;
import mrender.vector;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace flat = hanim::skeleton::flat;
namespace rig = hanim::skeleton::rig;
using mlibs::math::Vec2;

namespace {

// An arm of two bones reaching a target, a card behind it, a window that shows the arm and hand only inside it.
constexpr std::string_view arm = R"({
  "$format": "rig@1",
  "rig": {
    "bones": [
      { "name": "root" },
      { "name": "upper", "parent": "root", "length": 40 },
      { "name": "lower", "parent": "upper", "length": 36, "x": 40 },
      { "name": "target", "parent": "root", "x": 60, "y": 20 }
    ],
    "slots": [
      { "name": "card", "bone": "root", "attachment": "card" },
      { "name": "window", "bone": "root", "attachment": "window" },
      { "name": "arm", "bone": "upper", "attachment": "arm" },
      { "name": "hand", "bone": "lower", "attachment": "hand" }
    ],
    "skins": [{ "name": "default", "attachments": [
      { "slot": "card", "name": "card", "region": { "x": 30, "width": 160, "height": 110, "colour": [0.9, 0.9, 0.9] } },
      { "slot": "window", "name": "window", "mask": { "until": "hand", "vertices": [
          { "bone": "root", "at": [-12, -30] }, { "bone": "root", "at": [72, -30] }, { "bone": "root", "at": [72, 30] }, { "bone": "root", "at": [-12, 30] }] } },
      { "slot": "arm", "name": "arm", "region": { "x": 20, "width": 44, "height": 12, "colour": [0.2, 0.4, 0.9, 1] } },
      { "slot": "hand", "name": "hand", "mesh": { "colour": [0.9, 0.3, 0.2, 1], "uvs": [[0, 0], [36, 0], [36, 12], [0, 12]], "triangles": [0, 1, 2, 0, 2, 3], "vertices": [
          [{ "bone": "lower", "at": [0, 6], "weight": 0.5 }, { "bone": "upper", "at": [40, 6], "weight": 0.5 }],
          { "bone": "lower", "at": [36, 6] }, { "bone": "lower", "at": [36, -6] },
          [{ "bone": "lower", "at": [0, -6], "weight": 0.5 }, { "bone": "upper", "at": [40, -6], "weight": 0.5 }]] } }] }],
    "ik": [{ "name": "reach", "bones": ["upper", "lower"], "target": "target", "bend": 1 }],
    "clips": [{ "name": "wave", "duration": 1, "bones": [{ "bone": "target", "channel": "translate", "keys": [
      { "time": 0, "value": [0, 0], "ease": "smoothstep" }, { "time": 0.5, "value": [-30, 28], "ease": "smoothstep" }, { "time": 1, "value": [0, 0] }] }] }]
  }
})";

rig::Document read_arm() {
    auto read = rig::read(arm, "arm.rig.xdef.json");
    expect(fatal(read.has_value())) << (read ? "" : read.error().text());
    return std::move(*read);
}

// The text with `from` replaced by `to` (once), read: the problem's pointer and text.
std::pair<std::string, std::string> problem_of(std::string_view from, std::string_view to) {
    std::string text(arm);
    const auto at = text.find(from);
    expect(fatal(at != std::string::npos)) << from;
    text.replace(at, from.size(), to);
    const auto read = rig::read(text, "arm.rig.xdef.json");
    expect(fatal(!read.has_value())) << "refused: " << to;
    return {read.error().at, read.error().text()};
}

bool near(float one, float other, float within = 1e-3f) { return std::abs(one - other) <= within; }

// The rig drawn as the `rig` subject draws it: the masks as track mattes, y up in the rig and down in the picture.
mrender::raster::Surface picture_of(const rig::Document& document, double time) {
    flat::Pose pose(document.rig);
    document.clip("wave")->sample(document.rig, time, pose);
    mrender::DisplayList list;
    const auto place = [](Vec2 at) { return mrender::Point{at.x + 40, 80 - at.y}; };
    for (const flat::Draw& item : flat::drawn(document.rig, pose)) {
        mrender::Path path;
        if (item.kind == flat::Draw::Kind::mask) {
            list.push_matte(item.inverted ? mrender::MatteMode::alpha_inverted : mrender::MatteMode::alpha);
            for (std::size_t index = 0; index < item.positions.size(); ++index) index == 0 ? path.move_to(place(item.positions[index])) : path.line_to(place(item.positions[index]));
            path.close();
            list.fill_path(path, mrender::FillRule::nonzero, mrender::Paint::solid({1, 1, 1, 1}));
            list.matte_content();
        } else {
            for (std::size_t index = 0; index + 2 < item.triangles.size(); index += 3)
                path.move_to(place(item.positions[item.triangles[index]])).line_to(place(item.positions[item.triangles[index + 1]])).line_to(place(item.positions[item.triangles[index + 2]])).close();
            list.fill_path(path, mrender::FillRule::nonzero, mrender::Paint::solid({item.colour.r, item.colour.g, item.colour.b, item.colour.a}));
        }
        for (std::uint8_t closed = 0; closed < item.closes; ++closed) list.pop_matte();
    }
    mrender::raster::Surface surface(240, 160);
    mrender::CpuRenderer renderer;
    renderer.render(list, surface, {}, {.background = mrender::Color::white()});
    return surface;
}

}  // namespace

static UTest cases{"hanim.skeleton.rig", [] {
    "a rig document reads into the rig and the clip written by hand: names resolved, defaults taken, the same pose at every moment"_test = [] {
        const rig::Document document = read_arm();
        const flat::Definition& definition = document.rig.definition();
        expect(eq(definition.bones.size(), 4u) && eq(definition.slots.size(), 4u) && eq(definition.skins.front().entries.size(), 4u));
        expect(eq(definition.bones[2].parent, 1) && near(definition.bones[2].position.x, 40)) << "lower: a child of upper, 40 along it";
        expect(eq(definition.bones[1].scale.x, 1.0f)) << "a scale not written is 1";
        expect(eq(definition.ik.front().target, 3u) && eq(definition.ik.front().bones.size(), 2u));
        expect(eq(document.clips.size(), 1u) && near(document.clips.front().duration, 1));
        expect(eq(document.pictures.size(), 0u)) << "no attachment names a picture";
        // The same rig by hand: the poses agree to the bit.
        flat::Definition by_hand = definition;
        auto made = flat::Rig::make(std::move(by_hand));
        expect(fatal(made.has_value()));
        flat::Clip clip;
        clip.name = "wave", clip.duration = 1;
        auto ease = hanim::parse_ease("smoothstep");
        clip.bones.push_back({.bone = 3, .channel = flat::Channel::translate, .keys = {{0, {0, 0}, *ease}, {0.5f, {-30, 28}, *ease}, {1, {0, 0}, {}}}});
        for (const double time : {0.0, 0.25, 0.5, 0.8, 1.0}) {
            flat::Pose read_pose(document.rig), hand_pose(*made);
            document.clip("wave")->sample(document.rig, time, read_pose);
            clip.sample(*made, time, hand_pose);
            expect(std::ranges::equal(read_pose.worlds(), hand_pose.worlds())) << "at " << time;
        }
    };

    "each problem is at its JSON pointer with its way out"_test = [] {
        const auto [parent_at, parent_text] = problem_of(R"("parent": "upper", "length": 36)", R"("parent": "target", "length": 36)");
        expect(eq(parent_at, std::string("/rig/bones/2/parent"))) << parent_text;
        expect(parent_text.contains("before it")) << "a parent comes first: " << parent_text;
        const auto [weight_at, weight_text] = problem_of(R"("at": [0, 6], "weight": 0.5 })", R"("at": [0, 6], "weight": 0.4 })");
        expect(weight_at.starts_with("/rig/skins/0/attachments/3/mesh/vertices/0")) << weight_at;
        expect(weight_text.contains("add to")) << weight_text;
        const auto [until_at, until_text] = problem_of(R"("until": "hand")", R"("until": "foot")");
        expect(eq(until_at, std::string("/rig/skins/0/attachments/1/mask/until"))) << until_text;
        expect(until_text.contains("name one of")) << "the way out lists the slots: " << until_text;
        const auto [order_at, order_text] = problem_of(R"({ "time": 1, "value": [0, 0] })", R"({ "time": 0.25, "value": [0, 0] })");
        expect(eq(order_at, std::string("/rig/clips/0/bones/0/keys/2/time"))) << order_text;
        const auto [key_at, key_text] = problem_of(R"("bend": 1 })", R"("bend": 1, "elbow": true })");
        expect(eq(key_at, std::string("/rig/ik/0/elbow"))) << key_text;
        expect(key_text.contains("has no key `elbow`")) << key_text;
        const auto [format_at, format_text] = problem_of(R"("rig@1")", R"("rig@2")");
        expect(eq(format_at, std::string("/$format"))) << format_text;
        const auto [chain_at, chain_text] = problem_of(R"("bones": ["upper", "lower"])", R"("bones": ["lower", "upper"])");
        expect(eq(chain_at, std::string("/rig/ik/0"))) << "the rig's own check, at the constraint: " << chain_text;
    };

    "a mask's items: it comes before what it cuts, and its matte closes after the slot it names, at every moment of the clip"_test = [] {
        const rig::Document document = read_arm();
        for (const double time : {0.0, 0.3, 0.5, 0.7, 1.0}) {
            flat::Pose pose(document.rig);
            document.clip("wave")->sample(document.rig, time, pose);
            const auto items = flat::drawn(document.rig, pose);
            expect(fatal(eq(items.size(), 4u)));
            expect(items[0].kind == flat::Draw::Kind::picture && eq(items[0].closes, std::uint8_t{0})) << "the card, not cut";
            expect(items[1].kind == flat::Draw::Kind::mask && eq(items[1].positions.size(), 4u) && !items[1].inverted) << "the window";
            expect(eq(items[2].closes, std::uint8_t{0}) && eq(items[3].closes, std::uint8_t{1})) << "the arm and the hand cut; the matte closes after the hand";
        }
        // A mask with no `until` runs to the end; one met while another is open ends that one first.
        flat::Definition definition = document.rig.definition();
        std::get<flat::Mask>(definition.skins[0].entries[1].attachment).until.clear();
        flat::Mask second;
        second.vertices = std::get<flat::Mask>(definition.skins[0].entries[1].attachment).vertices;
        second.inverted = true;
        definition.slots.insert(definition.slots.begin() + 3, flat::Slot{.name = "shade", .bone = 0, .colour = {}, .attachment = "shade", .blend = flat::Blend::normal});
        for (flat::Skin::Entry& entry : definition.skins[0].entries)
            if (entry.slot >= 3) ++entry.slot;
        definition.skins[0].entries.push_back({.slot = 3, .name = "shade", .attachment = second});
        auto made = flat::Rig::make(std::move(definition));
        expect(fatal(made.has_value())) << (made ? "" : made.error().text);
        flat::Pose pose(*made);
        pose.update(*made);
        const auto items = flat::drawn(*made, pose);
        expect(fatal(eq(items.size(), 5u)));
        expect(eq(items[2].closes, std::uint8_t{1})) << "the window closes before the shade opens";
        expect(items[3].kind == flat::Draw::Kind::mask && items[3].inverted);
        expect(eq(items[4].closes, std::uint8_t{1})) << "the shade, with no end, closes after the last item";
        expect(eq(std::ranges::fold_left(items, 0, [](int sum, const flat::Draw& item) { return sum + item.closes; }), 2)) << "every mask closed once";
        // A mask's outline is bent by the bones as a mesh is.
        const auto outline = flat::bent(pose, std::get<flat::Mask>(made->definition().skins[0].entries[1].attachment).vertices);
        expect(near(outline[1].x, 72) && near(outline[1].y, -30));
    };

    "the mask laid as a track matte: the arm and the hand show inside the window and not outside it, over the clip"_test = [] {
        const rig::Document document = read_arm();
        // Picture space: x + 40, 80 − y. The window is x −12 … 72, y −30 … 30 in the rig; the card is grey behind it all.
        const auto inside = [](Vec2 at, float margin) { return at.x > -12 + margin && at.x < 72 - margin && at.y > -30 + margin && at.y < 30 - margin; };
        const auto outside = [](Vec2 at, float margin) { return at.x < -12 - margin || at.x > 72 + margin || at.y < -30 - margin || at.y > 30 + margin; };
        std::size_t shown = 0, cut = 0;
        for (const double time : {0.0, 0.25, 0.4, 0.5, 0.6, 0.75, 1.0}) {
            const auto surface = picture_of(document, time);
            flat::Pose pose(document.rig);
            document.clip("wave")->sample(document.rig, time, pose);
            // Points on the arm's middle line (the upper bone, clear of the hand) and the hand's (the lower bone).
            const auto look = [&](std::uint32_t bone, float along, auto&& coloured) {
                const Vec2 at = pose.worlds()[bone].apply({along, 0});
                const auto pixel_x = static_cast<int>(std::lround(at.x + 40)), pixel_y = static_cast<int>(std::lround(80 - at.y));
                if (inside(at, 3)) {
                    expect(coloured(surface.at(pixel_x, pixel_y))) << "drawn inside the window at " << time << " (" << at.x << ", " << at.y << ")";
                    ++shown;
                } else if (outside(at, 3)) {
                    expect(!coloured(surface.at(pixel_x, pixel_y))) << "cut outside the window at " << time << " (" << at.x << ", " << at.y << ")";
                    ++cut;
                }
            };
            const auto arm_blue = [](mrender::raster::Rgba8 pixel) { return pixel.b > 180 && pixel.r < 120; };
            const auto hand_red = [](mrender::raster::Rgba8 pixel) { return pixel.r > 180 && pixel.g < 140; };
            for (float along = 2; along <= 30; along += 4) look(1, along, arm_blue);
            for (float along = 6; along <= 34; along += 4) look(2, along, hand_red);
        }
        expect(gt(shown, std::size_t{20}) && gt(cut, std::size_t{3})) << "both sides were seen: " << shown << " drawn, " << cut << " cut";
    };
}};
