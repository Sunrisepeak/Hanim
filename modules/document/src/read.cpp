// Reading a document: the JSON's syntax (where it breaks, by line and
// column), then every field checked against what it may be — every problem,
// each at its JSON pointer, before anything is built.
module hanim.document;

import std;
import mlibs.geom;
import mlibs.json;
import nlohmann.json;

namespace hanim::document {

namespace {

using Json = nlohmann::json;

constexpr std::array step_names{
    std::pair{StepKind::sequence, std::string_view("sequence")}, std::pair{StepKind::parallel, std::string_view("parallel")},
    std::pair{StepKind::stagger, std::string_view("stagger")},   std::pair{StepKind::wait, std::string_view("wait")},
    std::pair{StepKind::loop, std::string_view("loop")},         std::pair{StepKind::marker, std::string_view("marker")},
    std::pair{StepKind::move_to, std::string_view("move_to")},   std::pair{StepKind::move_by, std::string_view("move_by")},
    std::pair{StepKind::rotate_to, std::string_view("rotate_to")}, std::pair{StepKind::rotate_by, std::string_view("rotate_by")},
    std::pair{StepKind::scale_to, std::string_view("scale_to")}, std::pair{StepKind::scale_by, std::string_view("scale_by")},
    std::pair{StepKind::fill_to, std::string_view("fill_to")},   std::pair{StepKind::fade_to, std::string_view("fade_to")},
    std::pair{StepKind::morph, std::string_view("morph")},       std::pair{StepKind::drop, std::string_view("drop")},
    std::pair{StepKind::pulse, std::string_view("pulse")},       std::pair{StepKind::shake, std::string_view("shake")},
    std::pair{StepKind::wobble, std::string_view("wobble")},
    std::pair{StepKind::fade_in, std::string_view("fade_in")},   std::pair{StepKind::rise_in, std::string_view("rise_in")},
    std::pair{StepKind::sink_in, std::string_view("sink_in")},   std::pair{StepKind::slide_in, std::string_view("slide_in")},
    std::pair{StepKind::settle_in, std::string_view("settle_in")}, std::pair{StepKind::settle_out, std::string_view("settle_out")},
    std::pair{StepKind::pop_in, std::string_view("pop_in")},     std::pair{StepKind::zoom_in, std::string_view("zoom_in")},
    std::pair{StepKind::spin_in, std::string_view("spin_in")},   std::pair{StepKind::unfold_in, std::string_view("unfold_in")},
    std::pair{StepKind::write_in, std::string_view("write_in")}, std::pair{StepKind::drop_in, std::string_view("drop_in")},
    std::pair{StepKind::fade_out, std::string_view("fade_out")}, std::pair{StepKind::rise_out, std::string_view("rise_out")},
    std::pair{StepKind::sink_out, std::string_view("sink_out")}, std::pair{StepKind::slide_out, std::string_view("slide_out")},
    std::pair{StepKind::pop_out, std::string_view("pop_out")},   std::pair{StepKind::zoom_out, std::string_view("zoom_out")},
    std::pair{StepKind::spin_out, std::string_view("spin_out")}, std::pair{StepKind::fold_out, std::string_view("fold_out")},
    std::pair{StepKind::unwrite, std::string_view("unwrite")},   std::pair{StepKind::bounce, std::string_view("bounce")},
    std::pair{StepKind::flash, std::string_view("flash")},       std::pair{StepKind::heartbeat, std::string_view("heartbeat")},
    std::pair{StepKind::rubber_band, std::string_view("rubber_band")}, std::pair{StepKind::swing, std::string_view("swing")},
    std::pair{StepKind::tada, std::string_view("tada")},         std::pair{StepKind::nudge, std::string_view("nudge")},
    std::pair{StepKind::bob, std::string_view("bob")},           std::pair{StepKind::breathe, std::string_view("breathe")},
    std::pair{StepKind::spin, std::string_view("spin")},         std::pair{StepKind::sway, std::string_view("sway")},
    std::pair{StepKind::orbit, std::string_view("orbit")},       std::pair{StepKind::blink, std::string_view("blink")},
    std::pair{StepKind::arc_to, std::string_view("arc_to")},     std::pair{StepKind::swap, std::string_view("swap")},
    std::pair{StepKind::reorder, std::string_view("reorder")},   std::pair{StepKind::turn, std::string_view("turn")},
    std::pair{StepKind::place_to, std::string_view("place_to")}, std::pair{StepKind::turn_to, std::string_view("turn_to")},
    std::pair{StepKind::turn_through, std::string_view("turn_through")}, std::pair{StepKind::scale3_to, std::string_view("scale3_to")},
    std::pair{StepKind::color3_to, std::string_view("color3_to")}, std::pair{StepKind::camera_orbit, std::string_view("camera_orbit")},
    std::pair{StepKind::camera_dolly, std::string_view("camera_dolly")}, std::pair{StepKind::camera_through, std::string_view("camera_through")},
    std::pair{StepKind::camera_hand, std::string_view("camera_hand")}, std::pair{StepKind::focus_to, std::string_view("focus_to")},
    std::pair{StepKind::place_through, std::string_view("place_through")},
    std::pair{StepKind::camera_to, std::string_view("camera_to")}, std::pair{StepKind::flow_to, std::string_view("flow_to")}, std::pair{StepKind::burst, std::string_view("burst")},   std::pair{StepKind::view_to, std::string_view("view_to")},
    std::pair{StepKind::rewind, std::string_view("rewind")},
};

// How deep pictures of animations may go, and how many pictures a document has, those in them among them.
constexpr int picture_depth = 4;
constexpr std::size_t most_pictures = 32;
std::expected<Document, Problems> read_at(std::string_view text, const Extensions& extensions, int nesting);
std::size_t pictures_of(const Document& document) {
    std::size_t count = 0;
    for (const ObjectSpec& object : document.objects)
        if (object.shape.kind == ShapeKind::picture) count += 1 + (object.shape.picture.animation ? pictures_of(*object.shape.picture.animation) : 0);
    return count;
}

// The recipes' one parameter each, their defaults and loops' courses: hanim's
// library by name (anim::recipes()); a document writes an angle in degrees.
constexpr double degrees = std::numbers::pi / 180;

// The document's checker: each read notes what is wrong where it is.
// Not on mlibs.json's Reader: these sentences are the format's own and the order of the problems is part of its result.
class Reader {
public:
    const Extensions& extensions;
    int nesting = 0;  // how many pictures of animations this document is in
    Problems problems;
    std::set<std::string> nodes;  // the world's node ids, for its steps
    std::set<std::string> clouds, characters, walkers;  // … those that are clouds, have a character, have one that goes
    std::vector<std::pair<std::string, std::string>> bodies;  // where a form is a character's, and whose
    // A text split into letters or words: its pieces' objects, and where each stands from the text's origin.
    std::map<std::string, std::vector<std::pair<std::string, Vec2>>> groups;
    std::vector<std::pair<std::string, std::string>> goals;  // where a character names a node, and which
    std::set<std::string> unpainted;  // where an object has neither fill nor stroke written
    std::optional<WorldReader> world_reading;                // the host's, made on the first that needs it
    WorldReader* worlds() {
        if (!world_reading && extensions.reads_world) world_reading = extensions.reads_world(extensions);
        return world_reading ? &*world_reading : nullptr;
    }

    void problem(std::string where, std::string text) { problems.push_back({std::move(where), std::move(text)}); }
    // A text's `face`: "sans" (as when none is said) or "mono".
    TextSpec::Face face_of(const Json& value, const std::string& where) {
        const std::string said = value.is_string() ? value.get<std::string>() : std::string();
        if (said != "sans" && said != "mono") problem(where, "a face is \"sans\" or \"mono\"");
        return said == "mono" ? TextSpec::Face::mono : TextSpec::Face::sans;
    }

    // Only the keys a thing may have; a misspelt one is named with what it may be.
    void keys(const Json& value, const std::string& where, std::initializer_list<std::string_view> allowed) {
        for (auto item = value.begin(); item != value.end(); ++item)
            if (const std::string& key = item.key(); std::ranges::find(allowed, std::string_view(key)) == allowed.end()) {
                std::string names;
                for (const auto name : allowed) names += std::format("{}{}", names.empty() ? "" : ", ", name);
                problem(where + "/" + key, std::format("`{}` is not a field here (fields: {})", key, names));
            }
    }
    std::optional<double> number(const Json& value, const std::string& where, double low, double high) {
        if (!value.is_number()) {
            problem(where, "a number");
            return std::nullopt;
        }
        const double result = value.get<double>();
        if (!std::isfinite(result) || result < low || result > high) {
            problem(where, std::format("{} is outside {} … {}", result, low, high));
            return std::nullopt;
        }
        return result;
    }
    std::optional<Vec2> pair(const Json& value, const std::string& where, double low, double high) {
        if (!value.is_array() || value.size() != 2) {
            problem(where, "a pair [x, y]");
            return std::nullopt;
        }
        const auto x = number(value[0], where + "/0", low, high), y = number(value[1], where + "/1", low, high);
        if (!x || !y) return std::nullopt;
        return Vec2{*x, *y};
    }
    std::optional<Vec3> triple(const Json& value, const std::string& where, double low, double high) {
        if (!value.is_array() || value.size() != 3) {
            problem(where, "three numbers [x, y, z]");
            return std::nullopt;
        }
        const auto x = number(value[0], where + "/0", low, high), y = number(value[1], where + "/1", low, high), z = number(value[2], where + "/2", low, high);
        if (!x || !y || !z) return std::nullopt;
        return Vec3{*x, *y, *z};
    }
    // A rotation: a quaternion [x, y, z, w] (made of length 1), or {"axis": [x, y, z], "degrees": d}.
    std::optional<Rotation> rotation(const Json& value, const std::string& where) {
        if (value.is_object()) {
            keys(value, where, {"axis", "degrees"});
            const auto axis = value.contains("axis") ? triple(value["axis"], where + "/axis", -1e5, 1e5) : std::optional<Vec3>{};
            const auto angle = value.contains("degrees") ? number(value["degrees"], where + "/degrees", -36000, 36000) : std::optional<double>{};
            if (!axis || !angle) {
                if (!value.contains("axis") || !value.contains("degrees")) problem(where, "a turn about an axis: {\"axis\": [x, y, z], \"degrees\": d}");
                return std::nullopt;
            }
            return mlibs::math::Quat::about({static_cast<float>(axis->x), static_cast<float>(axis->y), static_cast<float>(axis->z)}, static_cast<float>(*angle * degrees));
        }
        if (!value.is_array() || value.size() != 4) {
            problem(where, "a rotation: a quaternion [x, y, z, w], or {\"axis\": [x, y, z], \"degrees\": d}");
            return std::nullopt;
        }
        std::array<double, 4> parts{};
        for (std::size_t index = 0; index < 4; ++index)
            if (auto one = number(value[index], std::format("{}/{}", where, index), -1e5, 1e5)) parts[index] = *one;
            else return std::nullopt;
        const double length = std::sqrt(parts[0] * parts[0] + parts[1] * parts[1] + parts[2] * parts[2] + parts[3] * parts[3]);
        if (!(length > 1e-9)) {
            problem(where, "a quaternion of no length: [0, 0, 0, 1] is no turn");
            return std::nullopt;
        }
        return Rotation{static_cast<float>(parts[0] / length), static_cast<float>(parts[1] / length), static_cast<float>(parts[2] / length), static_cast<float>(parts[3] / length)};
    }
    // A scale in space: one factor, or [x, y, z].
    std::optional<Vec3> scale3(const Json& value, const std::string& where) {
        if (value.is_number()) {
            const auto factor = number(value, where, 1e-4, 1e4);
            return factor ? std::optional<Vec3>(Vec3{*factor, *factor, *factor}) : std::nullopt;
        }
        return triple(value, where, 1e-4, 1e4);
    }

    // A camera's step, or a node's step to points: read by the host that films.
    void filmed(const Json& value, const std::string& where, std::string_view name, StepSpec& step) {
        auto words = std::make_shared<MoveWords>();
        std::vector<std::pair<std::string, std::string>> named;
        move_words(name, value, where, *words, step, named);
        for (const auto& [place, node] : named)
            if (!nodes.contains(node)) problem(place, std::format("no node `{}` in the world", node));
        step.moves = std::move(words);
    }
    // ── the words of what moves: a camera, a node held or sent to a point ──
    WorldPoint world_point(const Json& value, const std::string& where, std::vector<std::pair<std::string, std::string>>& named) {
        WorldPoint out{.where = where};
        if (!value.is_object()) {
            out.plus = triple(value, where, -1e5, 1e5).value_or(Vec3{});
            return out;
        }
        keys(value, where, {"node", "joint", "plus", "turned", "lag"});
        if (!value.contains("node")) problem(where, "a place [x, y, z], or a node's as it is at the moment: {\"node\": …, \"joint\"?: …, \"plus\"?: [x, y, z]}");
        else if (auto id = text(value["node"], where + "/node")) named.emplace_back(where + "/node", out.node = *id);
        if (value.contains("joint")) out.joint = text(value["joint"], where + "/joint").value_or("");
        if (value.contains("plus")) out.plus = triple(value["plus"], where + "/plus", -1e5, 1e5).value_or(Vec3{});
        if (value.contains("turned")) {
            if (!value["turned"].is_boolean()) problem(where + "/turned", "true or false: `plus` in the node's own axes, or the world's");
            else out.turned = value["turned"].get<bool>();
        }
        if (value.contains("lag")) out.lag = number(value["lag"], where + "/lag", 0, 30).value_or(0);
        return out;
    }
    // A node's point: where its holder is at the moment, not a while after.
    WorldPoint node_point(const Json& value, const std::string& where, std::vector<std::pair<std::string, std::string>>& named) {
        if (value.is_object() && value.contains("lag")) problem(where + "/lag", "a node is where its holder is at the moment; `lag` is the camera's");
        return world_point(value, where, named);
    }
    // A node's name, or a point.
    WorldPoint sharp_at(const Json& value, const std::string& where, std::vector<std::pair<std::string, std::string>>& named) {
        if (!value.is_string()) return world_point(value, where, named);
        WorldPoint out{.where = where};
        named.emplace_back(where, out.node = value.get<std::string>());
        return out;
    }
    MoveKey move_key(const Json& value, const std::string& where, std::vector<std::pair<std::string, std::string>>& named) {
        MoveKey out;
        if (value.contains("at")) out.at = world_point(value["at"], where + "/at", named);
        if (value.contains("look")) out.look = world_point(value["look"], where + "/look", named);
        if (value.contains("fov"))
            if (const auto angle = number(value["fov"], where + "/fov", 1, 170)) out.field_of_view = *angle * degrees;
        if (value.contains("roll"))
            if (const auto angle = number(value["roll"], where + "/roll", -36000, 36000)) out.roll = *angle * degrees;
        return out;
    }
    void hand(const Json& value, const std::string& where, MoveWords& words) {
        if (!value.contains("amount")) problem(where, "a hand says how far it wanders: `amount`, in the world's units (0: it is put down)");
        else words.amount = number(value["amount"], where + "/amount", 0, 1e4).value_or(0);
        if (value.contains("rate")) words.rate = number(value["rate"], where + "/rate", 0, 100).value_or(1);
        if (value.contains("seed")) words.seed = static_cast<std::uint64_t>(number(value["seed"], where + "/seed", 0, 1e15).value_or(1));
    }
    // The keys of a way, each at its moment: `time` from the step's start, or `for` so long after the one before.
    void way(const Json& value, const std::string& where, bool camera, MoveWords& words, StepSpec& step,
             std::vector<std::pair<std::string, std::string>>& named) {
        if (!value.contains("keys") || !value["keys"].is_array() || value["keys"].size() < 2) {
            problem(where, camera ? "a way has two keys or more: [{\"at\", \"look\", \"for\": seconds}, …]; to one place is `camera_to`"
                                  : "a way has two keys or more: [{\"at\": [x, y, z], \"for\": seconds}, …]; to one place is `place_to`");
            return;
        }
        double before = 0;
        for (std::size_t index = 0; index < value["keys"].size(); ++index) {
            const Json& one = value["keys"][index];
            const std::string at = std::format("{}/keys/{}", where, index);
            if (!one.is_object()) {
                problem(at, "a key is an object: where, and when (`for`, or `time`)");
                continue;
            }
            MoveKey key;
            if (camera) keys(one, at, {"at", "look", "fov", "roll", "time", "for"}), key = move_key(one, at, named);
            else {
                keys(one, at, {"at", "time", "for"});
                if (one.contains("at")) key.at = node_point(one["at"], at + "/at", named);
                else problem(at, "a node's key says where: `at` [x, y, z], or a node's point {\"node\": …}");
            }
            if (one.contains("time") == one.contains("for")) problem(at, "a key says when: `time` (seconds from the step's start) or `for` (after the key before)");
            else if (one.contains("for")) key.time = before + number(one["for"], at + "/for", 1e-3, 3600).value_or(1);
            else if (const auto time = number(one["time"], at + "/time", 1e-3, 3600)) {
                key.time = *time;
                if (!(key.time > before)) problem(at + "/time", std::format("after the key before it, which is at {}", before));
            }
            before = std::max(before, key.time);
            words.keys.push_back(std::move(key));
        }
        step.duration = seconds(before);
    }
    void move_words(std::string_view kind, const Json& value, const std::string& where, MoveWords& words, StepSpec& step,
                      std::vector<std::pair<std::string, std::string>>& named) {
        if (kind == "camera") {
            if (!value.is_object()) {
                problem(where, "a camera is {\"at\": [x, y, z], \"look\": [x, y, z], \"fov\": degrees, \"focus\": a node or [x, y, z], \"aperture\": 0.03}");
                return;
            }
            keys(value, where, {"at", "look", "fov", "roll", "focus", "aperture", "hand"});
            words.keys.push_back(move_key(value, where, named));
            if (value.contains("focus")) words.focus = sharp_at(value["focus"], where + "/focus", named), words.aperture = 0.03;
            if (value.contains("aperture")) words.aperture = number(value["aperture"], where + "/aperture", 0, 100).value_or(0.03);
            if (value.contains("hand")) {
                if (!value["hand"].is_object()) problem(where + "/hand", "{\"amount\", \"rate\", \"seed\"}");
                else keys(value["hand"], where + "/hand", {"amount", "rate", "seed"}), hand(value["hand"], where + "/hand", words);
            }
        } else if (kind == "at") {
            words.keys.push_back({.at = node_point(value, where, named)});
        } else if (kind == "place_to") {
            words.keys.push_back({.at = node_point(value["to"], where + "/to", named)});
        } else if (kind == "camera_to") {
            keys(value, where, {"do", "at", "look", "fov", "roll", "duration", "ease"});
            if (!value.contains("at") && !value.contains("look") && !value.contains("fov") && !value.contains("roll"))
                problem(where, "`camera_to` says what changes: where the camera goes (`at`), what it looks at (`look`), `fov`, `roll`");
            words.keys.push_back(move_key(value, where, named));
        } else if (kind == "camera_through") {
            keys(value, where, {"do", "keys"});
            way(value, where, true, words, step, named);
        } else if (kind == "place_through") {
            keys(value, where, {"do", "node", "keys"});
            way(value, where, false, words, step, named);
        } else if (kind == "camera_orbit") {
            keys(value, where, {"do", "around", "radius", "from", "turn", "height", "duration", "ease"});
            if (value.contains("around")) words.subject = world_point(value["around"], where + "/around", named);
            if (value.contains("radius")) step.radius = number(value["radius"], where + "/radius", 1e-3, 1e5).value_or(3);
            if (value.contains("from")) step.from = number(value["from"], where + "/from", -36000, 36000).value_or(0) * degrees;
            if (value.contains("turn")) step.around = number(value["turn"], where + "/turn", -36000, 36000).value_or(360) * degrees;
            if (value.contains("height")) step.height = number(value["height"], where + "/height", -1e5, 1e5).value_or(0);
        } else if (kind == "camera_dolly") {
            keys(value, where, {"do", "subject", "distance", "keep_framing", "duration", "ease"});
            if (!value.contains("subject")) problem(where, "`camera_dolly` names its `subject`: [x, y, z] or a node's");
            else words.subject = world_point(value["subject"], where + "/subject", named);
            if (value.contains("distance")) step.distance = number(value["distance"], where + "/distance", -1e5, 1e5).value_or(1);
            if (value.contains("keep_framing")) {
                if (!value["keep_framing"].is_boolean()) problem(where + "/keep_framing", "true or false");
                else step.keep_framing = value["keep_framing"].get<bool>();
            }
        } else if (kind == "camera_hand") {
            keys(value, where, {"do", "amount", "rate", "seed", "duration"});
            hand(value, where, words);
        } else if (kind == "focus_to") {
            keys(value, where, {"do", "to", "aperture", "duration", "ease"});
            if (!value.contains("to") && !value.contains("aperture")) problem(where, "`focus_to` says to what the lens goes: `to` a node or [x, y, z]; or how wide it is: `aperture`");
            if (value.contains("to")) words.focus = sharp_at(value["to"], where + "/to", named);
            if (value.contains("aperture")) words.aperture = number(value["aperture"], where + "/aperture", 0, 100).value_or(0.03);
        }
    }

    // `moves`: a surface's height may name t, the seconds (a cloud's form).
    MeshSpec mesh(const Json& value, const std::string& where, bool moves = false) {
        MeshSpec result;
        if (!value.is_object() || value.size() != 1) {
            problem(where, "one mesh: {\"box\": [w, h, d]}, {\"sphere\": r}, {\"cylinder\": {\"radius\", \"height\"}}, {\"text\": {\"text\", \"size\", \"thickness\"}}, {\"plate\": {\"path\", \"thickness\"}}, {\"surface\": {\"y\": …}}, {\"axes\": length}, {\"gltf\": \"file.glb\"} or {\"cloud\": {\"form\": …}}");
            return result;
        }
        const auto first = value.begin();
        const std::string kind = first.key();
        const Json& body = first.value();
        const std::string at = where + "/" + kind;
        if (kind == "box") {
            result.kind = MeshKind::box;
            result.size = triple(body, at, 1e-4, 1e4).value_or(Vec3{1, 1, 1});
        } else if (kind == "sphere") {
            result.kind = MeshKind::sphere;
            result.radius = number(body, at, 1e-4, 1e4).value_or(0.5);
        } else if (kind == "cylinder") {
            result.kind = MeshKind::cylinder;
            if (!body.is_object()) {
                problem(at, "a cylinder is {\"radius\": r, \"height\": h}");
            } else {
                keys(body, at, {"radius", "height"});
                if (body.contains("radius")) result.radius = number(body["radius"], at + "/radius", 1e-4, 1e4).value_or(0.5);
                if (body.contains("height")) result.height = number(body["height"], at + "/height", 1e-4, 1e4).value_or(1);
            }
        } else if (kind == "plate") {
            result.kind = MeshKind::plate;
            if (!body.is_object() || !body.contains("path")) {
                problem(at, "a plate is {\"path\": SVG path data, \"thickness\": 0.1, \"unit\": how large one of its units is}");
            } else {
                keys(body, at, {"path", "thickness", "unit"});
                if (auto path = text(body["path"], at + "/path")) result.data = *path;
                if (const auto read = mlibs::geom::parse_path_data(result.data); !read) problem(at + "/path", std::format("at byte {}: {}", read.error().offset, read.error().message));
                if (body.contains("thickness")) result.thickness = number(body["thickness"], at + "/thickness", 1e-4, 1e4).value_or(0.1);
                if (body.contains("unit")) result.unit = number(body["unit"], at + "/unit", 1e-6, 1e4).value_or(1);
            }
        } else if (kind == "text") {
            // Words as a plate of their outline, standing on their baseline.
            result.kind = MeshKind::plate;
            if (!body.is_object() || !body.contains("text")) {
                problem(at, "words in space are {\"text\": \"hi\", \"size\": 1, \"weight\": 800, \"thickness\": 0.2}");
                return result;
            }
            keys(body, at, {"text", "size", "weight", "spacing", "thickness", "face"});
            constexpr double drawn = 1000;  // the outline's own size: its numbers are to a hundredth
            const double size = body.contains("size") ? number(body["size"], at + "/size", 1e-3, 1e4).value_or(1) : 1;
            TextSpec spec{.text = text(body["text"], at + "/text").value_or(""), .size = drawn};
            if (body.contains("weight")) spec.weight = number(body["weight"], at + "/weight", 100, 900).value_or(600);
            if (body.contains("spacing")) spec.spacing = number(body["spacing"], at + "/spacing", -1e3, 1e3).value_or(0) * drawn / size;
            if (body.contains("face")) spec.face = face_of(body["face"], at + "/face");
            result.thickness = body.contains("thickness") ? number(body["thickness"], at + "/thickness", 1e-4, 1e4).value_or(0.2) : size / 5;
            result.unit = size / drawn;
            if (spec.text.empty()) return result;
            if (!extensions.text) {
                problem(at, "words are set by a host with fonts (hanim.studio: `hanim document.check`); here, give their outline as a `plate`");
                return result;
            }
            if (auto set = extensions.text(spec); set && !set->empty()) result.data = std::move(set->front().path), result.origin = {0, set->front().baseline};
            else problem(at, set ? std::string("the text draws nothing") : set.error());
        } else if (kind == "axes") {
            result.kind = MeshKind::axes;
            result.length = number(body, at, 1e-3, 1e4).value_or(1.5);
        } else if (kind == "gltf") {
            result.kind = MeshKind::gltf;
            if (auto file = text(body, at)) {
                result.data = *file;
                if (result.data.contains("..") || result.data.starts_with('/') || result.data.contains('\\'))
                    problem(at, "a file beside the document (no `..`, no absolute path)");
            }
        } else if (kind == "surface") {
            result.kind = MeshKind::surface;
            if (!body.is_object() || !body.contains("y")) {
                problem(at, "a surface is {\"y\": \"0.3*sin(2x)*cos(2z)\", \"x\": [from, to], \"z\": [from, to], \"cells\": 32} (its height y over each x and z)");
            } else {
                keys(body, at, {"y", "x", "z", "cells"});
                if (auto y = text(body["y"], at + "/y")) {
                    result.data = *y;
                    if (!extensions.surface_reads)
                        problem(at + "/y", "a surface is read by a host with hanim.math (hanim.studio: `hanim document.check`); here, a mesh of a glTF file");
                    else if (const auto why = extensions.surface_reads(result.data, moves)) problem(at + "/y", *why);
                }
                const auto range = [&](std::string_view key, GraphRange& into) {
                    if (!body.contains(key)) return;
                    const auto ends = pair(body[std::string(key)], std::format("{}/{}", at, key), -1e4, 1e4);
                    if (ends && !(ends->x < ends->y)) problem(std::format("{}/{}", at, key), "a range goes from a number to a larger one");
                    else if (ends) into = {ends->x, ends->y, 0};
                };
                range("x", result.x);
                range("z", result.z);
                if (body.contains("cells")) result.cells = static_cast<int>(number(body["cells"], at + "/cells", 1, 256).value_or(32));
            }
        } else if (kind == "cloud") {
            result.kind = MeshKind::cloud;
            result.cloud = cloud(body, at);
        } else {
            problem(at, std::format("`{}` is not a mesh (box, sphere, cylinder, text, plate, surface, axes, gltf, cloud)", kind));
        }
        return result;
    }

    // Points of light on a form.
    CloudSpec cloud(const Json& value, const std::string& where) {
        CloudSpec result;
        if (!value.is_object() || !value.contains("form")) {
            problem(where, "a cloud is {\"form\": {\"sphere\": 1}, \"count\": 20000, \"size\": 0.012, \"color\": [\"#4488ff\", \"#ff66aa\"], \"light\": 1}");
            return result;
        }
        keys(value, where, {"form", "count", "size", "color", "along", "light", "lamps", "rim", "vary", "seed"});
        result.form = form(value["form"], where + "/form");
        if (value.contains("count")) result.count = static_cast<std::uint32_t>(number(value["count"], where + "/count", 1, 1'000'000).value_or(20000));
        if (value.contains("size")) result.size = number(value["size"], where + "/size", 1e-5, 1e3).value_or(0.012);
        if (value.contains("light")) result.light = number(value["light"], where + "/light", 0, 1e3).value_or(1);
        if (value.contains("rim")) result.rim = number(value["rim"], where + "/rim", 0, 1).value_or(0.6);
        if (value.contains("vary")) result.vary = number(value["vary"], where + "/vary", 0, 1).value_or(0.5);
        if (value.contains("lamps")) result.lamps = number(value["lamps"], where + "/lamps", 0, 1).value_or(1);
        if (value.contains("seed")) result.seed = static_cast<std::uint64_t>(number(value["seed"], where + "/seed", 0, 9e15).value_or(1));
        if (value.contains("color")) {
            const Json& given = value["color"];
            if (given.is_array() && given.size() >= 2 && given.size() <= 8) {
                result.colors.clear();
                for (std::size_t index = 0; index < given.size(); ++index) result.colors.push_back(color(given[index], std::format("{}/color/{}", where, index)).value_or(Rgba{}));
            } else if (given.is_array()) {
                problem(where + "/color", "a cloud's colours: one, or two to eight it goes through (`along` a direction, upwards when it says none)");
            } else if (const auto one = color(given, where + "/color")) {
                result.colors = {*one, *one};
            }
        }
        if (value.contains("along")) {
            const auto way = triple(value["along"], where + "/along", -1e3, 1e3);
            if (way && (way->x != 0 || way->y != 0 || way->z != 0)) result.along = *way;
            else if (way) problem(where + "/along", "a direction: [1, 0, 0] is to the right, [0, 1, 0] up");
        }
        return result;
    }
    FormSpec form(const Json& value, const std::string& where) {
        FormSpec result;
        if (!value.is_object() || value.size() != 1) {
            problem(where, "one form: {\"sphere\": r}, {\"ball\": r}, {\"torus\": [r, tube]}, {\"box\": [w, h, d]}, {\"ring\": [r, width]}, {\"surface\": {\"y\": …}}, {\"text\": \"…\"} or {\"character\": \"node\"}");
            return result;
        }
        const std::string kind = value.begin().key();
        const Json& body = value.begin().value();
        const std::string at = where + "/" + kind;
        using Kind = FormSpec::Kind;
        if (kind == "sphere" || kind == "ball") {
            result.kind = kind == "sphere" ? Kind::sphere : Kind::ball;
            result.radius = number(body, at, 1e-4, 1e4).value_or(1);
        } else if (kind == "torus" || kind == "ring") {
            result.kind = kind == "torus" ? Kind::torus : Kind::ring;
            if (const auto both = pair(body, at, 0, 1e4)) result.radius = both->x, result.tube = both->y;
        } else if (kind == "box") {
            result.kind = Kind::box;
            result.size = triple(body, at, 1e-4, 1e4).value_or(Vec3{1, 1, 1});
        } else if (kind == "surface") {
            result.kind = Kind::surface;
            const MeshSpec made = mesh(value, where, true);
            result.data = made.data, result.x = made.x, result.z = made.z;
        } else if (kind == "text") {
            result.kind = Kind::text;
            const bool whole = body.is_object();
            if (whole) keys(body, at, {"text", "height"});
            if (auto words = text(whole && body.contains("text") ? body["text"] : body, at)) result.data = *words;
            if (whole && body.contains("height")) result.size.y = number(body["height"], at + "/height", 1e-3, 1e4).value_or(1);
            if (!extensions.text) problem(at, "words are set by a host with fonts (hanim.studio: `hanim document.check`)");
        } else if (kind == "character") {
            result.kind = Kind::character;
            if (auto node = text(body, at)) result.data = *node, bodies.emplace_back(at, *node);
        } else {
            problem(at, std::format("`{}` is not a form (sphere, ball, torus, box, ring, surface, text, character)", kind));
        }
        return result;
    }

    // A list's items, each an object, read in turn; what is not one is said.
    template <class Read>
    void each(const Json& value, std::string_view key, const std::string& where, std::string_view shape, const Read& read_one) {
        if (!value.contains(key)) return;
        const std::string at = std::format("{}/{}", where, key);
        if (!value[key].is_array() || value[key].size() > 256) return problem(at, std::format("a list of at most 256: [{}, …]", shape));
        for (std::size_t index = 0; index < value[key].size(); ++index) {
            const std::string item = std::format("{}/{}", at, index);
            if (value[key][index].is_object()) read_one(value[key][index], item);
            else problem(item, std::string(shape));
        }
    }
    std::string named(const Json& value, std::string_view key, const std::string& where, std::string_view what) {
        if (value.contains(key)) return text(value[key], std::format("{}/{}", where, key)).value_or("");
        problem(where, std::format("{} names its `{}`", what, key));
        return {};
    }
    // Another node of the world by its id, or a place [x, y, z].
    CharacterSpec::Goal goal(const Json& value, std::string_view key, const std::string& where) {
        CharacterSpec::Goal out;
        const std::string at = std::format("{}/{}", where, key);
        if (!value.contains(key)) problem(where, std::format("`{}` is a node of the world by its id, or a place [x, y, z]", key));
        else if (value[key].is_string()) out.node = text(value[key], at).value_or(""), goals.push_back({at, out.node});
        else out.at = triple(value[key], at, -1e5, 1e5).value_or(Vec3{});
        return out;
    }
    CharacterSpec character(const Json& value, const std::string& where) {
        CharacterSpec out;
        if (!value.is_object()) {
            problem(where, "a character is {\"clips\": [ … ], \"plays\": [ … ], \"gaits\": [ … ], \"goes\": [ … ], \"turns\": [ … ], \"looks\": [ … ], \"reaches\": [ … ]}");
            return out;
        }
        keys(value, where, {"clips", "plays", "gaits", "goes", "feet", "turns", "looks", "reaches", "hands", "breath"});
        if (value.contains("breath")) {
            const Json& one = value["breath"];
            const std::string at = where + "/breath";
            CharacterSpec::Breath breath;
            if (one.is_number()) breath.amount = number(one, at, 0, 4).value_or(1);
            else if (one.is_object()) {
                keys(one, at, {"amount", "seed"});
                if (one.contains("amount")) breath.amount = number(one["amount"], at + "/amount", 0, 4).value_or(1);
                if (one.contains("seed")) breath.seed = static_cast<std::uint64_t>(number(one["seed"], at + "/seed", 0, 1e9).value_or(1));
            } else {
                problem(at, "`breath` is how much (0: not at all, 1 as a person) or {\"amount\", \"seed\"}");
            }
            out.breath = breath;
        }
        each(value, "hands", where, "{\"hand\": \"hand_r\", \"curl\": 0.8}", [&](const Json& one, const std::string& at) {
            keys(one, at, {"hand", "curl", "start", "until", "fade"});
            CharacterSpec::Hand hand{.hand = named(one, "hand", at, "a hand")};
            const std::string curl = at + "/curl";
            constexpr std::array<std::string_view, 5> fingers{"thumb", "index", "middle", "ring", "pinky"};
            const auto say = "`curl` is 0 (open) to 1 (a fist): a number, five of them (thumb … pinky), or {\"thumb\": 0.3, \"index\": 0.9 …}";
            if (!one.contains("curl")) problem(at, say);
            else if (const Json& value_ = one["curl"]; value_.is_number()) hand.curl.fill(number(value_, curl, 0, 1).value_or(0));
            else if (value_.is_array() && value_.size() == 5) for (std::size_t each = 0; each < 5; ++each) hand.curl[each] = number(value_[each], std::format("{}/{}", curl, each), 0, 1).value_or(0);
            else if (value_.is_object()) {
                keys(value_, curl, {"thumb", "index", "middle", "ring", "pinky"});
                for (std::size_t each = 0; each < 5; ++each)
                    if (value_.contains(fingers[each])) hand.curl[each] = number(value_[fingers[each]], std::format("{}/{}", curl, fingers[each]), 0, 1).value_or(0);
            } else problem(curl, say);
            if (one.contains("start")) hand.start = number(one["start"], at + "/start", 0, 1e5);
            if (one.contains("until")) hand.until = number(one["until"], at + "/until", 0, 1e5);
            if (hand.until && *hand.until <= hand.start.value_or(0)) problem(at + "/until", "it is left after it is begun: `until` is later than `start`");
            if (one.contains("fade")) hand.fade = number(one["fade"], at + "/fade", 0, 60).value_or(0.3);
            out.hands.push_back(std::move(hand));
        });
        const auto names = [&](std::string_view key, std::size_t most, std::string_view what, std::vector<std::string>& into) {
            if (!value.contains(key)) return;
            const Json& list = value[key];
            const std::string at = std::format("{}/{}", where, key);
            if (!list.is_array() || list.size() > most) return problem(at, std::format("{}: {} names at most", what, most));
            for (std::size_t index = 0; index < list.size(); ++index)
                if (auto name = text(list[index], std::format("{}/{}", at, index))) into.push_back(std::move(*name));
        };
        names("clips", 8, "`clips` is a list of glTF files beside the document", out.clips);
        names("gaits", 6, "`gaits` is a list of clips that walk, jog and run", out.gaits);
        if (value.contains("feet")) {
            std::vector<std::string> feet;
            names("feet", 2, "`feet` is the two ankles, left and right", feet);
            if (feet.size() == 2) out.feet = {feet[0], feet[1]};
            else problem(where + "/feet", "`feet` is the two ankles: [\"foot_l\", \"foot_r\"]");
        }
        each(value, "goes", where, "{\"to\": [x, z], \"start\": 0, \"gait\": \"Walk_Loop\"}", [&](const Json& one, const std::string& at) {
            keys(one, at, {"to", "start", "gait"});
            CharacterSpec::Go go;
            if (!one.contains("to")) problem(at, "a go says `to` which place of the ground: [x, z]");
            else go.to = pair(one["to"], at + "/to", -1e5, 1e5).value_or(Vec2{});
            if (one.contains("start")) go.start = number(one["start"], at + "/start", 0, 600).value_or(0);
            if (one.contains("gait")) go.gait = text(one["gait"], at + "/gait").value_or("");
            if (!out.goes.empty() && go.start < out.goes.back().start) problem(at + "/start", std::format("goes are in the order they start: the one before starts at {} s", out.goes.back().start));
            out.goes.push_back(std::move(go));
        });
        each(value, "plays", where, "{\"clip\": \"Walk\", \"start\": 0}", [&](const Json& one, const std::string& at) {
            keys(one, at, {"clip", "start", "speed", "loop", "fade", "on", "mix", "until"});
            CharacterSpec::Play play{.clip = named(one, "clip", at, "a play")};
            if (one.contains("start")) play.start = number(one["start"], at + "/start", 0, 1e5).value_or(0);
            if (one.contains("speed")) play.speed = number(one["speed"], at + "/speed", -100, 100).value_or(1);
            if (one.contains("fade")) play.fade = number(one["fade"], at + "/fade", 0, 60).value_or(0.3);
            if (one.contains("loop")) {
                if (one["loop"].is_boolean()) play.loop = one["loop"].get<bool>();
                else problem(at + "/loop", "true or false");
            }
            if (one.contains("on")) play.on = text(one["on"], at + "/on").value_or("");
            if (one.contains("mix")) play.mix = number(one["mix"], at + "/mix", 0, 1).value_or(1);
            if (one.contains("until")) play.until = number(one["until"], at + "/until", 0, 1e5);
            if (play.on.empty() && (one.contains("mix") || one.contains("until"))) problem(at, "`mix` and `until` are of a play on a part of the body: give it `on` a joint");
            if (play.until && *play.until <= play.start) problem(at + "/until", "it is left after it is begun: `until` is later than `start`");
            if (!out.plays.empty() && play.start < out.plays.back().start) problem(at + "/start", std::format("plays are in the order they start: the one before starts at {} s", out.plays.back().start));
            out.plays.push_back(std::move(play));
        });
        std::set<std::string> turned, constraints;
        each(value, "turns", where, "{\"joint\": \"neck\", \"keys\": [{\"time\": 0, \"to\": {\"axis\": [0, 1, 0], \"degrees\": 30}}]}", [&](const Json& one, const std::string& at) {
            keys(one, at, {"joint", "keys"});
            CharacterSpec::Turn turn{.joint = named(one, "joint", at, "a turn"), .keys = {}};
            if (!turn.joint.empty() && !turned.insert(turn.joint).second) problem(at + "/joint", std::format("`{}` is turned by another already: one list of keys a joint", turn.joint));
            each(one, "keys", at, "{\"time\": 0, \"to\": [0, 0, 0, 1]}", [&](const Json& key, const std::string& place) {
                keys(key, place, {"time", "to", "ease"});
                CharacterSpec::Key made;
                if (key.contains("time")) made.time = number(key["time"], place + "/time", 0, 1e5).value_or(0);
                else problem(place, "a key has its `time`, in seconds");
                if (key.contains("to")) made.to = rotation(key["to"], place + "/to").value_or(Rotation{});
                else problem(place, "a key has `to`: a rotation");
                if (key.contains("ease")) {
                    if (key["ease"].is_string() && parse_ease(key["ease"].get<std::string>())) made.ease = key["ease"].get<std::string>();
                    else problem(place + "/ease", "an ease: \"smoothstep\", \"out_cubic\", \"cubic-bezier(.2, 0, 0, 1)\" …");
                }
                if (!turn.keys.empty() && made.time <= turn.keys.back().time) problem(place + "/time", std::format("keys rise in time: the one before is at {} s", turn.keys.back().time));
                turn.keys.push_back(std::move(made));
            });
            if (turn.keys.empty()) problem(at, "a turn has a key at least");
            out.turns.push_back(std::move(turn));
        });
        const auto constraint = [&](const Json& one, const std::string& at, std::string_view what, auto& made) {
            made.name = named(one, "name", at, what), made.joint = named(one, "joint", at, what);
            if (!made.name.empty() && !constraints.insert(made.name).second) problem(at + "/name", std::format("`{}` twice: what a character looks at and reaches for is told apart by name", made.name));
            if (one.contains("joints")) made.joints = static_cast<int>(number(one["joints"], at + "/joints", 1, 31).value_or(2));
            if (one.contains("mix")) made.mix = number(one["mix"], at + "/mix", 0, 1).value_or(1);
            if (one.contains("start")) made.start = number(one["start"], at + "/start", 0, 3600);
            if (one.contains("until")) made.until = number(one["until"], at + "/until", 0, 3600);
            if (made.until && *made.until <= made.start.value_or(0)) problem(at + "/until", "it is left after it is begun: `until` is later than `start`");
            if (one.contains("fade")) made.fade = number(one["fade"], at + "/fade", 0, 60).value_or(0.4);
        };
        each(value, "looks", where, "{\"name\": \"watch\", \"joint\": \"head\", \"at\": \"ball\"}", [&](const Json& one, const std::string& at) {
            keys(one, at, {"name", "joint", "joints", "at", "mix", "start", "until", "fade", "most", "facing"});
            CharacterSpec::Look look;
            constraint(one, at, "a look", look);
            look.at = goal(one, "at", at);
            if (one.contains("most")) look.most = number(one["most"], at + "/most", 0, 180).value_or(70) * degrees;
            if (one.contains("facing")) look.facing = triple(one["facing"], at + "/facing", -1e5, 1e5).value_or(look.facing);
            out.looks.push_back(std::move(look));
        });
        each(value, "reaches", where, "{\"name\": \"hold\", \"joint\": \"hand_l\", \"to\": \"ball\"}", [&](const Json& one, const std::string& at) {
            keys(one, at, {"name", "joint", "joints", "to", "mix", "start", "until", "fade", "pole"});
            CharacterSpec::Reach reach;
            constraint(one, at, "a reach", reach);
            reach.to = goal(one, "to", at);
            if (one.contains("pole")) reach.pole = triple(one["pole"], at + "/pole", -1e5, 1e5).value_or(reach.pole);
            out.reaches.push_back(std::move(reach));
        });
        return out;
    }
    std::optional<WorldSpec> world(const Json& value, const std::string& where) {
        if (!value.is_object()) {
            problem(where, "a world is {\"camera\": {…}, \"light\": [x, y, z], \"nodes\": [ … ]}");
            return std::nullopt;
        }
        keys(value, where, {"camera", "light", "ambient", "shadows", "reflections", "nodes"});
        WorldSpec result;
        if (value.contains("camera")) {
            auto words = std::make_shared<MoveWords>();
            StepSpec none;
            move_words("camera", value["camera"], where + "/camera", *words, none, goals);
            result.camera = std::move(words);
        }
        if (value.contains("light") && value["light"].is_object()) {
            const auto& light = value["light"];
            const std::string at = where + "/light";
            keys(light, at, {"toward", "color", "strength"});
            if (light.contains("toward")) result.light = triple(light["toward"], at + "/toward", -1e5, 1e5).value_or(result.light);
            if (light.contains("color")) result.light_color = color(light["color"], at + "/color").value_or(result.light_color);
            if (light.contains("strength")) result.light_strength = number(light["strength"], at + "/strength", 0, 100).value_or(1);
        } else if (value.contains("light")) {
            result.light = triple(value["light"], where + "/light", -1e5, 1e5).value_or(result.light);
        }
        if (value.contains("ambient")) result.ambient = color(value["ambient"], where + "/ambient");
        if (value.contains("shadows")) result.shadows = flag(value["shadows"], where + "/shadows");
        if (value.contains("reflections")) result.reflections = flag(value["reflections"], where + "/reflections");
        if (!value.contains("nodes") || !value["nodes"].is_array()) {
            problem(where, "a world has its nodes: [ {\"id\": …, \"mesh\": …}, … ]");
            return result;
        }
        if (value["nodes"].size() > 256) problem(where + "/nodes", "256 nodes at most");
        for (std::size_t index = 0; index < value["nodes"].size() && index < 256; ++index) {
            const auto& node = value["nodes"][index];
            const std::string at = std::format("{}/nodes/{}", where, index);
            if (!node.is_object()) {
                problem(at, "a node is {\"id\": …, \"mesh\": …, \"color\": …, \"at\": [x, y, z]}");
                continue;
            }
            keys(node, at, {"id", "mesh", "character", "color", "roughness", "metallic", "glow", "reach", "hidden", "at", "rotation", "scale"});
            NodeSpec made;
            if (node.contains("id")) {
                made.id = text(node["id"], at + "/id").value_or("");
                if (!made.id.empty() && !std::ranges::all_of(made.id, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; }))
                    problem(at + "/id", "an id is lowercase letters, digits, - and _");
                else if (!made.id.empty() && !nodes.insert(made.id).second)
                    problem(at + "/id", std::format("`{}` twice", made.id));
            } else {
                problem(at, "a node has an id");
            }
            if (node.contains("mesh")) made.mesh = mesh(node["mesh"], at + "/mesh");
            else problem(at, "a node has a mesh");
            if (node.contains("character")) {
                made.character = character(node["character"], at + "/character");
                if (made.mesh.kind != MeshKind::gltf) problem(at + "/character", "a character is a glTF file's: {\"mesh\": {\"gltf\": \"fox.glb\"}}");
            }
            if (node.contains("color")) made.color = color(node["color"], at + "/color").value_or(made.color);
            if (node.contains("roughness")) made.roughness = number(node["roughness"], at + "/roughness", 0, 1).value_or(0.6);
            if (node.contains("glow")) made.glow = number(node["glow"], at + "/glow", 0, 1000).value_or(0);
            if (node.contains("reach")) {
                made.reach = number(node["reach"], at + "/reach", 0, 1e4).value_or(0);
                if (made.glow <= 0) problem(at + "/reach", "how far a glow lights what is near it: give the node a `glow` too");
            }
            if (node.contains("hidden")) made.hidden = flag(node["hidden"], at + "/hidden");
            if (made.mesh.kind == MeshKind::cloud) {
                clouds.insert(made.id);
                if (!node.contains("color")) made.color = {1, 1, 1, 1};  // what its own colours are lit by
            }
            if (made.character) characters.insert(made.id);
            if (made.character && !made.character->goes.empty()) walkers.insert(made.id);
            if (node.contains("metallic")) made.metallic = number(node["metallic"], at + "/metallic", 0, 1).value_or(0);
            if (node.contains("at") && node["at"].is_object()) {
                MoveWords words;
                StepSpec none;
                move_words("at", node["at"], at + "/at", words, none, goals);
                if (!words.keys.empty()) made.held = std::move(words.keys.front().at);
            } else if (node.contains("at")) {
                made.at = triple(node["at"], at + "/at", -1e5, 1e5).value_or(Vec3{});
            }
            if (node.contains("rotation")) made.rotation = rotation(node["rotation"], at + "/rotation").value_or(Rotation{});
            if (node.contains("scale")) made.scale = scale3(node["scale"], at + "/scale").value_or(Vec3{1, 1, 1});
            result.nodes.push_back(std::move(made));
        }
        // What characters look at and reach for, once every node is read; never what they are part of.
        for (const auto& [place, node] : goals)
            if (!node.empty() && !nodes.contains(node)) problem(place, std::format("no node `{}` in the world", node));
        for (const auto& [place, node] : bodies)
            if (!characters.contains(node)) problem(place, std::format("no node `{}` with a character in the world", node));
        for (std::size_t index = 0; index < result.nodes.size(); ++index)
            for (const auto& [place, node] : goals)
                if (node == result.nodes[index].id && place.starts_with(std::format("{}/nodes/{}/character/", where, index))) problem(place, std::format("`{}` is the character itself: name another node, or a place [x, y, z]", node));
        return result;
    }

    std::optional<std::string> text(const Json& value, const std::string& where) {
        if (!value.is_string() || value.get<std::string>().empty()) {
            problem(where, "a nonempty string");
            return std::nullopt;
        }
        return value.get<std::string>();
    }
    std::optional<Rgba> color(const Json& value, const std::string& where) {
        if (!value.is_string()) {
            problem(where, "a colour: \"#rrggbb\" or \"#rrggbbaa\"");
            return std::nullopt;
        }
        const auto parsed = Rgba::parse_hex(value.get<std::string>());
        if (!parsed) problem(where, std::format("`{}` is not a colour (#rgb, #rgba, #rrggbb, #rrggbbaa)", value.get<std::string>()));
        return parsed;
    }

    void picture(const Json& body, const std::string& where, ShapeSpec& result) {
        constexpr std::string_view form = "a picture is {\"file\": \"boards/a.webp\", \"size\": [w, h]} or {\"animation\": {…}, \"size\": [w, h]}, with `radius`, `start`, `speed` and `loop`";
        if (!extensions.pictures) return problem(where, "a picture is drawn by a host with hanim.studio (`hanim document.render`); here, draw its outline as a `rect`");
        if (!body.is_object()) return problem(where, std::string(form));
        keys(body, where, {"file", "animation", "size", "radius", "start", "speed", "loop"});
        if (body.contains("size")) result.size = pair(body["size"], where + "/size", 0.01, 1e5).value_or(Vec2{});
        else problem(where, "a picture has a size [w, h]");
        if (body.contains("radius")) result.radius = number(body["radius"], where + "/radius", 0, 1e5).value_or(0);
        if (result.radius * 2 > std::min(result.size.x, result.size.y) && result.size.x > 0) problem(where + "/radius", "a corner no larger than half the shorter side");
        PictureSpec& shown = result.picture;
        if (body.contains("start")) shown.start = number(body["start"], where + "/start", -1e6, 1e6).value_or(0);
        if (body.contains("speed")) shown.speed = number(body["speed"], where + "/speed", -100, 100).value_or(1);
        if (body.contains("loop")) shown.loop = flag(body["loop"], where + "/loop");
        if (body.contains("file") == body.contains("animation")) return problem(where, std::string(form));
        if (body.contains("file")) {
            shown.file = text(body["file"], where + "/file").value_or("");
            if (shown.file.empty() || shown.file.contains("..") || shown.file.starts_with('/') || shown.file.contains('\\'))
                problem(where + "/file", "a file beside the document (no `..`, no absolute path)");
            return;
        }
        const Json& inner = body["animation"];
        const std::string at = where + "/animation";
        if (!inner.is_object()) return problem(at, "an animation's document, as `animation({…})` of \"hanim\" gives it");
        if (nesting >= picture_depth) return problem(at, std::format("pictures of animations go {} deep at most", picture_depth));
        if (auto read = read_at(inner.dump(), extensions, nesting + 1)) shown.animation = std::make_shared<const Document>(std::move(*read));
        else
            for (Problem& one : read.error()) problems.push_back({at + one.where, std::move(one.text)});
    }

    ShapeSpec shape(const Json& value, const std::string& where) {
        ShapeSpec result;
        if (!value.is_object() || value.size() != 1) {
            problem(where, "one shape: {\"rect\": [w, h]}, {\"circle\": r}, {\"ellipse\": [rx, ry]}, {\"polygon\": [[x, y], …]}, {\"star\": {…}}, {\"path\": \"M…\"}, {\"text\": \"words\"}, {\"formula\": {…}}, {\"graph\": {…}}, {\"combine\": {…}}, {\"line\": […]}, {\"trace\": {…}} or {\"picture\": {…}}");
            return result;
        }
        const auto first = value.begin();
        const std::string kind = first.key();
        const Json& body = first.value();
        const std::string at = where + "/" + kind;
        if (kind == "rect") {
            result.kind = ShapeKind::rect;
            if (body.is_object()) {
                keys(body, at, {"size", "radius"});
                if (body.contains("size")) result.size = pair(body["size"], at + "/size", 0.01, 1e5).value_or(Vec2{});
                else problem(at, "a rect has a size [w, h]");
                if (body.contains("radius")) result.radius = number(body["radius"], at + "/radius", 0, 1e5).value_or(0);
            } else {
                result.size = pair(body, at, 0.01, 1e5).value_or(Vec2{});
            }
            if (result.radius * 2 > std::min(result.size.x, result.size.y))
                problem(at + "/radius", "a corner radius is at most half the shorter side");
        } else if (kind == "circle") {
            result.kind = ShapeKind::circle;
            result.radius = number(body, at, 0.01, 1e5).value_or(1);
        } else if (kind == "ellipse") {
            result.kind = ShapeKind::ellipse;
            result.size = pair(body, at, 0.01, 1e5).value_or(Vec2{1, 1});
        } else if (kind == "polygon") {
            result.kind = ShapeKind::polygon;
            if (!body.is_array() || body.size() < 3) {
                problem(at, "a polygon has three points or more: [[x, y], …]");
            } else {
                for (std::size_t index = 0; index < body.size(); ++index)
                    if (auto point = pair(body[index], std::format("{}/{}", at, index), -1e5, 1e5)) result.points.push_back(*point);
            }
        } else if (kind == "path") {
            result.kind = ShapeKind::path;
            if (!body.is_string() || body.get<std::string>().empty()) {
                problem(at, "a path is SVG path data: \"M0 0 L10 0 …\"");
            } else {
                result.data = body.get<std::string>();
                if (const auto parsed = mlibs::geom::parse_path_data(result.data); !parsed)
                    problem(at, std::format("path data stops at character {}: {}", parsed.error().offset, parsed.error().message));
            }
        } else if (kind == "star") {
            result.kind = ShapeKind::star;
            if (!body.is_object()) {
                problem(at, "a star is {\"points\": 5, \"outer\": r, \"inner\": r}");
            } else {
                keys(body, at, {"points", "outer", "inner"});
                result.count = static_cast<int>(body.contains("points") ? number(body["points"], at + "/points", 3, 64).value_or(5) : 5);
                result.radius = body.contains("outer") ? number(body["outer"], at + "/outer", 0.01, 1e5).value_or(1) : 1;
                result.inner = body.contains("inner") ? number(body["inner"], at + "/inner", 0.01, 1e5).value_or(result.radius / 2) : result.radius / 2;
                if (result.inner >= result.radius) problem(at + "/inner", "a star's inner radius is less than its outer");
            }
        } else if (kind == "picture") {
            result.kind = ShapeKind::picture;
            picture(body, at, result);
        } else if (kind == "formula") {
            result.kind = ShapeKind::formula;
            if (!body.is_object()) {
                problem(at, "a formula is {\"latex\": \"x^2\", \"size\": 48}");
            } else {
                keys(body, at, {"latex", "size"});
                if (auto latex = body.contains("latex") ? text(body["latex"], at + "/latex") : std::optional<std::string>()) {
                    result.data = *latex;
                    if (!extensions.formula_reads)
                        problem(at + "/latex", "a formula is set by a host with formulas (hanim.studio: `hanim document.check`); here, draw it as a path");
                    else if (const auto why = extensions.formula_reads(result.data)) problem(at + "/latex", *why);
                } else if (!body.contains("latex")) {
                    problem(at, "a formula has its `latex`");
                }
                if (body.contains("size")) result.font_size = number(body["size"], at + "/size", 1, 2000).value_or(48);
            }
        } else if (kind == "graph") {
            result.kind = ShapeKind::graph;
            if (!body.is_object()) {
                problem(at, "a graph is {\"x\": [from, to, step], \"y\": […], \"size\": [w, h], \"functions\": [{\"y\": \"sin(x)\"}]}");
            } else {
                keys(body, at, {"x", "y", "size", "functions", "grid"});
                const auto range = [&](std::string_view key, GraphRange& into) {
                    if (!body.contains(key)) return;
                    const std::string here = std::format("{}/{}", at, key);
                    const auto& value = body[std::string(key)];
                    if (!value.is_array() || value.size() != 3) return problem(here, "a range is [from, to, step]");
                    const auto from = number(value[0], here + "/0", -1e6, 1e6), to = number(value[1], here + "/1", -1e6, 1e6), step = number(value[2], here + "/2", 1e-6, 1e6);
                    if (!from || !to || !step) return;
                    if (!(*from < *to)) return problem(here, "a range goes from a number to a larger one");
                    if ((*to - *from) / *step > 4096) return problem(here + "/2", "at most 4096 ticks: a larger step");
                    into = {*from, *to, *step};
                };
                range("x", result.graph.x);
                range("y", result.graph.y);
                if (body.contains("size")) result.graph.size = pair(body["size"], at + "/size", 1, 1e5).value_or(result.graph.size);
                if (body.contains("grid")) {
                    if (!body["grid"].is_boolean()) problem(at + "/grid", "true or false");
                    else result.graph.grid = body["grid"].get<bool>();
                }
                if (body.contains("functions")) {
                    const auto& functions = body["functions"];
                    if (!functions.is_array()) {
                        problem(at + "/functions", "functions are [{\"y\": \"sin(x)\", \"color\": \"#f5c542\"}, …]");
                    } else {
                        for (std::size_t index = 0; index < functions.size(); ++index) {
                            const std::string here = std::format("{}/functions/{}", at, index);
                            const auto& function = functions[index];
                            if (!function.is_object() || !function.contains("y")) {
                                problem(here, "a function is {\"y\": \"sin(x)\", \"color\": \"#f5c542\"}");
                                continue;
                            }
                            keys(function, here, {"y", "color"});
                            GraphFunction made;
                            if (auto y = text(function["y"], here + "/y")) {
                                made.y = *y;
                                if (!extensions.function_reads)
                                    problem(here + "/y", "a graph is drawn by a host with hanim.math (hanim.studio: `hanim document.check`); here, draw it as paths");
                                else if (const auto why = extensions.function_reads(made.y)) problem(here + "/y", *why);
                            }
                            if (function.contains("color"))
                                if (auto color_of = color(function["color"], here + "/color")) made.color = *color_of;
                            result.graph.functions.push_back(std::move(made));
                        }
                    }
                }
            }
        } else if (kind == "combine" || kind == "line" || kind == "trace") {
            // Found from other things: the words are read by a host that finds them.
            result.kind = kind == "combine" ? ShapeKind::combine : kind == "line" ? ShapeKind::line : ShapeKind::trace;
            if (!extensions.links.shape)
                problem(at, kind == "combine" ? "outlines are combined by a host with geometry (hanim.studio: `hanim document.check`); here, draw the result as a `path`"
                                              : "it is found from other things by a host with geometry (hanim.studio: `hanim document.check`); here, draw it as a `path`");
            else std::ranges::move(extensions.links.shape(kind, body.dump(), at, result), std::back_inserter(problems));
        } else {
            problem(at, std::format("`{}` is not a shape (rect, circle, ellipse, polygon, star, path, text, formula, graph, combine, line, trace, picture)", kind));
        }
        return result;
    }

    // A colour, or colours along a gradient (then the colour is its first).
    void painted(const Json& value, const std::string& where, std::optional<Rgba>& colour, std::optional<GradientSpec>& between) {
        if (!value.is_object()) {
            colour = color(value, where);
            return;
        }
        between = gradient(value, where);
        if (!between->stops.empty()) colour = between->stops.front().second;
    }
    ObjectSpec object(const Json& value, const std::string& where) {
        ObjectSpec result;
        if (!value.is_object()) {
            problem(where, "an object: {\"id\": …, \"shape\": …, \"fill\": …}");
            return result;
        }
        keys(value, where, {"id", "shape", "fill", "stroke", "at", "rotation", "scale", "hidden", "pinned", "glow", "reach", "inside"});
        if (value.contains("id")) {
            result.id = text(value["id"], where + "/id").value_or("");
            if (!result.id.empty() && !std::ranges::all_of(result.id, [](char c) {
                    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
                }))
                problem(where + "/id", "an id is lowercase letters, digits, - and _");
        } else {
            problem(where, "an object has an id");
        }
        if (!value.contains("shape")) problem(where, "an object has a shape");
        else if (value["shape"].is_object() && value["shape"].size() == 1 && value["shape"].contains("text")) result.shape.kind = ShapeKind::path;  // its outlines: `pieces`
        else result.shape = shape(value["shape"], where + "/shape");
        if (value.contains("fill")) painted(value["fill"], where + "/fill", result.fill, result.gradient);
        if (value.contains("stroke")) {
            const auto& stroke = value["stroke"];
            if (!stroke.is_object() || !stroke.contains("color")) {
                problem(where + "/stroke", "a stroke is {\"color\": \"#rrggbb\", \"width\": w}");
            } else {
                keys(stroke, where + "/stroke", {"color", "width"});
                PartStroke made;
                std::optional<Rgba> ink;
                painted(stroke["color"], where + "/stroke/color", ink, result.stroke_gradient);
                if (ink) made.color = *ink;
                if (stroke.contains("width")) made.width = number(stroke["width"], where + "/stroke/width", 0.01, 1e4).value_or(1);
                result.stroke = made;
            }
        }
        if (result.shape.kind == ShapeKind::picture) {
            if (value.contains("fill")) problem(where + "/fill", "a picture is its own colour: fade it (`fade_to`)");
            if (value.contains("glow") || value.contains("reach")) problem(where, "a picture is no lamp: `glow` and `reach` are a shape's");
        } else if (!value.contains("fill") && !value.contains("stroke")) {
            unpainted.insert(where);  // a problem unless another is `inside` it (painted_or_cuts)
        }
        if (value.contains("at")) {
            const Json& at = value["at"];
            result.shape.placed = true;
            if (!at.is_object() && !(at.is_array() && std::ranges::any_of(at, [](const Json& one) { return one.is_object(); }))) {
                result.at = pair(at, where + "/at", -1e5, 1e5).value_or(Vec2{});
            } else if (!extensions.links.at) {
                problem(where + "/at", "a place taken from another is found by a host with geometry (hanim.studio: `hanim document.check`); here, write numbers [x, y]");
            } else {
                result.taken.emplace();
                std::ranges::move(extensions.links.at(at.dump(), where + "/at", *result.taken, result.at), std::back_inserter(problems));
            }
        }
        if (value.contains("rotation")) result.rotation = number(value["rotation"], where + "/rotation", -36000, 36000).value_or(0) * degrees;
        if (value.contains("scale")) result.scale = scale(value["scale"], where + "/scale").value_or(Vec2{1, 1});
        if (value.contains("hidden")) {
            if (!value["hidden"].is_boolean()) problem(where + "/hidden", "true or false");
            else result.hidden = value["hidden"].get<bool>();
        }
        if (value.contains("pinned")) result.pinned = flag(value["pinned"], where + "/pinned");
        if (value.contains("inside")) {
            if (!extensions.links.check) problem(where + "/inside", "what is shown inside another's outline is found by a host with geometry (hanim.studio: `hanim document.check`); here, leave it out");
            else result.inside = text(value["inside"], where + "/inside").value_or("");
        }
        if (result.shape.kind == ShapeKind::line || result.shape.kind == ShapeKind::trace) {
            if (value.contains("reach")) problem(where + "/reach", "a line and a trace glow along their length (`glow`: their own light); `reach` is a lamp's");
        } else if (value.contains("glow") != value.contains("reach")) {
            problem(where, "a lamp says both: `glow`, how strongly its colour lights what is near it, and `reach`, how many pixels away");
        }
        if (value.contains("glow")) result.glow = number(value["glow"], where + "/glow", 0, 1000).value_or(0);
        if (value.contains("reach")) result.reach = number(value["reach"], where + "/reach", 0, 1e5).value_or(0);
        if (result.gradient && (result.shape.kind == ShapeKind::formula || result.shape.kind == ShapeKind::graph)) problem(where + "/fill", "a formula and a graph are filled with a colour");
        if (result.stroke_gradient && (result.shape.kind == ShapeKind::formula || result.shape.kind == ShapeKind::graph)) problem(where + "/stroke/color", "a formula and a graph are stroked with a colour");
        return result;
    }
    bool flag(const Json& value, const std::string& where) {
        if (!value.is_boolean()) problem(where, "true or false");
        return value.is_boolean() && value.get<bool>();
    }
    GradientSpec gradient(const Json& value, const std::string& where) {
        GradientSpec result;
        keys(value, where, {"linear", "radial", "stops"});
        if (value.contains("linear") == value.contains("radial")) {
            problem(where, "a fill between colours: {\"linear\": [[x, y], [x, y]], \"stops\": [\"#ff6600\", \"#ff2266\"]}, or {\"radial\": [x, y, r], …}");
        } else if (value.contains("linear")) {
            const Json& ends = value["linear"];
            if (!ends.is_array() || ends.size() != 2) problem(where + "/linear", "its two ends: [[x, y], [x, y]]");
            else result.from = pair(ends[0], where + "/linear/0", -1e5, 1e5).value_or(Vec2{}), result.to = pair(ends[1], where + "/linear/1", -1e5, 1e5).value_or(Vec2{1, 0});
        } else if (const auto about = triple(value["radial"], where + "/radial", -1e5, 1e5)) {
            result.radial = true, result.from = {about->x, about->y}, result.radius = std::max(about->z, 1e-3);
        }
        const Json stops = value.contains("stops") ? value["stops"] : Json::array();
        if (!stops.is_array() || stops.size() < 2 || stops.size() > 16) {
            problem(where + "/stops", "two colours or more (16 at most): [\"#ff6600\", \"#ff2266\"], or each with its place: [[0, \"#ff6600\"], [1, \"#ff2266\"]]");
            return result;
        }
        for (std::size_t index = 0; index < stops.size(); ++index) {
            const std::string at = std::format("{}/stops/{}", where, index);
            const bool placed = stops[index].is_array() && stops[index].size() == 2;
            const double offset = placed ? number(stops[index][0], at + "/0", 0, 1).value_or(0) : static_cast<double>(index) / static_cast<double>(stops.size() - 1);
            result.stops.emplace_back(offset, color(placed ? stops[index][1] : stops[index], placed ? at + "/1" : at).value_or(Rgba{1, 1, 1, 1}));
        }
        return result;
    }
    // An object as it is made: itself, or a text's outlines — one path, or one object a letter or a word.
    std::vector<ObjectSpec> pieces(const Json& value, const std::string& where) {
        ObjectSpec whole = object(value, where);
        if (!value.is_object() || !value.contains("shape") || !value["shape"].is_object() || !value["shape"].contains("text") || value["shape"].size() != 1) return {std::move(whole)};
        const Json& body = value["shape"]["text"];
        const std::string at = where + "/shape/text";
        TextSpec spec;
        if (body.is_object()) {
            keys(body, at, {"text", "size", "weight", "spacing", "split", "align", "face"});
            if (body.contains("text")) spec.text = text(body["text"], at + "/text").value_or("");
            else problem(at, "a text has its `text`");
            if (body.contains("size")) spec.size = number(body["size"], at + "/size", 1, 4000).value_or(48);
            if (body.contains("weight")) spec.weight = number(body["weight"], at + "/weight", 100, 900).value_or(600);
            if (body.contains("spacing")) spec.spacing = number(body["spacing"], at + "/spacing", -1e3, 1e3).value_or(0);
            const auto one_of = [&](const char* key, std::span<const std::string_view> words) -> std::size_t {
                const std::string said = body[key].is_string() ? body[key].get<std::string>() : std::string();
                const auto found = std::ranges::find(words, std::string_view(said));
                if (found == words.end()) problem(std::format("{}/{}", at, key), std::format("one of {}", words));
                return found == words.end() ? 0 : static_cast<std::size_t>(found - words.begin());
            };
            constexpr std::array<std::string_view, 3> splits{"none", "letters", "words"}, aligns{"centre", "left", "right"};
            if (body.contains("split")) spec.split = static_cast<TextSpec::Split>(one_of("split", splits));
            if (body.contains("align")) spec.align = static_cast<TextSpec::Align>(one_of("align", aligns));
            if (body.contains("face")) spec.face = face_of(body["face"], at + "/face");
        } else {
            spec.text = text(body, at).value_or("");
        }
        if (spec.text.empty()) return {std::move(whole)};
        if (!extensions.text) {
            problem(at, "words are set by a host with fonts (hanim.studio: `hanim document.check`); here, draw them as a path");
            return {std::move(whole)};
        }
        auto set = extensions.text(spec);
        if (!set || set->empty()) {
            problem(at, set ? std::string("the text draws nothing") : set.error());
            return {std::move(whole)};
        }
        const bool placed = whole.shape.placed;
        whole.shape = {};
        whole.shape.kind = ShapeKind::path;
        whole.shape.placed = placed;
        if (spec.split == TextSpec::Split::none) {
            whole.shape.data = std::move(set->front().path);
            return {std::move(whole)};
        }
        std::vector<ObjectSpec> out;
        auto& group = groups[whole.id];
        const double cosine = std::cos(whole.rotation), sine = std::sin(whole.rotation);
        for (std::size_t index = 0; index < set->size(); ++index) {
            ObjectSpec one = whole;
            one.id = std::format("{}.{}", whole.id, index);
            one.shape.data = std::move((*set)[index].path);
            const Vec2 scaled{(*set)[index].at.x * whole.scale.x, (*set)[index].at.y * whole.scale.y};
            const Vec2 offset{scaled.x * cosine - scaled.y * sine, scaled.x * sine + scaled.y * cosine};
            one.at = {whole.at.x + offset.x, whole.at.y + offset.y};
            one.shape.origin = whole.at;  // where the text stands: a combination that begins with it does too
            // One gradient over the text: each piece has its part of it.
            for (std::optional<GradientSpec>* gradient : {&one.gradient, &one.stroke_gradient})
                if (*gradient)
                    for (Vec2* point : {&(*gradient)->from, &(*gradient)->to}) *point = {point->x - (*set)[index].at.x, point->y - (*set)[index].at.y};
            group.emplace_back(one.id, offset);
            out.push_back(std::move(one));
        }
        return out;
    }
    EmitterSpec emitter(const Json& value, const std::string& where, const std::set<std::string>& objects) {
        EmitterSpec result;
        if (!value.is_object()) {
            problem(where, "an emitter: {\"at\": [x, y], \"count\": 60, \"speed\": 400, \"life\": 0.8, …}");
            return result;
        }
        keys(value, where, {"id", "at", "on", "start", "for", "until", "count", "rate", "life", "speed", "direction", "cone", "gravity", "drag", "scatter", "size", "color", "seed", "light", "under", "pinned"});
        Emitter& made = result.emitter;
        made = {.seed = 1, .cone = std::numbers::pi, .speed = 300, .count = 40, .life = 0.8, .gravity = {0, 0, 0}, .size_from = 5, .size_to = 0};
        const auto named = [&](const char* key, std::string& into) {
            if (!value.contains(key)) return;
            into = text(value[key], std::format("{}/{}", where, key)).value_or("");
            if (!into.empty() && (!objects.contains(into) || groups.contains(into))) problem(std::format("{}/{}", where, key), std::format("no object `{}`", into));
        };
        if (value.contains("id")) result.id = text(value["id"], where + "/id").value_or("");
        named("on", result.on), named("under", result.under);
        if (value.contains("at"))
            if (const auto at = pair(value["at"], where + "/at", -1e5, 1e5)) made.at = {at->x, at->y, 0};
        if (value.contains("scatter"))
            if (const auto box = pair(value["scatter"], where + "/scatter", 0, 1e5)) made.scatter = {box->x, box->y, 0};
        if (value.contains("start")) {
            if (value["start"].is_string()) result.marker = value["start"].get<std::string>();
            else made.start = number(value["start"], where + "/start", 0, 3600).value_or(0);
        }
        if (value.contains("until")) result.until = number(value["until"], where + "/until", 0, 3600);
        // A number, or a number and how far it varies.
        const auto spread = [&](const char* key, double low, double high, double& mean, double& varies) {
            if (!value.contains(key)) return;
            const std::string at = std::format("{}/{}", where, key);
            if (value[key].is_array()) {
                if (const auto both = pair(value[key], at, low, high)) mean = both->x, varies = both->y;
            } else if (const auto one = number(value[key], at, low, high)) {
                mean = *one, varies = 0;
            }
        };
        spread("life", 0, 600, made.life, made.life_spread), spread("speed", 0, 1e5, made.speed, made.speed_spread);
        if (value.contains("size")) {
            if (value["size"].is_array()) {
                if (const auto both = pair(value["size"], where + "/size", 0, 1e4)) made.size_from = both->x, made.size_to = both->y;
            } else {
                made.size_from = made.size_to = number(value["size"], where + "/size", 0, 1e4).value_or(5);
            }
        }
        const double way = (value.contains("direction") ? number(value["direction"], where + "/direction", -36000, 36000).value_or(-90) : -90) * degrees;
        made.direction = {std::cos(way), std::sin(way), 0};
        if (value.contains("cone")) made.cone = number(value["cone"], where + "/cone", 0, 180).value_or(180) * degrees;
        if (value.contains("gravity"))
            if (const auto pull = pair(value["gravity"], where + "/gravity", -1e5, 1e5)) made.gravity = {pull->x, pull->y, 0};
        if (value.contains("drag")) made.drag = number(value["drag"], where + "/drag", 0, 100).value_or(0);
        if (value.contains("seed")) made.seed = static_cast<std::uint64_t>(number(value["seed"], where + "/seed", 0, 9e15).value_or(1));
        if (value.contains("rate")) made.rate = number(value["rate"], where + "/rate", 0, 1e5).value_or(0), made.count = 0;
        if (value.contains("for")) made.count = static_cast<std::uint32_t>(std::lround(made.rate * number(value["for"], where + "/for", 0, 3600).value_or(1)));
        if (value.contains("count")) made.count = static_cast<std::uint32_t>(number(value["count"], where + "/count", 0, 100000).value_or(40));
        if (value.contains("color")) {
            const Json& both = value["color"];
            if (both.is_array() && both.size() == 2) {
                made.color_from = color(both[0], where + "/color/0").value_or(made.color_from);
                made.color_to = color(both[1], where + "/color/1").value_or(made.color_to);
            } else if (const auto one = color(both, where + "/color")) {
                made.color_from = made.color_to = *one;
                made.color_to.a = 0;
            }
        }
        if (value.contains("light")) result.light = flag(value["light"], where + "/light");
        if (value.contains("pinned")) result.pinned = flag(value["pinned"], where + "/pinned");
        if (!value.contains("at") && !value.contains("on")) problem(where, "an emitter is somewhere: `at` [x, y], or `on` an object");
        if (const std::size_t alive = most_alive(made); alive > 1'000'000)
            problem(where, std::format("{} grains alive at once (its `rate` times its `life`): an emitter has 1000000 at most", alive));
        return result;
    }
    LookSpec look(const Json& value, const std::string& where) {
        LookSpec result;
        // A look by its name, all of it or what the rest is changed from.
        const auto named_look = [&](const Json& name, const std::string& at) {
            const std::string called = name.is_string() ? name.get<std::string>() : std::string();
            if (called == "night") result = {.bloom_threshold = 0.7, .bloom_radius = 22, .bloom_strength = 0.55, .shutter = Shutter{.angle = 180, .samples = 8}, .vignette = 0.3, .haze = 0.08, .fade = 7};
            else if (called == "clean") result = {.shutter = Shutter{.angle = 180, .samples = 8}};
            else problem(at, "a look by name: `night` (light on black: bloom, haze, a vignette, a shutter) or `clean` (a shutter alone)");
        };
        if (value.is_string()) {
            named_look(value, where);
            return result;
        }
        if (value.is_object() && value.contains("like")) named_look(value["like"], where + "/like");
        if (!value.is_object()) {
            problem(where, "a look: {\"bloom\": {\"threshold\": 0.8, \"radius\": 24, \"strength\": 0.6}, \"shutter\": {\"angle\": 180, \"samples\": 8}, \"exposure\": 1, \"vignette\": 0.2, \"air\": {\"haze\": 0.08, \"fade\": 7}, \"rate\": 60}, or one by name: \"night\", \"clean\"");
            return result;
        }
        keys(value, where, {"like", "bloom", "shutter", "exposure", "vignette", "air", "rate", "grade", "grain"});
        if (value.contains("air")) {
            const Json& air = value["air"];
            if (!air.is_object()) problem(where + "/air", "{\"haze\": 0.08, \"fade\": 7}: how much of a lamp's light the air shows; how far beyond what the camera looks at things are down to a third");
            else {
                keys(air, where + "/air", {"haze", "fade"});
                if (air.contains("haze")) result.haze = number(air["haze"], where + "/air/haze", 0, 10).value_or(0);
                if (air.contains("fade")) result.fade = number(air["fade"], where + "/air/fade", 0, 1e6).value_or(0);
            }
        }
        if (value.contains("bloom")) {
            const Json& bloom = value["bloom"];
            if (!bloom.is_object()) problem(where + "/bloom", "{\"threshold\": 0.8, \"radius\": 24, \"strength\": 0.6}");
            else {
                keys(bloom, where + "/bloom", {"threshold", "radius", "strength"});
                result.bloom_radius = bloom.contains("radius") ? number(bloom["radius"], where + "/bloom/radius", 0, 400).value_or(24) : 24;
                if (bloom.contains("threshold")) result.bloom_threshold = number(bloom["threshold"], where + "/bloom/threshold", 0, 100).value_or(0.8);
                if (bloom.contains("strength")) result.bloom_strength = number(bloom["strength"], where + "/bloom/strength", 0, 10).value_or(0.6);
            }
        }
        if (value.contains("shutter")) {
            const Json& shutter = value["shutter"];
            Shutter made{.angle = 180, .samples = 8};
            if (!shutter.is_object()) problem(where + "/shutter", "{\"angle\": 180}: open for half a frame, looked at as often as what moves needs (or `samples` times)");
            else {
                keys(shutter, where + "/shutter", {"angle", "samples", "softness", "phase"});
                if (shutter.contains("angle")) made.angle = number(shutter["angle"], where + "/shutter/angle", 0, 720).value_or(180);
                if (shutter.contains("samples")) {
                    made.samples = static_cast<std::uint32_t>(number(shutter["samples"], where + "/shutter/samples", 1, 64).value_or(8));
                    result.counted = true;
                }
                if (shutter.contains("softness")) made.softness = number(shutter["softness"], where + "/shutter/softness", 0, 0.5).value_or(0);
                if (shutter.contains("phase")) made.phase = number(shutter["phase"], where + "/shutter/phase", -720, 720).value_or(0);
            }
            result.shutter = made;
        }
        if (value.contains("exposure")) result.exposure = number(value["exposure"], where + "/exposure", 0.01, 100).value_or(1);
        if (value.contains("vignette")) result.vignette = number(value["vignette"], where + "/vignette", 0, 1).value_or(0);
        if (value.contains("rate")) result.rate = number(value["rate"], where + "/rate", 1, 1000).value_or(60);
        if (value.contains("grain")) result.grain = number(value["grain"], where + "/grain", 0, 1).value_or(0);
        if (value.contains("grade")) {
            const Json& grade = value["grade"];
            const std::string at = where + "/grade";
            if (!grade.is_object()) problem(at, "{\"contrast\": 1.1, \"saturation\": 0.9, \"shadows\": \"#9fb4ff\", \"lights\": \"#ffe2c0\"}: a colour the dark leans to, and one the light does");
            else {
                keys(grade, at, {"contrast", "saturation", "shadows", "lights"});
                if (grade.contains("contrast")) result.contrast = number(grade["contrast"], at + "/contrast", 0.1, 4).value_or(1);
                if (grade.contains("saturation")) result.saturation = number(grade["saturation"], at + "/saturation", 0, 4).value_or(1);
                if (grade.contains("shadows")) result.shadows = color(grade["shadows"], at + "/shadows").value_or(result.shadows);
                if (grade.contains("lights")) result.lights = color(grade["lights"], at + "/lights").value_or(result.lights);
            }
        }
        return result;
    }
    // A scale: one factor for both axes, or [x, y].
    std::optional<Vec2> scale(const Json& value, const std::string& where) {
        if (value.is_number()) {
            const auto factor = number(value, where, 1e-4, 1e4);
            return factor ? std::optional<Vec2>(Vec2{*factor, *factor}) : std::nullopt;
        }
        return pair(value, where, 1e-4, 1e4);
    }

    // A step's `duration`, `ease` and `spring`.
    void timed(const Json& value, const std::string& where, StepSpec& result) {
        if (value.contains("duration"))
            if (auto d = number(value["duration"], where + "/duration", 0, 3600)) result.duration = seconds(*d);
        if (value.contains("ease")) {
            if (!value["ease"].is_string()) problem(where + "/ease", "an ease: \"out_cubic\", \"cubic-bezier(.2, 0, 0, 1)\", \"spring(170, 26, 1)\" …");
            else if (!(result.ease = parse_ease(value["ease"].get<std::string>())))
                problem(where + "/ease", std::format("`{}` is not an ease (linear, in_out_cubic, out_back, cubic-bezier(…), steps(…), spring(…) …)",
                                                     value["ease"].get<std::string>()));
        }
        if (value.contains("spring")) {
            const auto& spring = value["spring"];
            if (!spring.is_object()) {
                problem(where + "/spring", "a spring: {\"stiffness\": 170, \"damping\": 26, \"mass\": 1}");
            } else {
                keys(spring, where + "/spring", {"stiffness", "damping", "mass"});
                SpringParams params;
                if (spring.contains("stiffness")) params.stiffness = number(spring["stiffness"], where + "/spring/stiffness", 1, 1e5).value_or(170);
                if (spring.contains("damping")) params.damping = number(spring["damping"], where + "/spring/damping", 0.01, 1e4).value_or(26);
                if (spring.contains("mass")) params.mass = number(spring["mass"], where + "/spring/mass", 0.01, 1e3).value_or(1);
                result.spring = params;
            }
            if (result.duration || result.ease) problem(where + "/spring", "a spring takes as long as it settles: no duration or ease with it");
        }
    }

    // A step of the world's: what it does to a node, a cloud or the camera, read against the world read before it.
    void world_step(const Json& value, const std::string& where, StepSpec& result) {
        const std::string name{step_name(result.kind)};
        const auto timing = [&] { timed(value, where, result); };
        switch (result.kind) {
        case StepKind::place_to:
        case StepKind::turn_to:
        case StepKind::scale3_to:
        case StepKind::color3_to:
        case StepKind::turn_through:
        case StepKind::place_through: {
            const bool through = result.kind == StepKind::turn_through, way = result.kind == StepKind::place_through;
            if (!way)
                keys(value, where, through ? std::initializer_list<std::string_view>{"do", "node", "keys", "duration"}
                                           : std::initializer_list<std::string_view>{"do", "node", "to", "duration", "ease", "spring"});
            if (!value.contains("node")) problem(where, std::format("`{}` names its node", name));
            else if (auto id = text(value["node"], where + "/node")) {
                result.node = *id;
                if (!nodes.contains(*id)) problem(where + "/node", std::format("no node `{}` in the world", *id));
                if (walkers.contains(*id) && result.kind != StepKind::color3_to)
                    problem(where + "/node", std::format("`{}` goes by its character's `goes`: say where there, not with `{}`", *id, name));
            }
            if (way) {
                filmed(value, where, name, result);
                break;
            }
            if (through) {
                if (!value.contains("keys") || !value["keys"].is_array() || value["keys"].size() < 2) {
                    problem(where, "`turn_through` has two keys or more: [[x, y, z, w], {\"axis\": …, \"degrees\": …}, …]");
                } else {
                    for (std::size_t index = 0; index < value["keys"].size(); ++index)
                        if (auto key = rotation(value["keys"][index], std::format("{}/keys/{}", where, index))) result.turns.push_back(*key);
                }
                if (value.contains("duration"))
                    if (auto d = number(value["duration"], where + "/duration", 0, 3600)) result.duration = seconds(*d);
                break;
            }
            if (!value.contains("to")) {
                problem(where, std::format("`{}` says to what", name));
            } else if (result.kind == StepKind::place_to && value["to"].is_object()) {
                filmed(value, where, name, result);
                if (result.moves && !result.moves->keys.empty()) result.point = result.moves->keys.front().at->plus;  // (the studio's course replaces it)
            } else if (result.kind == StepKind::place_to) {
                result.point = triple(value["to"], where + "/to", -1e5, 1e5).value_or(Vec3{});
            } else if (result.kind == StepKind::turn_to) {
                result.turn = rotation(value["to"], where + "/to").value_or(Rotation{});
            } else if (result.kind == StepKind::scale3_to) {
                result.point = scale3(value["to"], where + "/to").value_or(Vec3{1, 1, 1});
            } else {
                result.color = color(value["to"], where + "/to");
            }
            timing();
            break;
        }
        case StepKind::camera_to:
        case StepKind::camera_orbit:
        case StepKind::camera_dolly:
        case StepKind::camera_through:
        case StepKind::camera_hand:
        case StepKind::focus_to:
            filmed(value, where, name, result);
            timing();
            break;
        case StepKind::flow_to:
            keys(value, where, {"do", "node", "form", "swirl", "sweep", "duration", "ease"});
            if (!value.contains("node") || !value.contains("form")) {
                problem(where, "`flow_to` names a cloud's `node` and the `form` its points flow to");
            } else {
                result.node = text(value["node"], where + "/node").value_or("");
                if (!result.node.empty() && !clouds.contains(result.node)) problem(where + "/node", std::format("no cloud `{}` in the world", result.node));
                result.form = form(value["form"], where + "/form");
                if (result.form.kind == FormSpec::Kind::character && !characters.contains(result.form.data)) problem(where + "/form", std::format("no node `{}` with a character in the world", result.form.data));
            }
            if (value.contains("swirl")) result.swirl = number(value["swirl"], where + "/swirl", -100, 100).value_or(0);
            if (value.contains("sweep")) result.sweep = number(value["sweep"], where + "/sweep", 0, 0.95).value_or(0.4);
            timing();
            break;
        case StepKind::burst:
            keys(value, where, {"do", "node", "from", "speed", "gravity", "color", "duration"});
            if (!value.contains("node") || !value.contains("from")) {
                problem(where, "`burst` names a cloud's `node` and where it is thrown out `from`: another node, or [x, y, z]");
            } else {
                result.node = text(value["node"], where + "/node").value_or("");
                if (!result.node.empty() && !clouds.contains(result.node)) problem(where + "/node", std::format("no cloud `{}` in the world", result.node));
                if (value["from"].is_string()) {
                    result.with = value["from"].get<std::string>();
                    if (!nodes.contains(result.with)) problem(where + "/from", std::format("no node `{}` in the world", result.with));
                } else {
                    result.point = triple(value["from"], where + "/from", -1e5, 1e5).value_or(Vec3{});
                }
            }
            if (value.contains("speed")) {
                const auto speed = value["speed"].is_number() ? std::optional<Vec2>(Vec2{number(value["speed"], where + "/speed", 0, 1e4).value_or(2.5), 0}) : pair(value["speed"], where + "/speed", 0, 1e4);
                if (speed) result.speed = speed->x, result.spread = value["speed"].is_number() ? 0.6 * speed->x : speed->y;
            }
            if (value.contains("gravity")) result.gravity = number(value["gravity"], where + "/gravity", -1e4, 1e4).value_or(2);
            if (value.contains("color")) result.color = color(value["color"], where + "/color");
            timing();
            break;
        default: break;
        }
    }

    StepSpec step(const Json& value, const std::string& where, const std::set<std::string>& objects, int depth) {
        StepSpec result;
        result.where = where;
        if (depth > 32) {
            problem(where, "steps nest 32 deep at most");
            return result;
        }
        if (!value.is_object() || !value.contains("do") || !value["do"].is_string()) {
            problem(where, "a step: {\"do\": \"move_to\", \"object\": …} (or sequence, parallel, stagger, wait, loop, marker)");
            return result;
        }
        const std::string name = value["do"].get<std::string>();
        const auto found = std::ranges::find(step_names, std::string_view(name), &std::pair<StepKind, std::string_view>::second);
        if (found == step_names.end()) {
            std::string all;
            for (const auto& [kind, text] : step_names) all += std::format("{}{}", all.empty() ? "" : ", ", text);
            problem(where + "/do", std::format("`{}` is not a step ({})", name, all));
            return result;
        }
        result.kind = found->first;
        // Steps of steps are read here, in few words: the frames of this function are what a deep document takes of the stack.
        switch (result.kind) {
        case StepKind::sequence:
        case StepKind::parallel:
        case StepKind::stagger: several(value, where, objects, depth, name, result); return result;
        case StepKind::loop: again(value, where, objects, depth, result); return result;
        default: single(value, where, objects, depth, name, result); return result;
        }
    }

    // The steps in `items`, one after another or at once.
    void several(const Json& value, const std::string& where, const std::set<std::string>& objects, int depth, const std::string& name, StepSpec& result) {
        const bool stagger = result.kind == StepKind::stagger;
        if (stagger) keys(value, where, {"do", "items", "step"});
        else keys(value, where, {"do", "items"});
        if (stagger && value.contains("step")) result.step = seconds(number(value["step"], where + "/step", 0, 60).value_or(0.1));
        if (!value.contains("items") || !value["items"].is_array() || value["items"].empty()) return problem(where, std::format("`{}` has its steps in `items`: [ … ]", name));
        std::size_t index = 0;
        for (const Json& item : value["items"]) result.items.push_back(step(item, inside(where, index++), objects, depth + 1));
    }
    static std::string inside(const std::string& where, std::size_t index) { return std::format("{}/items/{}", where, index); }

    // One step, over and over.
    void again(const Json& value, const std::string& where, const std::set<std::string>& objects, int depth, StepSpec& result) {
        keys(value, where, {"do", "item", "count", "alternate"});
        if (value.contains("count")) result.count = number(value["count"], where + "/count", 1, 1e6).value_or(1);
        if (value.contains("alternate")) {
            if (!value["alternate"].is_boolean()) problem(where + "/alternate", "true or false");
            else result.alternate = value["alternate"].get<bool>();
        }
        if (!value.contains("item")) return problem(where, "a loop repeats one step, its `item`");
        result.items.push_back(step(value["item"], where + "/item", objects, depth + 1));
    }

    // A step that is one thing done.
    void single(const Json& value, const std::string& where, const std::set<std::string>& objects, int depth, const std::string& name, StepSpec& result) {
        // A text split into letters or words: the step each takes, one after another.
        if (const auto group = value.contains("object") && value["object"].is_string() ? groups.find(value["object"].get<std::string>()) : groups.end(); group != groups.end()) {
            if (result.kind == StepKind::morph || result.kind == StepKind::swap) {
                problem(where, std::format("`{}` is of one shape: a text that is not split", name));
                return;
            }
            Json one = value;
            result.kind = StepKind::stagger;
            result.step = seconds(one.contains("each") ? number(one["each"], where + "/each", 0, 10).value_or(0.04) : 0.04);
            one.erase("each");
            const std::size_t said = problems.size();
            for (const auto& [id, offset] : group->second) {
                one["object"] = id;
                StepSpec made = step(one, where, objects, depth + 1);
                if (made.kind == StepKind::move_to || made.kind == StepKind::arc_to) made.vector = {made.vector.x + offset.x, made.vector.y + offset.y};
                made.where.clear();  // the text's step is the document's
                result.items.push_back(std::move(made));
                if (problems.size() > said) break;  // the same of every letter
            }
            return;
        }
        if (value.contains("each")) problem(where + "/each", "`each` is how long after one another a text's letters take a step: its shape says `split`: \"letters\" or \"words\"");
        const auto object_of = [&](std::string_view key) {
            if (!value.contains(key)) {
                problem(where, std::format("`{}` names its {}", name, key));
                return std::string();
            }
            auto id = text(value[key], std::format("{}/{}", where, key)).value_or("");
            if (!id.empty() && !objects.contains(id)) problem(std::format("{}/{}", where, key), std::format("no object `{}`", id));
            else if (groups.contains(id)) problem(std::format("{}/{}", where, key), std::format("`{}` is a text split into letters: many objects", id));
            return id;
        };
        const auto timing = [&] { timed(value, where, result); };
        switch (result.kind) {
        case StepKind::sequence:
        case StepKind::parallel:
        case StepKind::stagger:
        case StepKind::loop: break;  // steps of steps
        case StepKind::wait:
            keys(value, where, {"do", "duration"});
            if (!value.contains("duration")) problem(where, "a wait has a duration");
            timing();
            break;
        case StepKind::marker:
            keys(value, where, {"do", "name"});
            if (!value.contains("name")) problem(where, "a marker has a name");
            else result.name = text(value["name"], where + "/name").value_or("");
            break;
        case StepKind::move_to:
        case StepKind::move_by:
            keys(value, where, {"do", "object", "to", "by", "duration", "ease", "spring"});
            result.object = object_of("object");
            if (const char* key = result.kind == StepKind::move_to ? "to" : "by"; value.contains(key))
                result.vector = pair(value[key], std::format("{}/{}", where, key), -1e5, 1e5).value_or(Vec2{});
            else
                problem(where, std::format("`{}` says {} [x, y]", name, result.kind == StepKind::move_to ? "to" : "by"));
            timing();
            break;
        case StepKind::rotate_to:
        case StepKind::rotate_by:
            keys(value, where, {"do", "object", "degrees", "duration", "ease", "spring"});
            result.object = object_of("object");
            if (!value.contains("degrees")) problem(where, std::format("`{}` says its degrees", name));
            else result.number = number(value["degrees"], where + "/degrees", -36000, 36000).value_or(0) * degrees;
            timing();
            break;
        case StepKind::scale_to:
        case StepKind::scale_by:
            keys(value, where, {"do", "object", "to", "by", "duration", "ease", "spring"});
            result.object = object_of("object");
            if (const char* key = result.kind == StepKind::scale_to ? "to" : "by"; value.contains(key))
                result.vector = scale(value[key], std::format("{}/{}", where, key)).value_or(Vec2{1, 1});
            else
                problem(where, std::format("`{}` says {} (a factor, or [x, y])", name, result.kind == StepKind::scale_to ? "to" : "by"));
            timing();
            break;
        case StepKind::fill_to:
            keys(value, where, {"do", "object", "color", "duration", "ease", "spring"});
            result.object = object_of("object");
            if (!value.contains("color")) problem(where, "`fill_to` says its color");
            else result.color = color(value["color"], where + "/color");
            timing();
            break;
        case StepKind::fade_to:
            keys(value, where, {"do", "object", "opacity", "duration", "ease", "spring"});
            result.object = object_of("object");
            if (!value.contains("opacity")) problem(where, "`fade_to` says its opacity (0 … 1)");
            else result.number = number(value["opacity"], where + "/opacity", 0, 1).value_or(1);
            timing();
            break;
        case StepKind::morph:
            keys(value, where, {"do", "object", "into", "duration", "ease", "spring"});
            result.object = object_of("object");
            result.into = object_of("into");
            if (!result.object.empty() && result.object == result.into) problem(where + "/into", "an object morphs into another");
            timing();
            break;
        case StepKind::drop:
            keys(value, where, {"do", "object", "by", "duration", "bounces", "restitution", "squash", "stretch"});
            result.object = object_of("object");
            if (!value.contains("by")) problem(where, "`drop` says by [x, y]: how far it falls");
            else result.vector = pair(value["by"], where + "/by", -1e5, 1e5).value_or(Vec2{});
            if (value.contains("duration")) result.drop.duration = seconds(number(value["duration"], where + "/duration", 0.05, 600).value_or(1));
            if (value.contains("bounces")) result.drop.bounces = static_cast<int>(number(value["bounces"], where + "/bounces", 0, 12).value_or(2));
            if (value.contains("restitution")) result.drop.restitution = number(value["restitution"], where + "/restitution", 0, 0.95).value_or(0.45);
            if (value.contains("squash")) result.drop.squash = number(value["squash"], where + "/squash", 0, 0.9).value_or(0.2);
            if (value.contains("stretch")) result.drop.stretch = number(value["stretch"], where + "/stretch", 0, 0.9).value_or(0.08);
            break;
        case StepKind::pulse:
            keys(value, where, {"do", "object", "scale", "duration", "ease"});
            result.object = object_of("object");
            result.vector = value.contains("scale") ? scale(value["scale"], where + "/scale").value_or(Vec2{1.08, 1.08}) : Vec2{1.08, 1.08};
            timing();
            break;
        case StepKind::shake:
            keys(value, where, {"do", "object", "amplitude", "duration", "ease"});
            result.object = object_of("object");
            result.vector = value.contains("amplitude") ? pair(value["amplitude"], where + "/amplitude", -1e4, 1e4).value_or(Vec2{8, 0}) : Vec2{8, 0};
            timing();
            break;
        case StepKind::wobble:
            keys(value, where, {"do", "object", "degrees", "duration", "ease"});
            result.object = object_of("object");
            result.number = (value.contains("degrees") ? number(value["degrees"], where + "/degrees", -360, 360).value_or(7) : 7) * degrees;
            timing();
            break;
        case StepKind::arc_to:
            keys(value, where, {"do", "object", "to", "bend", "duration", "ease"});
            result.object = object_of("object");
            if (!value.contains("to")) problem(where, "`arc_to` says to [x, y]");
            else result.vector = pair(value["to"], where + "/to", -1e5, 1e5).value_or(Vec2{});
            result.number = value.contains("bend") ? number(value["bend"], where + "/bend", -2, 2).value_or(.3) : .3;
            timing();
            break;
        case StepKind::swap:
            keys(value, where, {"do", "object", "with", "by", "bend", "duration", "ease"});
            result.object = object_of("object");
            result.with = object_of("with");
            if (!result.with.empty() && result.with == result.object) problem(where + "/with", "an object swaps with another");
            if (!value.contains("by")) problem(where, "`swap` says by [x, y]: from the object to the other");
            else result.vector = pair(value["by"], where + "/by", -1e5, 1e5).value_or(Vec2{});
            result.number = value.contains("bend") ? number(value["bend"], where + "/bend", -2, 2).value_or(.4) : .4;
            timing();
            break;
        case StepKind::place_to:
        case StepKind::turn_to:
        case StepKind::scale3_to:
        case StepKind::color3_to:
        case StepKind::turn_through:
        case StepKind::place_through:
        case StepKind::camera_to:
        case StepKind::camera_orbit:
        case StepKind::camera_dolly:
        case StepKind::camera_through:
        case StepKind::camera_hand:
        case StepKind::focus_to:
        case StepKind::flow_to:
        case StepKind::burst:
            if (auto* world = worlds()) world->step(value.dump(), where, result, problems);
            else problem(where, std::format("`{}` is a step of a world: a host's with a 3D scene (hanim.studio)", name));
            break;
        case StepKind::view_to:
            keys(value, where, {"do", "at", "zoom", "degrees", "duration", "ease"});
            if (!value.contains("at")) problem(where, "`view_to` says what it looks at: `at` [x, y], and its `zoom`");
            else result.vector = pair(value["at"], where + "/at", -1e5, 1e5).value_or(Vec2{});
            result.radius = value.contains("zoom") ? number(value["zoom"], where + "/zoom", 1e-3, 1e3).value_or(1) : 1;
            if (value.contains("degrees")) result.number = number(value["degrees"], where + "/degrees", -36000, 36000).value_or(0) * degrees;
            timing();
            break;
        case StepKind::rewind:
            keys(value, where, {"do", "to", "duration", "ease"});
            if (!value.contains("to")) problem(where, "`rewind` says how far back time goes: `to` a marker, or a moment in seconds");
            else if (value["to"].is_string()) result.name = value["to"].get<std::string>();
            else result.from = number(value["to"], where + "/to", 0, 3600).value_or(0);
            timing();
            break;
        case StepKind::reorder:
            keys(value, where, {"do", "objects", "by", "step", "duration", "ease"});
            if (!value.contains("objects") || !value["objects"].is_array() || value["objects"].empty() || !value.contains("by") || !value["by"].is_array() ||
                value["by"].size() != value["objects"].size()) {
                problem(where, "`reorder` has `objects` and as many offsets `by`: [[dx, dy], …]");
            } else {
                for (std::size_t index = 0; index < value["objects"].size(); ++index) {
                    auto id = text(value["objects"][index], std::format("{}/objects/{}", where, index)).value_or("");
                    if (!id.empty() && !objects.contains(id)) problem(std::format("{}/objects/{}", where, index), std::format("no object `{}`", id));
                    result.objects.push_back(id);
                    result.offsets.push_back(pair(value["by"][index], std::format("{}/by/{}", where, index), -1e5, 1e5).value_or(Vec2{}));
                }
            }
            if (value.contains("step")) result.step = seconds(number(value["step"], where + "/step", 0, 60).value_or(.05));
            else result.step = seconds(.05);
            timing();
            break;
        default: {
            // A recipe of hanim's library: its object, its one parameter, its timing (and a loop's period and count).
            const anim::RecipeInfo* recipe = anim::find_recipe(step_name(result.kind));
            if (!recipe) break;
            const bool looping = recipe->period > 0;
            std::vector<std::string_view> allowed{"do", "object", "duration", "ease"};
            if (!recipe->param_name.empty()) allowed.push_back(recipe->param_name);
            if (looping) allowed.insert(allowed.end(), {"period", "count"});
            for (auto item = value.begin(); item != value.end(); ++item)
                if (std::ranges::find(allowed, std::string_view(item.key())) == allowed.end()) {
                    std::string names;
                    for (const auto field : allowed) names += std::format("{}{}", names.empty() ? "" : ", ", field);
                    problem(where + "/" + item.key(), std::format("`{}` is not a field of `{}` (fields: {})", item.key(), name, names));
                }
            result.object = object_of("object");
            const std::string param(recipe->param_name);
            const std::string at = std::format("{}/{}", where, param);
            const bool given = !param.empty() && value.contains(param);
            switch (recipe->param) {
            case anim::RecipeParam::none: break;
            case anim::RecipeParam::number: result.number = given ? number(value[param], at, -1e5, 1e5).value_or(recipe->number) : recipe->number; break;
            // Written in degrees; the library's default (and the step) in radians.
            case anim::RecipeParam::angle: result.number = given ? number(value[param], at, -36000, 36000).value_or(0) * degrees : recipe->number; break;
            case anim::RecipeParam::times: result.number = given ? number(value[param], at, 1, 100).value_or(recipe->number) : recipe->number; break;
            case anim::RecipeParam::pair: result.vector = given ? pair(value[param], at, -1e5, 1e5).value_or(recipe->vector) : recipe->vector; break;
            }
            if (looping) {
                result.period = seconds(value.contains("period") ? number(value["period"], where + "/period", 0.01, 600).value_or(recipe->period) : recipe->period);
                result.count = value.contains("count") ? number(value["count"], where + "/count", 1, 1e6).value_or(1) : 1;
            }
            timing();
            if (result.spring) problem(where + "/spring", "a recipe takes a duration and an ease, not a spring");
            break;
        }
        }
    }
};

}  // namespace

std::string_view step_name(StepKind kind) noexcept {
    for (const auto& [each, name] : step_names)
        if (each == kind) return name;
    return "?";
}

std::string to_text(const Problems& problems) {
    std::string out;
    for (const auto& [where, text] : problems) out += std::format("{}{}: {}", out.empty() ? "" : "\n", where.empty() ? "/" : where, text);
    return out;
}

WorldReader world_reader(const Extensions& host) {
    const auto reader = std::make_shared<Reader>(Reader{host});
    const auto hand_over = [](Reader& from, Problems& problems) {
        std::ranges::move(from.problems, std::back_inserter(problems));
        from.problems.clear();
    };
    return {.world =
                [reader, hand_over](std::string_view json, const std::string& where, Problems& problems) {
                    auto out = reader->world(Json::parse(json, nullptr, false), where);
                    hand_over(*reader, problems);
                    return out;
                },
            .step =
                [reader, hand_over](std::string_view json, const std::string& where, StepSpec& step, Problems& problems) {
                    reader->world_step(Json::parse(json, nullptr, false), where, step);
                    hand_over(*reader, problems);
                }};
}

std::expected<Document, Problems> read(std::string_view text, const Extensions& extensions) { return read_at(text, extensions, 0); }

namespace {
// An object has a fill, a stroke or both — but one that others are drawn `inside` may have neither: it is their outline
// and draws nothing. A formula's ink is its fill.
void painted_or_cuts(Reader& reader, const std::vector<ObjectSpec>& objects) {
    std::set<std::size_t> told;
    for (const ObjectSpec& object : objects) {
        const std::string where = std::format("/objects/{}", object.shape.written);
        const bool unpainted = reader.unpainted.contains(where);
        const std::string_view name = std::string_view(object.id).substr(0, object.id.find('.'));
        const bool cuts = !object.id.empty() && std::ranges::any_of(objects, [&](const ObjectSpec& other) { return other.inside == object.id || other.inside == name; });
        const bool inkless = object.shape.kind == ShapeKind::formula && !object.fill && !(unpainted && cuts);
        if (!(unpainted && !cuts) && !inkless) continue;
        if (!told.insert(object.shape.written).second) continue;
        if (unpainted && !cuts) reader.problem(where, "an object has a fill, a stroke or both (one that others are `inside` may have neither)");
        if (inkless) reader.problem(where, "a formula has a fill: its ink");
    }
}

std::expected<Document, Problems> read_at(std::string_view text, const Extensions& extensions, int nesting) {
    Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded()) {
        // Where the syntax breaks is mlibs.json's to say.
        const auto parsed = mlibs::json::Document::parse(text, {});
        const std::string where = parsed ? std::string() : std::format("line {}, column {}", parsed.error().line, parsed.error().column);
        return std::unexpected(Problems{{where, "the JSON breaks here"}});
    }
    Reader reader{extensions};
    reader.nesting = nesting;
    // What `animation({…})` of "hanim" gives: the document under its kind's name, by its format.
    if (root.is_object() && root.contains("$format")) {
        if (!root["$format"].is_string() || root["$format"].get<std::string>() != "animation@1" || !root.contains("animation"))
            return std::unexpected(Problems{{"/$format", "an animation's snapshot is {\"$format\": \"animation@1\", \"animation\": {…}}"}});
        Json inner = std::move(root["animation"]);
        root = std::move(inner);
        if (root.is_object() && !root.contains("version")) root["version"] = 1;
    } else if (root.is_object() && root.contains("kind") && root.contains("value")) {
        // `animation({…})` held by another module's data, as a picture's `animation` holds it.
        if (root["kind"] != "animation" || !root.contains("format") || root["format"] != "animation@1")
            return std::unexpected(Problems{{"/kind", "an animation's content is what `animation({…})` of \"hanim\" gives"}});
        Json inner = std::move(root["value"]);
        root = std::move(inner);
        if (root.is_object() && !root.contains("version")) root["version"] = 1;
    }
    Document document;
    if (!root.is_object()) return std::unexpected(Problems{{"", "a document is an object: {\"version\": 1, \"objects\": […], \"program\": {…}}"}});
    reader.keys(root, "", {"$schema", "version", "size", "background", "objects", "emitters", "look", "world", "program"});
    if (!root.contains("version") || !root["version"].is_number_integer() || root["version"].get<int>() != 1)
        reader.problem("/version", "this reads version 1");
    if (root.contains("size")) {
        const auto size = reader.pair(root["size"], "/size", 1, 4096);
        if (size) document.width = size->x, document.height = size->y;
    }
    if (root.contains("background")) {
        const Json& behind = root["background"];
        if (behind.is_array() && behind.size() == 2) {
            document.background = reader.color(behind[0], "/background/0").value_or(document.background);
            document.edges = reader.color(behind[1], "/background/1");
        } else if (auto c = reader.color(behind, "/background")) {
            document.background = *c;
        }
    }
    if (root.contains("world")) {
        if (auto* worlds = reader.worlds()) document.world = worlds->world(root["world"].dump(), "/world", reader.problems);
        else reader.problem("/world", "a world is drawn by a host with a 3D scene (hanim.studio: `hanim document.render`); here, the plane's objects alone");
    }
    std::set<std::string> ids;
    // With a world, objects of the plane are optional (an empty list).
    if (!root.contains("objects") || !root["objects"].is_array() || (root["objects"].empty() && !root.contains("world"))) {
        reader.problem("/objects", "a document has its objects: [ {\"id\": …, \"shape\": …}, … ]");
    } else if (root["objects"].size() > 256) {
        reader.problem("/objects", "256 objects at most");
    } else {
        for (std::size_t index = 0; index < root["objects"].size(); ++index) {
            for (ObjectSpec& object : reader.pieces(root["objects"][index], std::format("/objects/{}", index))) {
                object.shape.written = index;
                if (!object.id.empty() && !ids.insert(object.id).second) reader.problem(std::format("/objects/{}/id", index), std::format("`{}` twice", object.id));
                document.objects.push_back(std::move(object));
            }
        }
        for (const auto& [id, letters] : reader.groups)
            if (!ids.insert(id).second) reader.problem("/objects", std::format("`{}` twice", id));
        painted_or_cuts(reader, document.objects);
        if (document.objects.size() > 1024) reader.problem("/objects", std::format("{} objects, the letters of its texts among them: 1024 at most", document.objects.size()));
    }
    if (root.contains("emitters")) {
        if (!root["emitters"].is_array() || root["emitters"].size() > 64) reader.problem("/emitters", "a list of emitters, 64 at most");
        else
            for (std::size_t index = 0; index < root["emitters"].size(); ++index)
                document.emitters.push_back(reader.emitter(root["emitters"][index], std::format("/emitters/{}", index), ids));
    }
    if (root.contains("look")) document.look = reader.look(root["look"], "/look");
    if (!root.contains("program")) reader.problem("/program", "a document has its program: one step");
    else document.program = reader.step(root["program"], "/program", ids, 0);
    if (const std::size_t count = pictures_of(document); count > 0) {
        if (nesting == 0 && count > most_pictures) reader.problem("/objects", std::format("{} pictures, those in their animations among them: {} at most", count, most_pictures));
        std::set<std::string_view> shown;
        for (const ObjectSpec& object : document.objects)
            if (object.shape.kind == ShapeKind::picture) shown.insert(object.id);
        const auto steps = [&](this const auto& self, const StepSpec& step) -> void {
            if ((step.kind == StepKind::fill_to && shown.contains(step.object)) || (step.kind == StepKind::morph && (shown.contains(step.object) || shown.contains(step.into))))
                reader.problem(step.where, "a picture is not filled or morphed: fade, move, turn and scale it");
            for (const StepSpec& item : step.items) self(item);
        };
        steps(document.program);
    }
    const auto found_from_others = [](const ObjectSpec& object) {
        return object.taken || object.shape.kind == ShapeKind::combine || object.shape.kind == ShapeKind::line || object.shape.kind == ShapeKind::trace;
    };
    const bool linked = std::ranges::any_of(document.objects, found_from_others);
    if (extensions.links.check && (linked || std::ranges::any_of(document.objects, [](const ObjectSpec& object) { return !object.inside.empty(); }))) {
        std::ranges::move(extensions.links.check(document), std::back_inserter(reader.problems));
        if (linked) document.linking = extensions.links.make;
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return document;
}
}  // namespace

double picture_moment(const PictureSpec& picture, double time, double duration) noexcept {
    const double moment = picture.start + picture.speed * time;
    if (!std::isfinite(duration)) return std::max(moment, 0.0);
    if (duration <= 0) return 0;
    if (!picture.loop) return std::clamp(moment, 0.0, duration);
    const double within = std::fmod(moment, duration);
    return within < 0 ? within + duration : within;
}

std::expected<std::vector<Variant>, Problems> vary(std::string_view text, std::string_view where, std::span<const std::string> values,
                                                   const Extensions& extensions) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded()) return std::unexpected(read(text, extensions).error_or(Problems{{"", "the JSON breaks"}}));
    // A JSON pointer, checked before nlohmann reads it (it would throw): "/a/0/b", `~0` and `~1` the only escapes.
    bool well_formed = where.starts_with('/');
    for (std::size_t index = 0; well_formed && index < where.size(); ++index)
        if (where[index] == '~') well_formed = index + 1 < where.size() && (where[index + 1] == '0' || where[index + 1] == '1');
    if (!well_formed) return std::unexpected(Problems{{std::string(where), "a JSON pointer to the value to vary: /program/items/0/duration"}});
    const Json::json_pointer pointer{std::string(where)};
    const Json::json_pointer parent = pointer.parent_pointer();
    // The value itself, or a key its object does not have yet (an ease, a duration left to its default).
    if (!root.contains(pointer) && !(root.contains(parent) && root[parent].is_object()))
        return std::unexpected(Problems{{std::string(where), "nothing there to vary, and no object to add it to"}});
    std::vector<Variant> variants;
    variants.push_back({.value = {}, .text = std::string(text), .document = read(text, extensions)});
    for (const std::string& value : values) {
        const Json parsed = Json::parse(value, nullptr, false);
        if (parsed.is_discarded()) return std::unexpected(Problems{{std::string(where), std::format("`{}` is not a JSON value (a string is quoted)", value)}});
        Json changed = root;
        changed[pointer] = parsed;
        std::string changed_text = changed.dump(2) + "\n";
        auto document = read(changed_text, extensions);
        variants.push_back({.value = parsed.dump(), .text = std::move(changed_text), .document = std::move(document)});
    }
    return variants;
}

}  // namespace hanim::document
