// Reading a document: the JSON's syntax (where it breaks, by line and
// column), then every field checked against what it may be — every problem,
// each at its JSON pointer, before anything is built.
module hanim.studio;

import std;
import nlohmann.json;
import mlibs.text.math;
import hanim.math;

namespace hanim::studio {

namespace {

using Json = nlohmann::json;

// A SAX reader that only notes where the syntax breaks.
struct SyntaxProbe {
    std::optional<std::size_t> at;
    bool null() { return true; }
    bool boolean(bool) { return true; }
    bool number_integer(Json::number_integer_t) { return true; }
    bool number_unsigned(Json::number_unsigned_t) { return true; }
    bool number_float(Json::number_float_t, const std::string&) { return true; }
    bool string(std::string&) { return true; }
    bool binary(Json::binary_t&) { return true; }
    bool start_object(std::size_t) { return true; }
    bool key(std::string&) { return true; }
    bool end_object() { return true; }
    bool start_array(std::size_t) { return true; }
    bool end_array() { return true; }
    template <class Exception>
    bool parse_error(std::size_t position, const std::string&, const Exception&) {
        at = position;
        return false;
    }
};

std::string line_and_column(std::string_view text, std::size_t offset) {
    std::size_t line = 1, column = 1;
    for (std::size_t index = 0; index < std::min(offset, text.size()); ++index) {
        if (text[index] == '\n') {
            ++line;
            column = 1;
        } else {
            ++column;
        }
    }
    return std::format("line {}, column {}", line, column);
}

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
    std::pair{StepKind::reorder, std::string_view("reorder")},
    std::pair{StepKind::place_to, std::string_view("place_to")}, std::pair{StepKind::turn_to, std::string_view("turn_to")},
    std::pair{StepKind::turn_through, std::string_view("turn_through")}, std::pair{StepKind::scale3_to, std::string_view("scale3_to")},
    std::pair{StepKind::color3_to, std::string_view("color3_to")}, std::pair{StepKind::camera_orbit, std::string_view("camera_orbit")},
    std::pair{StepKind::camera_dolly, std::string_view("camera_dolly")}, std::pair{StepKind::camera_look, std::string_view("camera_look")},
};

// The recipes' one parameter each, their defaults and loops' courses: hanim's
// library by name (anim::recipes()); a document writes an angle in degrees.
constexpr double degrees = std::numbers::pi / 180;

// The document's checker: each read notes what is wrong where it is.
class Reader {
public:
    Problems problems;
    std::set<std::string> nodes;  // the world's node ids, for its steps

    void problem(std::string where, std::string text) { problems.push_back({std::move(where), std::move(text)}); }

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

    MeshSpec mesh(const Json& value, const std::string& where) {
        MeshSpec result;
        if (!value.is_object() || value.size() != 1) {
            problem(where, "one mesh: {\"box\": [w, h, d]}, {\"sphere\": r}, {\"cylinder\": {\"radius\", \"height\"}}, {\"surface\": {\"y\": …}}, {\"axes\": length} or {\"gltf\": \"file.glb\"}");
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
                problem(at, "a surface is {\"y\": \"0.3*sin(2x)*cos(2y)\", \"x\": [from, to], \"z\": [from, to], \"cells\": 32} (y of x and z; z reads as y)");
            } else {
                keys(body, at, {"y", "x", "z", "cells"});
                if (auto y = text(body["y"], at + "/y")) {
                    result.data = *y;
                    if (const auto read = hanim::math::function2_of(result.data); !read) problem(at + "/y", read.error().where);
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
        } else {
            problem(at, std::format("`{}` is not a mesh (box, sphere, cylinder, surface, axes, gltf)", kind));
        }
        return result;
    }

    std::optional<WorldSpec> world(const Json& value, const std::string& where) {
        if (!value.is_object()) {
            problem(where, "a world is {\"camera\": {…}, \"light\": [x, y, z], \"nodes\": [ … ]}");
            return std::nullopt;
        }
        keys(value, where, {"camera", "light", "nodes"});
        WorldSpec result;
        if (value.contains("camera")) {
            const auto& camera = value["camera"];
            const std::string at = where + "/camera";
            if (!camera.is_object()) {
                problem(at, "a camera is {\"at\": [x, y, z], \"look\": [x, y, z], \"fov\": degrees}");
            } else {
                keys(camera, at, {"at", "look", "fov"});
                if (camera.contains("at")) result.camera = triple(camera["at"], at + "/at", -1e5, 1e5).value_or(result.camera);
                if (camera.contains("look")) result.look = triple(camera["look"], at + "/look", -1e5, 1e5).value_or(result.look);
                if (camera.contains("fov")) result.field_of_view = number(camera["fov"], at + "/fov", 1, 170).value_or(45) * degrees;
            }
        }
        if (value.contains("light")) result.light = triple(value["light"], where + "/light", -1e5, 1e5).value_or(result.light);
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
            keys(node, at, {"id", "mesh", "color", "roughness", "metallic", "at", "rotation", "scale"});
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
            if (node.contains("color")) made.color = color(node["color"], at + "/color").value_or(made.color);
            if (node.contains("roughness")) made.roughness = number(node["roughness"], at + "/roughness", 0, 1).value_or(0.6);
            if (node.contains("metallic")) made.metallic = number(node["metallic"], at + "/metallic", 0, 1).value_or(0);
            if (node.contains("at")) made.at = triple(node["at"], at + "/at", -1e5, 1e5).value_or(Vec3{});
            if (node.contains("rotation")) made.rotation = rotation(node["rotation"], at + "/rotation").value_or(Rotation{});
            if (node.contains("scale")) made.scale = scale3(node["scale"], at + "/scale").value_or(Vec3{1, 1, 1});
            result.nodes.push_back(std::move(made));
        }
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

    ShapeSpec shape(const Json& value, const std::string& where) {
        ShapeSpec result;
        if (!value.is_object() || value.size() != 1) {
            problem(where, "one shape: {\"rect\": [w, h]}, {\"circle\": r}, {\"ellipse\": [rx, ry]}, {\"polygon\": [[x, y], …]}, {\"star\": {…}}, {\"path\": \"M…\"}, {\"formula\": {…}} or {\"graph\": {…}}");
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
        } else if (kind == "formula") {
            result.kind = ShapeKind::formula;
            if (!body.is_object()) {
                problem(at, "a formula is {\"latex\": \"x^2\", \"size\": 48}");
            } else {
                keys(body, at, {"latex", "size"});
                if (auto latex = body.contains("latex") ? text(body["latex"], at + "/latex") : std::optional<std::string>()) {
                    result.data = *latex;
                    if (const auto read = mlibs::text::math::parse(result.data); !read)
                        problem(at + "/latex", std::format("at byte {}: {} ({})", read.error().at, read.error().what, read.error().way));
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
                                if (const auto read = hanim::math::function_of(made.y); !read) problem(here + "/y", read.error().where);
                            }
                            if (function.contains("color"))
                                if (auto color_of = color(function["color"], here + "/color")) made.color = *color_of;
                            result.graph.functions.push_back(std::move(made));
                        }
                    }
                }
            }
        } else {
            problem(at, std::format("`{}` is not a shape (rect, circle, ellipse, polygon, star, path, formula, graph)", kind));
        }
        return result;
    }

    ObjectSpec object(const Json& value, const std::string& where) {
        ObjectSpec result;
        if (!value.is_object()) {
            problem(where, "an object: {\"id\": …, \"shape\": …, \"fill\": …}");
            return result;
        }
        keys(value, where, {"id", "shape", "fill", "stroke", "at", "rotation", "scale", "hidden"});
        if (value.contains("id")) {
            result.id = text(value["id"], where + "/id").value_or("");
            if (!result.id.empty() && !std::ranges::all_of(result.id, [](char c) {
                    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
                }))
                problem(where + "/id", "an id is lowercase letters, digits, - and _");
        } else {
            problem(where, "an object has an id");
        }
        if (value.contains("shape")) result.shape = shape(value["shape"], where + "/shape");
        else problem(where, "an object has a shape");
        if (value.contains("fill")) result.fill = color(value["fill"], where + "/fill");
        if (value.contains("stroke")) {
            const auto& stroke = value["stroke"];
            if (!stroke.is_object() || !stroke.contains("color")) {
                problem(where + "/stroke", "a stroke is {\"color\": \"#rrggbb\", \"width\": w}");
            } else {
                keys(stroke, where + "/stroke", {"color", "width"});
                PartStroke made;
                if (auto c = color(stroke["color"], where + "/stroke/color")) made.color = *c;
                if (stroke.contains("width")) made.width = number(stroke["width"], where + "/stroke/width", 0.01, 1e4).value_or(1);
                result.stroke = made;
            }
        }
        if (!result.fill && !result.stroke) problem(where, "an object has a fill, a stroke or both");
        if (result.shape.kind == ShapeKind::formula && !result.fill) problem(where, "a formula has a fill: its ink");
        if (value.contains("at")) result.at = pair(value["at"], where + "/at", -1e5, 1e5).value_or(Vec2{});
        if (value.contains("rotation")) result.rotation = number(value["rotation"], where + "/rotation", -36000, 36000).value_or(0) * degrees;
        if (value.contains("scale")) result.scale = scale(value["scale"], where + "/scale").value_or(Vec2{1, 1});
        if (value.contains("hidden")) {
            if (!value["hidden"].is_boolean()) problem(where + "/hidden", "true or false");
            else result.hidden = value["hidden"].get<bool>();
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
        const auto object_of = [&](std::string_view key) {
            if (!value.contains(key)) {
                problem(where, std::format("`{}` names its {}", name, key));
                return std::string();
            }
            auto id = text(value[key], std::format("{}/{}", where, key)).value_or("");
            if (!id.empty() && !objects.contains(id)) problem(std::format("{}/{}", where, key), std::format("no object `{}`", id));
            return id;
        };
        const auto timing = [&] {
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
        };
        const auto items = [&] {
            if (!value.contains("items") || !value["items"].is_array() || value["items"].empty()) {
                problem(where, std::format("`{}` has its steps in `items`: [ … ]", name));
                return;
            }
            for (std::size_t index = 0; index < value["items"].size(); ++index)
                result.items.push_back(step(value["items"][index], std::format("{}/items/{}", where, index), objects, depth + 1));
        };
        switch (result.kind) {
        case StepKind::sequence:
        case StepKind::parallel:
            keys(value, where, {"do", "items"});
            items();
            break;
        case StepKind::stagger:
            keys(value, where, {"do", "items", "step"});
            items();
            if (value.contains("step")) result.step = seconds(number(value["step"], where + "/step", 0, 60).value_or(0.1));
            break;
        case StepKind::wait:
            keys(value, where, {"do", "duration"});
            if (!value.contains("duration")) problem(where, "a wait has a duration");
            timing();
            break;
        case StepKind::loop:
            keys(value, where, {"do", "item", "count", "alternate"});
            if (!value.contains("item")) problem(where, "a loop repeats one step, its `item`");
            else result.items.push_back(step(value["item"], where + "/item", objects, depth + 1));
            if (value.contains("count")) result.count = number(value["count"], where + "/count", 1, 1e6).value_or(1);
            if (value.contains("alternate")) {
                if (!value["alternate"].is_boolean()) problem(where + "/alternate", "true or false");
                else result.alternate = value["alternate"].get<bool>();
            }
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
        case StepKind::turn_through: {
            const bool through = result.kind == StepKind::turn_through;
            keys(value, where, through ? std::initializer_list<std::string_view>{"do", "node", "keys", "duration"}
                                       : std::initializer_list<std::string_view>{"do", "node", "to", "duration", "ease", "spring"});
            if (!value.contains("node")) problem(where, std::format("`{}` names its node", name));
            else if (auto id = text(value["node"], where + "/node")) {
                result.node = *id;
                if (!nodes.contains(*id)) problem(where + "/node", std::format("no node `{}` in the world", *id));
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
        case StepKind::camera_orbit:
            keys(value, where, {"do", "around", "radius", "from", "turn", "height", "duration", "ease"});
            if (value.contains("around")) result.point = triple(value["around"], where + "/around", -1e5, 1e5).value_or(Vec3{});
            if (value.contains("radius")) result.radius = number(value["radius"], where + "/radius", 1e-3, 1e5).value_or(3);
            if (value.contains("from")) result.from = number(value["from"], where + "/from", -36000, 36000).value_or(0) * degrees;
            if (value.contains("turn")) result.around = number(value["turn"], where + "/turn", -36000, 36000).value_or(360) * degrees;
            if (value.contains("height")) result.height = number(value["height"], where + "/height", -1e5, 1e5).value_or(0);
            timing();
            break;
        case StepKind::camera_dolly:
        case StepKind::camera_look:
            keys(value, where, result.kind == StepKind::camera_dolly ? std::initializer_list<std::string_view>{"do", "subject", "distance", "keep_framing", "duration", "ease"}
                                                                     : std::initializer_list<std::string_view>{"do", "subject", "duration", "ease"});
            if (!value.contains("subject")) problem(where, std::format("`{}` names its subject: [x, y, z]", name));
            else result.point = triple(value["subject"], where + "/subject", -1e5, 1e5).value_or(Vec3{});
            if (value.contains("distance")) result.distance = number(value["distance"], where + "/distance", -1e5, 1e5).value_or(1);
            if (value.contains("keep_framing")) {
                if (!value["keep_framing"].is_boolean()) problem(where + "/keep_framing", "true or false");
                else result.keep_framing = value["keep_framing"].get<bool>();
            }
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
        return result;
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

std::expected<Document, Problems> read(std::string_view text) {
    SyntaxProbe probe;
    if (!Json::sax_parse(text, &probe) || probe.at) {
        return std::unexpected(Problems{{line_and_column(text, probe.at.value_or(text.size())), "the JSON breaks here"}});
    }
    const Json root = Json::parse(text, nullptr, false);
    Reader reader;
    Document document;
    if (!root.is_object()) return std::unexpected(Problems{{"", "a document is an object: {\"version\": 1, \"objects\": […], \"program\": {…}}"}});
    reader.keys(root, "", {"$schema", "version", "size", "background", "objects", "world", "program"});
    if (!root.contains("version") || !root["version"].is_number_integer() || root["version"].get<int>() != 1)
        reader.problem("/version", "this reads version 1");
    if (root.contains("size")) {
        const auto size = reader.pair(root["size"], "/size", 1, 4096);
        if (size) document.width = size->x, document.height = size->y;
    }
    if (root.contains("background"))
        if (auto c = reader.color(root["background"], "/background")) document.background = *c;
    if (root.contains("world")) document.world = reader.world(root["world"], "/world");
    std::set<std::string> ids;
    // With a world, objects of the plane are optional (an empty list).
    if (!root.contains("objects") || !root["objects"].is_array() || (root["objects"].empty() && !document.world)) {
        reader.problem("/objects", "a document has its objects: [ {\"id\": …, \"shape\": …}, … ]");
    } else if (root["objects"].size() > 256) {
        reader.problem("/objects", "256 objects at most");
    } else {
        for (std::size_t index = 0; index < root["objects"].size(); ++index) {
            auto object = reader.object(root["objects"][index], std::format("/objects/{}", index));
            if (!object.id.empty() && !ids.insert(object.id).second) reader.problem(std::format("/objects/{}/id", index), std::format("`{}` twice", object.id));
            document.objects.push_back(std::move(object));
        }
    }
    if (!root.contains("program")) reader.problem("/program", "a document has its program: one step");
    else document.program = reader.step(root["program"], "/program", ids, 0);
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return document;
}

std::expected<std::vector<Variant>, Problems> vary(std::string_view text, std::string_view where, std::span<const std::string> values) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded()) return std::unexpected(read(text).error_or(Problems{{"", "the JSON breaks"}}));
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
    variants.push_back({.value = {}, .text = std::string(text), .document = read(text)});
    for (const std::string& value : values) {
        const Json parsed = Json::parse(value, nullptr, false);
        if (parsed.is_discarded()) return std::unexpected(Problems{{std::string(where), std::format("`{}` is not a JSON value (a string is quoted)", value)}});
        Json changed = root;
        changed[pointer] = parsed;
        std::string changed_text = changed.dump(2) + "\n";
        auto document = read(changed_text);
        variants.push_back({.value = parsed.dump(), .text = std::move(changed_text), .document = std::move(document)});
    }
    return variants;
}

}  // namespace hanim::studio
