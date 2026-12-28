// hanim.lottie: the model mapped once to keyed values (import), the scene drawn at a frame (draw).
module hanim.lottie;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.visual;
import hanim.object;

namespace hanim::lottie {

namespace detail {

namespace lt = mlibs::lottie;
namespace det = mlibs::math::det;
namespace geom = mlibs::geom;
constexpr double pi = 3.14159265358979323846;
constexpr double radians = pi / 180;

using Lanes2 = std::array<double, 2>;
using Lanes4 = std::array<double, 4>;

// A path as Lottie keys it: vertices with their tangents, relative to each vertex.
struct PathKey {
    bool closed = false;
    std::vector<Vec2> vertices, in, out;
};

// ── keyed values ────────────────────────────────────────────────────────────

// The course between two keys: its eases (one a dimension, or one for all), or a hold; a position's spatial curve
// (its keys' tangents) with the arc length along it, so the eased progress is a fraction of the way.
struct Segment {
    std::array<Ease, 4> ease{};
    std::size_t eases = 1;
    bool hold = false;
    bool curved = false;
    std::array<Vec2, 4> curve{};
    std::vector<double> lengths;  // cumulative at 64 equal steps of the curve's parameter
};

double mix(double a, double b, double u) { return a + (b - a) * u; }

template <class T>
struct Keyed {
    T value{};
    std::vector<double> frames;
    std::vector<T> values;
    std::vector<Segment> segments;
    [[nodiscard]] bool animated() const noexcept { return !frames.empty(); }
};

Vec2 cubic_at(const std::array<Vec2, 4>& curve, double t) {
    const double u = 1 - t;
    return {u * u * u * curve[0].x + 3 * u * u * t * curve[1].x + 3 * u * t * t * curve[2].x + t * t * t * curve[3].x,
            u * u * u * curve[0].y + 3 * u * u * t * curve[1].y + 3 * u * t * t * curve[2].y + t * t * t * curve[3].y};
}
void measure(Segment& segment) {
    segment.lengths.assign(65, 0);
    Vec2 last = segment.curve[0];
    for (int step = 1; step <= 64; ++step) {
        const Vec2 at = cubic_at(segment.curve, step / 64.0);
        segment.lengths[step] = segment.lengths[step - 1] + std::hypot(at.x - last.x, at.y - last.y);
        last = at;
    }
}
// The point a fraction of the way along the curve's length.
Vec2 along(const Segment& segment, double fraction) {
    const double total = segment.lengths.back();
    if (!(total > 0)) return cubic_at(segment.curve, std::clamp(fraction, 0.0, 1.0));
    const double wanted = fraction * total;
    if (wanted <= 0) return cubic_at(segment.curve, 0);
    if (wanted >= total) return cubic_at(segment.curve, 1);
    const auto above = std::ranges::upper_bound(segment.lengths, wanted);
    const auto step = static_cast<std::size_t>(above - segment.lengths.begin()) - 1;
    const double low = segment.lengths[step], high = segment.lengths[step + 1];
    const double within = high > low ? (wanted - low) / (high - low) : 0;
    return cubic_at(segment.curve, (static_cast<double>(step) + within) / 64);
}

template <class T, class Mix>
T value_at(const Keyed<T>& keyed, double frame, Mix&& mix_values) {
    if (keyed.frames.empty()) return keyed.value;
    if (frame <= keyed.frames.front() || keyed.frames.size() == 1) return keyed.values.front();
    if (frame >= keyed.frames.back()) return keyed.values.back();
    const auto above = std::ranges::upper_bound(keyed.frames, frame);
    const auto key = static_cast<std::size_t>(above - keyed.frames.begin()) - 1;
    const Segment& segment = keyed.segments[key];
    if (segment.hold) return keyed.values[key];
    const double span = keyed.frames[key + 1] - keyed.frames[key];
    const double progress = span > 0 ? (frame - keyed.frames[key]) / span : 1;
    return mix_values(keyed.values[key], keyed.values[key + 1], segment, progress);
}

double at(const Keyed<double>& keyed, double frame) {
    return value_at(keyed, frame, [](double a, double b, const Segment& segment, double progress) { return mix(a, b, segment.ease[0](progress)); });
}
template <std::size_t N>
std::array<double, N> at(const Keyed<std::array<double, N>>& keyed, double frame) {
    return value_at(keyed, frame, [](const std::array<double, N>& a, const std::array<double, N>& b, const Segment& segment, double progress) {
        if constexpr (N == 2)
            if (segment.curved) {
                const Vec2 point = along(segment, segment.ease[0](progress));
                return std::array<double, N>{point.x, point.y};
            }
        std::array<double, N> out{};
        for (std::size_t lane = 0; lane < N; ++lane) out[lane] = mix(a[lane], b[lane], segment.ease[std::min(lane, segment.eases - 1)](progress));
        return out;
    });
}
PathKey at(const Keyed<PathKey>& keyed, double frame) {
    return value_at(keyed, frame, [](const PathKey& a, const PathKey& b, const Segment& segment, double progress) {
        if (a.vertices.size() != b.vertices.size()) return a;
        const double u = segment.ease[0](progress);
        PathKey out{a.closed, {}, {}, {}};
        const auto blend = [&](const std::vector<Vec2>& from, const std::vector<Vec2>& to, std::vector<Vec2>& into) {
            for (std::size_t index = 0; index < from.size() && index < to.size(); ++index)
                into.push_back({mix(from[index].x, to[index].x, u), mix(from[index].y, to[index].y, u)});
        };
        blend(a.vertices, b.vertices, out.vertices), blend(a.in, b.in, out.in), blend(a.out, b.out, out.out);
        return out;
    });
}
std::vector<double> at(const Keyed<std::vector<double>>& keyed, double frame) {
    return value_at(keyed, frame, [](const std::vector<double>& a, const std::vector<double>& b, const Segment& segment, double progress) {
        if (a.size() != b.size()) return a;
        const double u = segment.ease[0](progress);
        std::vector<double> out(a.size());
        for (std::size_t index = 0; index < a.size(); ++index) out[index] = mix(a[index], b[index], u);
        return out;
    });
}

// ── the scene ───────────────────────────────────────────────────────────────

struct Transform {
    Keyed<Lanes2> anchor, position, scale{{100, 100}, {}, {}, {}};
    bool split = false;
    Keyed<double> x, y, rotation, opacity{100, {}, {}, {}}, skew, skew_axis;
};

enum class Kind : std::uint8_t { group, path, rect, ellipse, star, fill, stroke, gradient_fill, gradient_stroke, trim, repeater };

struct Stroking {
    Keyed<double> width{1, {}, {}, {}}, miter{4, {}, {}, {}};
    mrender::LineCap cap = mrender::LineCap::round;
    mrender::LineJoin join = mrender::LineJoin::round;
    std::vector<Keyed<double>> dashes;  // on, off, on, off …
    Keyed<double> dash_offset;
};
struct GradientSpec {
    Keyed<std::vector<double>> stops;
    int count = 0;
    Keyed<Lanes2> start, end;
    bool radial = false;
    // A radial gradient's highlight: its focal point off the centre, by a share of the radius (percent) at an angle
    // (degrees) from the start→end direction.
    Keyed<double> highlight_length, highlight_angle;
};

struct Group;
struct Item {
    Kind kind = Kind::group;
    std::string at;
    std::shared_ptr<Group> group;
    // shapes
    bool reversed = false;
    Keyed<PathKey> path;
    Keyed<Lanes2> position, size;
    Keyed<double> roundness, outer_radius, outer_roundness, inner_radius, inner_roundness, rotation, points;
    bool star = true;
    // paints
    Keyed<Lanes4> color{{0, 0, 0, 1}, {}, {}, {}};
    Keyed<double> opacity{100, {}, {}, {}};
    geom::FillRule rule = geom::FillRule::nonzero;
    Stroking stroking;
    GradientSpec gradient;
    // modifiers
    Keyed<double> start, end{100, {}, {}, {}}, offset;
    bool individually = false;
    Keyed<double> copies{1, {}, {}, {}}, start_opacity{100, {}, {}, {}}, end_opacity{100, {}, {}, {}};
    Transform transform;
    bool above = true;
};
struct Group {
    std::vector<Item> items;
    std::optional<Transform> transform;
};

struct Mask {
    lt::MaskMode mode = lt::MaskMode::add;
    bool inverted = false;
    Keyed<PathKey> path;
    Keyed<double> opacity{100, {}, {}, {}};
};

constexpr int deepest = 32;  // how deep one precomposition is drawn inside another

enum class LayerKind : std::uint8_t { shape, solid, precomposition, null, text, nothing };

// A text document as the caller set it: from its frame on, its glyphs filled and stroked as it says.
struct Text {
    double frame = 0;
    std::vector<PathContour> glyphs;
    std::optional<mrender::Color> fill, stroke;
    double stroke_width = 0;
    bool stroke_over_fill = false;
};
struct Layer {
    LayerKind kind = LayerKind::nothing;
    std::string at;
    std::optional<int> index, parent;
    double in_point = 0, out_point = 0, start = 0, stretch = 1;
    Transform transform;
    bool auto_orient = false;
    std::optional<mrender::MatteMode> matte;
    std::optional<int> matte_parent;
    bool matte_source = false, hidden = false;
    mrender::BlendMode blend = mrender::BlendMode::normal;
    std::vector<Mask> masks;
    Group shapes;
    mrender::Color solid{};
    double width = 0, height = 0;
    std::string reference;
    std::optional<Keyed<double>> time_remap;
    std::vector<Text> texts;
};
struct Composition {
    std::vector<Layer> layers;
};

}  // namespace detail

namespace detail {
struct SceneData {
    double frame_rate = 60;
    Composition root;
    std::map<std::string, Composition, std::less<>> precompositions;
};
}  // namespace detail

namespace {

using namespace detail;

// ── the mapping ─────────────────────────────────────────────────────────────

// Whether a property written as JSON (one the model keeps as text) is 0 and not animated.
bool zero_property(const std::string& text) {
    const auto document = mlibs::json::Document::parse(text, "property");
    if (!document) return false;
    const auto root = document->root();
    if (root["a"].integer().value_or(0) != 0) return false;
    const auto value = root["k"].number();
    return value && *value == 0;
}

struct Mapper {
    const lt::Animation& animation;
    const Options& options;
    std::vector<Refusal> refused;

    void refuse(const std::string& at, std::string what, std::string instead, bool left_out) {
        refused.push_back({at, std::move(what), std::move(instead), left_out});
    }

    template <class Value>
    void common(const lt::Property<Value>& property, const std::string& name) {
        if (property.expression)
            refuse(property.at, std::format("an expression on {}", name), "bake the expression into keyframes", false);
    }

    // A property given by a slot: the slot's property, read as this one's type; nothing where the slot is missing or
    // does not read (said).
    template <class Value>
    std::optional<lt::Property<Value>> slotted(const lt::Property<Value>& property, const std::string& name) {
        if (!property.slot) return std::nullopt;
        const auto slot = std::ranges::find(animation.slots, *property.slot, &lt::Slot::id);
        if (slot == animation.slots.end()) {
            refuse(property.at, std::format("{} given by a slot `{}` the animation does not have", name, *property.slot), "add the slot, or write the value", false);
            return std::nullopt;
        }
        auto read = lt::read_slot<Value>(*slot);
        if (!read) {
            refuse(slot->at, std::format("slot `{}` for {}: {}", slot->id, name, read.error().empty() ? std::string("unreadable") : read.error().front().text()),
                   "write the slot's property as this property's type", false);
            return std::nullopt;
        }
        return std::move(*read);
    }

    static Ease ease_of(const std::optional<lt::Easing>& out, const std::optional<lt::Easing>& in, std::size_t lane) {
        if (!out || !in || out->x.empty() || out->y.empty() || in->x.empty() || in->y.empty()) return ease::linear;
        const auto pick = [&](const std::vector<double>& values) { return values[std::min(lane, values.size() - 1)]; };
        return Ease::bezier(pick(out->x), pick(out->y), pick(in->x), pick(in->y));
    }

    // A property's keys: frames, values (by `convert`), and each segment's eases (one a lane where the handles have
    // several) or hold.
    template <class Value, class T, class Convert>
    Keyed<T> keyed(const lt::Property<Value>& property, const std::string& name, T otherwise, Convert&& convert) {
        if (property.slot) {
            if (auto given = slotted(property, name); given && !given->slot) return keyed(*given, name, otherwise, convert);
            if (!property.value && property.keyframes.empty()) return Keyed<T>{otherwise, {}, {}, {}};
        }
        common(property, name);
        Keyed<T> out;
        out.value = otherwise;
        if (!property.animated) {
            if (property.value) out.value = convert(*property.value);
            return out;
        }
        const auto& keys = property.keyframes;
        for (std::size_t index = 0; index < keys.size(); ++index) {
            const auto* given = keys[index].value ? &*keys[index].value : nullptr;
            if (!given && index > 0 && keys[index - 1].value) given = &*keys[index - 1].value;  // an older file's last key
            if (!given) continue;
            out.frames.push_back(keys[index].time);
            out.values.push_back(convert(*given));
        }
        if (out.frames.empty()) return out;
        out.value = out.values.front();
        // Each segment's ease is its first key's handles (`o` the first control point, `i` the second), a hold its
        // `h`; a position's spatial tangents (`to` out of its value, `ti` into the next) are on its first key too.
        std::vector<std::size_t> kept;
        for (std::size_t index = 0; index < keys.size(); ++index)
            if (keys[index].value || (index > 0 && keys[index - 1].value)) kept.push_back(index);
        for (std::size_t step = 0; step + 1 < kept.size(); ++step) {
            const auto& key = keys[kept[step]];
            Segment segment;
            segment.hold = key.hold;
            segment.eases = key.out ? std::clamp<std::size_t>(key.out->x.size(), 1, 4) : 1;
            for (std::size_t lane = 0; lane < segment.eases; ++lane) segment.ease[lane] = ease_of(key.out, key.in, lane);
            if constexpr (std::is_same_v<T, Lanes2>) {
                const auto tangent = [](const std::optional<lt::Vector>& given) {
                    return given && given->size() >= 2 ? Vec2{(*given)[0], (*given)[1]} : Vec2{};
                };
                const Vec2 leave = tangent(key.tangent_out), enter = tangent(key.tangent_in);
                if (leave.x != 0 || leave.y != 0 || enter.x != 0 || enter.y != 0) {
                    const Lanes2 from = out.values[step], to = out.values[step + 1];
                    segment.curved = true;
                    segment.curve = {Vec2{from[0], from[1]}, Vec2{from[0] + leave.x, from[1] + leave.y}, Vec2{to[0] + enter.x, to[1] + enter.y}, Vec2{to[0], to[1]}};
                    measure(segment);
                }
            }
            out.segments.push_back(std::move(segment));
        }
        while (out.segments.size() + 1 < out.frames.size()) out.segments.push_back(Segment{});
        return out;
    }

    Keyed<double> scalar(const lt::ScalarProperty& property, const std::string& name, double otherwise = 0) {
        return keyed(property, name, otherwise, [](double value) { return value; });
    }
    Keyed<double> scalar(const std::optional<lt::ScalarProperty>& property, const std::string& name, double otherwise = 0) {
        if (!property) return Keyed<double>{otherwise, {}, {}, {}};
        return scalar(*property, name, otherwise);
    }
    Keyed<Lanes2> pair(const lt::Property<lt::Vector>& property, const std::string& name, Lanes2 otherwise = {0, 0}) {
        return keyed(property, name, otherwise, [otherwise](const lt::Vector& value) {
            return Lanes2{value.size() > 0 ? value[0] : otherwise[0], value.size() > 1 ? value[1] : (value.size() == 1 ? value[0] : otherwise[1])};
        });
    }
    Keyed<Lanes2> pair(const std::optional<lt::Property<lt::Vector>>& property, const std::string& name, Lanes2 otherwise = {0, 0}) {
        if (!property) return Keyed<Lanes2>{otherwise, {}, {}, {}};
        return pair(*property, name, otherwise);
    }
    Keyed<Lanes4> color(const lt::ColorProperty& property, const std::string& name) {
        return keyed(property, name, Lanes4{0, 0, 0, 1}, [](const lt::Color& value) { return Lanes4{value.red, value.green, value.blue, value.alpha.value_or(1)}; });
    }
    Keyed<PathKey> path(const lt::BezierProperty& property, const std::string& name) {
        return keyed(property, name, PathKey{}, [](const lt::Bezier& value) {
            PathKey out;
            out.closed = value.closed;
            for (const auto& point : value.vertices) out.vertices.push_back({point[0], point[1]});
            for (std::size_t index = 0; index < value.vertices.size(); ++index) {
                out.in.push_back(index < value.in_tangents.size() ? Vec2{value.in_tangents[index][0], value.in_tangents[index][1]} : Vec2{});
                out.out.push_back(index < value.out_tangents.size() ? Vec2{value.out_tangents[index][0], value.out_tangents[index][1]} : Vec2{});
            }
            return out;
        });
    }

    Transform transform(const lt::Transform& written) {
        Transform out;
        out.anchor = pair(written.anchor, "the anchor");
        if (written.position) {
            if (const auto* split = std::get_if<lt::SplitPosition>(&*written.position)) {
                out.split = true;
                out.x = scalar(split->x, "the position's x");
                out.y = scalar(split->y, "the position's y");
            } else {
                out.position = pair(std::get<lt::PositionProperty>(*written.position), "the position");
            }
        }
        out.scale = pair(written.scale, "the scale", {100, 100});
        out.rotation = scalar(written.rotation, "the rotation");
        out.opacity = scalar(written.opacity, "the opacity", 100);
        out.skew = scalar(written.skew, "the skew");
        out.skew_axis = scalar(written.skew_axis, "the skew's axis");
        return out;
    }

    Stroking stroking(const lt::StrokeStyle& style, const std::string& at) {
        Stroking out;
        out.width = scalar(style.width, "the stroke's width", 1);
        out.cap = style.cap == lt::LineCap::butt ? mrender::LineCap::butt : style.cap == lt::LineCap::square ? mrender::LineCap::square : mrender::LineCap::round;
        out.join = style.join == lt::LineJoin::miter ? mrender::LineJoin::miter : style.join == lt::LineJoin::bevel ? mrender::LineJoin::bevel : mrender::LineJoin::round;
        out.miter = style.animated_miter_limit ? scalar(*style.animated_miter_limit, "the miter limit", 4) : Keyed<double>{style.miter_limit.value_or(4), {}, {}, {}};
        for (const lt::Dash& dash : style.dashes) {
            if (!dash.length) continue;
            if (dash.type == lt::DashType::offset)
                out.dash_offset = scalar(*dash.length, "the dashes' offset");
            else
                out.dashes.push_back(scalar(*dash.length, "a dash"));
        }
        if (out.dashes.size() % 2 == 1) {
            // An odd list repeats, as SVG's does.
            const std::size_t written = out.dashes.size();
            for (std::size_t index = 0; index < written; ++index) out.dashes.push_back(out.dashes[index]);
        }
        (void)at;
        return out;
    }

    GradientSpec gradient(const lt::GradientStyle& style, const std::string& at) {
        GradientSpec out;
        out.count = style.gradient.count;
        out.stops = keyed(style.gradient.stops, "the gradient's stops", std::vector<double>{}, [](const lt::Gradient& value) { return value; });
        out.start = pair(style.start, "the gradient's start");
        out.end = pair(style.end, "the gradient's end");
        out.radial = style.type == lt::GradientType::radial;
        if (out.radial) {
            out.highlight_length = scalar(style.highlight_length, "the highlight's length");
            out.highlight_angle = scalar(style.highlight_angle, "the highlight's angle");
        }
        (void)at;
        return out;
    }

    Group group(const std::vector<lt::Shape>& shapes) {
        Group out;
        for (const lt::Shape& shape : shapes) {
            if (shape.hidden) continue;
            Item item;
            item.at = shape.at;
            item.reversed = shape.direction == lt::ShapeDirection::reversed;
            std::visit(
                [&]<class Written>(const Written& kind) {
                    if constexpr (std::is_same_v<Written, lt::Group>) {
                        item.kind = detail::Kind::group;
                        item.group = std::make_shared<detail::Group>(group(kind.items));
                    } else if constexpr (std::is_same_v<Written, lt::Path>) {
                        item.kind = detail::Kind::path;
                        item.path = path(kind.shape, "a path");
                    } else if constexpr (std::is_same_v<Written, lt::Rectangle>) {
                        item.kind = detail::Kind::rect;
                        item.position = pair(kind.position, "the rectangle's centre");
                        item.size = pair(kind.size, "the rectangle's size");
                        item.roundness = scalar(kind.roundness, "the rectangle's roundness");
                    } else if constexpr (std::is_same_v<Written, lt::Ellipse>) {
                        item.kind = detail::Kind::ellipse;
                        item.position = pair(kind.position, "the ellipse's centre");
                        item.size = pair(kind.size, "the ellipse's size");
                    } else if constexpr (std::is_same_v<Written, lt::PolyStar>) {
                        item.kind = detail::Kind::star;
                        item.position = pair(kind.position, "the star's centre");
                        item.outer_radius = scalar(kind.outer_radius, "the outer radius");
                        item.outer_roundness = scalar(kind.outer_roundness, "the outer roundness");
                        item.inner_radius = scalar(kind.inner_radius, "the inner radius");
                        item.inner_roundness = scalar(kind.inner_roundness, "the inner roundness");
                        item.rotation = scalar(kind.rotation, "the star's rotation");
                        item.points = scalar(kind.points, "the points", 5);
                        item.star = kind.star_type != lt::StarType::polygon;
                    } else if constexpr (std::is_same_v<Written, lt::Fill>) {
                        item.kind = detail::Kind::fill;
                        item.color = color(kind.color, "the fill's colour");
                        item.opacity = scalar(kind.opacity, "the fill's opacity", 100);
                        item.rule = kind.rule == lt::FillRule::even_odd ? geom::FillRule::even_odd : geom::FillRule::nonzero;
                    } else if constexpr (std::is_same_v<Written, lt::Stroke>) {
                        item.kind = detail::Kind::stroke;
                        item.color = color(kind.color, "the stroke's colour");
                        item.opacity = scalar(kind.opacity, "the stroke's opacity", 100);
                        item.stroking = stroking(kind.style, shape.at);
                    } else if constexpr (std::is_same_v<Written, lt::GradientFill>) {
                        item.kind = detail::Kind::gradient_fill;
                        item.gradient = gradient(kind.gradient, shape.at);
                        item.opacity = scalar(kind.opacity, "the fill's opacity", 100);
                        item.rule = kind.rule == lt::FillRule::even_odd ? geom::FillRule::even_odd : geom::FillRule::nonzero;
                    } else if constexpr (std::is_same_v<Written, lt::GradientStroke>) {
                        item.kind = detail::Kind::gradient_stroke;
                        item.gradient = gradient(kind.gradient, shape.at);
                        item.opacity = scalar(kind.opacity, "the stroke's opacity", 100);
                        item.stroking = stroking(kind.style, shape.at);
                    } else if constexpr (std::is_same_v<Written, lt::ShapeTransform>) {
                        out.transform = transform(kind.transform);
                        return;
                    } else if constexpr (std::is_same_v<Written, lt::TrimPath>) {
                        item.kind = detail::Kind::trim;
                        item.start = scalar(kind.start, "the trim's start");
                        item.end = scalar(kind.end, "the trim's end", 100);
                        item.offset = scalar(kind.offset, "the trim's offset");
                        item.individually = kind.multiple == lt::TrimMultiple::individually;
                    } else if constexpr (std::is_same_v<Written, lt::Repeater>) {
                        item.kind = detail::Kind::repeater;
                        item.copies = scalar(kind.copies, "the copies", 1);
                        item.offset = scalar(kind.offset, "the copies' offset");
                        item.transform = transform(kind.transform);
                        item.start_opacity = scalar(kind.start_opacity, "the first copy's opacity", 100);
                        item.end_opacity = scalar(kind.end_opacity, "the last copy's opacity", 100);
                        item.above = kind.composite.value_or(1) == 2;
                    } else {
                        refuse(shape.at, std::format("a shape of type `{}` ({})", shape.type, shape.name.empty() ? "unnamed" : shape.name),
                               "hanim draws groups, paths, rectangles, ellipses, stars, fills, strokes, gradients, trims and repeaters: "
                               "convert it to paths",
                               false);
                        return;
                    }
                    out.items.push_back(std::move(item));
                },
                shape.kind);
        }
        return out;
    }

    Composition composition(const std::vector<lt::Layer>& layers) {
        Composition out;
        for (const lt::Layer& written : layers) {
            Layer layer;
            layer.at = written.at;
            layer.index = written.index, layer.parent = written.parent;
            layer.in_point = written.in_point, layer.out_point = written.out_point;
            layer.hidden = written.hidden;
            layer.auto_orient = written.auto_orient;
            layer.matte_source = written.matte_target.value_or(false);
            layer.matte_parent = written.matte_parent;
            if (written.matte_mode && *written.matte_mode != lt::MatteMode::normal) {
                using enum lt::MatteMode;
                switch (*written.matte_mode) {
                    case alpha: layer.matte = mrender::MatteMode::alpha; break;
                    case inverted_alpha: layer.matte = mrender::MatteMode::alpha_inverted; break;
                    case luma: layer.matte = mrender::MatteMode::luminance; break;
                    case inverted_luma: layer.matte = mrender::MatteMode::luminance_inverted; break;
                    default: refuse(written.at + "/tt", "a matte mode this player does not know", "use alpha or luma, plain or inverted", false);
                }
            }
            if (written.transform) layer.transform = transform(*written.transform);
            if (written.three_d.value_or(false)) refuse(written.at + "/ddd", "a 3D layer", "flatten the layer to 2D", false);
            if (const int mode = written.blend_mode.value_or(0); mode != 0) {
                static constexpr std::array<mrender::BlendMode, 12> modes{
                    mrender::BlendMode::normal,     mrender::BlendMode::multiply,    mrender::BlendMode::screen,     mrender::BlendMode::overlay,
                    mrender::BlendMode::darken,     mrender::BlendMode::lighten,     mrender::BlendMode::color_dodge, mrender::BlendMode::color_burn,
                    mrender::BlendMode::hard_light, mrender::BlendMode::soft_light,  mrender::BlendMode::difference, mrender::BlendMode::exclusion};
                if (mode > 0 && mode < static_cast<int>(modes.size())) layer.blend = modes[static_cast<std::size_t>(mode)];
                else if (mode == 16) layer.blend = mrender::BlendMode::plus;
                else refuse(written.at + "/bm", std::format("blend mode {}", mode), "use one of normal … exclusion or add", false);
            }
            for (const lt::Effect& effect : written.effects)
                refuse(effect.at, std::format("an effect ({})", effect.name.empty() ? std::to_string(effect.type) : effect.name),
                       "bake the effect into the layer's shapes", false);
            for (const lt::Mask& mask : written.masks) {
                Mask made;
                made.mode = mask.mode.value_or(lt::MaskMode::add);
                if (const auto* inverted = mask.extra.find("inv")) made.inverted = *inverted == "true";
                if (const auto* expansion = mask.extra.find("x"); expansion && !zero_property(*expansion))
                    refuse(mask.at + "/x", "a mask's expansion", "draw the mask's path larger", false);
                made.path = path(mask.shape, "a mask's path");
                made.opacity = scalar(mask.opacity, "a mask's opacity", 100);
                if (made.mode == lt::MaskMode::lighten || made.mode == lt::MaskMode::darken || made.mode == lt::MaskMode::difference) {
                    refuse(mask.at + "/mode", "a mask mode beyond add, subtract and intersect", "use add, subtract or intersect", false);
                    continue;
                }
                if (made.mode != lt::MaskMode::none) layer.masks.push_back(std::move(made));
            }
            std::visit(
                [&]<class Written>(const Written& kind) {
                    if constexpr (std::is_same_v<Written, lt::ShapeLayer>) {
                        layer.kind = LayerKind::shape;
                        layer.shapes = group(kind.shapes);
                    } else if constexpr (std::is_same_v<Written, lt::SolidLayer>) {
                        layer.kind = LayerKind::solid;
                        layer.width = kind.width, layer.height = kind.height;
                        const auto colour = Rgba::parse_hex(kind.color);
                        if (!colour) refuse(written.at + "/sc", "a solid's colour that is not #rrggbb", "write it as #rrggbb", false);
                        const Rgba given = colour.value_or(Rgba{0, 0, 0, 1});
                        layer.solid = {given.r, given.g, given.b, 1};
                    } else if constexpr (std::is_same_v<Written, lt::PrecompositionLayer>) {
                        layer.kind = LayerKind::precomposition;
                        layer.reference = kind.reference;
                        layer.width = kind.width.value_or(animation.width), layer.height = kind.height.value_or(animation.height);
                        layer.start = kind.start_time.value_or(0);
                        layer.stretch = kind.stretch.value_or(1);
                        if (!(layer.stretch > 0)) layer.stretch = 1;
                        if (kind.time_remap) layer.time_remap = scalar(*kind.time_remap, "the time remap");
                        if (!animation.precomposition(kind.reference)) {
                            refuse(written.at + "/refId", std::format("a precomposition `{}` the animation does not have", kind.reference), "add the asset", true);
                            layer.kind = LayerKind::nothing;
                        }
                    } else if constexpr (std::is_same_v<Written, lt::NullLayer>) {
                        layer.kind = LayerKind::null;
                    } else if constexpr (std::is_same_v<Written, lt::ImageLayer>) {
                        refuse(written.at, "an image layer", "hanim draws vectors: trace the image, or lay it under the animation", true);
                    } else if constexpr (std::is_same_v<Written, lt::TextLayer>) {
                        if (!options.set_text) {
                            refuse(written.at, "a text layer, which needs its glyphs set",
                                   "give Options::set_text (hanim.studio sets text with mlibs.text), or convert the text to shapes", true);
                            return;
                        }
                        layer.kind = LayerKind::text;
                        if (!kind.extra.empty()) refuse(kind.at, "a text's animators, path or options", "bake them into the text's keyframes or shapes", false);
                        for (const lt::TextKeyframe& keyframe : kind.documents) {
                            const lt::TextDocument& document = keyframe.document;
                            auto glyphs = options.set_text(animation, document);
                            if (!glyphs) {
                                refuse(document.at.empty() ? keyframe.at : document.at, std::format("a text its setter refused: {}", glyphs.error()), "convert the text to shapes", true);
                                continue;
                            }
                            Text text{.frame = keyframe.time};
                            // Each glyph's contours, as hanim's own path import reads them.
                            for (const auto& glyph : *glyphs)
                                if (auto imported = hanim::import_path(glyph.view()))
                                    for (const auto& one : imported->contours)
                                        if (const auto shape = one.geometry.view())
                                            text.glyphs.push_back({shape->start, {shape->segments.begin(), shape->segments.end()}, shape->closed});
                            const auto colour = [](const std::optional<lt::Color>& given) -> std::optional<mrender::Color> {
                                if (!given) return std::nullopt;
                                return mrender::Color{static_cast<float>(given->red), static_cast<float>(given->green), static_cast<float>(given->blue), static_cast<float>(given->alpha.value_or(1))};
                            };
                            text.fill = colour(document.fill), text.stroke = colour(document.stroke);
                            text.stroke_width = document.stroke_width.value_or(0);
                            text.stroke_over_fill = document.stroke_over_fill.value_or(false);
                            layer.texts.push_back(std::move(text));
                        }
                    } else {
                        refuse(written.at, std::format("a layer of type {}", written.type), "use a shape, solid, null or precomposition layer", true);
                    }
                },
                written.kind);
            // Start times apply to every layer's own keys too (lottie-web's offset time).
            if (layer.kind != LayerKind::precomposition) layer.start = 0;
            if (const auto* start = written.extra.find("st"); start && layer.kind != LayerKind::precomposition) layer.start = std::strtod(start->c_str(), nullptr);
            out.layers.push_back(std::move(layer));
        }
        return out;
    }
};

// ── geometry ────────────────────────────────────────────────────────────────

constexpr double kappa = 0.5519150244935105707435627;  // a quarter circle's cubic handle, the length's fraction

PathContour contour_of(const PathKey& path) {
    PathContour out;
    out.closed = path.closed;
    const std::size_t count = path.vertices.size();
    if (count == 0) return out;
    out.start = path.vertices[0];
    const std::size_t segments = path.closed ? count : count - 1;
    for (std::size_t index = 0; index < segments; ++index) {
        const std::size_t next = (index + 1) % count;
        const Vec2 from = path.vertices[index], to = path.vertices[next];
        const Vec2 leave{from.x + path.out[index].x, from.y + path.out[index].y}, enter{to.x + path.in[next].x, to.y + path.in[next].y};
        if (path.out[index].x == 0 && path.out[index].y == 0 && path.in[next].x == 0 && path.in[next].y == 0)
            out.segments.push_back(ShapeSegment::line(to));
        else
            out.segments.push_back(ShapeSegment::cubic(leave, enter, to));
    }
    return out;
}

PathContour reversed(const PathContour& contour) {
    PathContour out;
    out.closed = contour.closed;
    if (contour.segments.empty()) {
        out.start = contour.start;
        return out;
    }
    std::vector<Vec2> ends{contour.start};
    for (const auto& segment : contour.segments) ends.push_back(segment.end);
    out.start = ends.back();
    for (std::size_t index = contour.segments.size(); index-- > 0;) {
        const ShapeSegment& segment = contour.segments[index];
        const Vec2 to = ends[index];
        if (segment.verb == ShapeVerb::cubic) out.segments.push_back(ShapeSegment::cubic(segment.control2, segment.control1, to));
        else if (segment.verb == ShapeVerb::quadratic) out.segments.push_back(ShapeSegment::quadratic(segment.control1, to));
        else out.segments.push_back(ShapeSegment::line(to));
    }
    return out;
}

// A rectangle as lottie-web draws it: from its top right corner (below the rounding) down, clockwise.
PathContour rectangle(Vec2 centre, Lanes2 size, double roundness) {
    const double half_width = size[0] / 2, half_height = size[1] / 2;
    const double round = std::min({roundness, half_width, half_height});
    const double left = centre.x - half_width, right = centre.x + half_width, top = centre.y - half_height, bottom = centre.y + half_height;
    PathContour out;
    out.closed = true;
    if (round <= 0) {
        out.start = {right, top};
        out.segments = {ShapeSegment::line({right, bottom}), ShapeSegment::line({left, bottom}), ShapeSegment::line({left, top}), ShapeSegment::line({right, top})};
        return out;
    }
    const double handle = round * (1 - kappa);
    out.start = {right, top + round};
    out.segments = {
        ShapeSegment::line({right, bottom - round}),
        ShapeSegment::cubic({right, bottom - handle}, {right - handle, bottom}, {right - round, bottom}),
        ShapeSegment::line({left + round, bottom}),
        ShapeSegment::cubic({left + handle, bottom}, {left, bottom - handle}, {left, bottom - round}),
        ShapeSegment::line({left, top + round}),
        ShapeSegment::cubic({left, top + handle}, {left + handle, top}, {left + round, top}),
        ShapeSegment::line({right - round, top}),
        ShapeSegment::cubic({right - handle, top}, {right, top + handle}, {right, top + round}),
    };
    return out;
}

// An ellipse from its top, clockwise, four cubics.
PathContour ellipse(Vec2 centre, Lanes2 size) {
    const double rx = size[0] / 2, ry = size[1] / 2, hx = rx * kappa, hy = ry * kappa;
    PathContour out;
    out.closed = true;
    out.start = {centre.x, centre.y - ry};
    out.segments = {
        ShapeSegment::cubic({centre.x + hx, centre.y - ry}, {centre.x + rx, centre.y - hy}, {centre.x + rx, centre.y}),
        ShapeSegment::cubic({centre.x + rx, centre.y + hy}, {centre.x + hx, centre.y + ry}, {centre.x, centre.y + ry}),
        ShapeSegment::cubic({centre.x - hx, centre.y + ry}, {centre.x - rx, centre.y + hy}, {centre.x - rx, centre.y}),
        ShapeSegment::cubic({centre.x - rx, centre.y - hy}, {centre.x - hx, centre.y - ry}, {centre.x, centre.y - ry}),
    };
    return out;
}

// A star or polygon as lottie-web draws it: from straight up (turned by its rotation), its points' roundness as
// tangents along the circle a fraction of the arc between points.
PathContour star(Vec2 centre, double points, double outer, double inner, double outer_round, double inner_round, double turn, bool is_star) {
    // A file's count: past a few thousand a star is a disc drawn slowly. (Not a number: one.)
    const double whole = std::floor(points);
    const int count = whole >= 1 ? static_cast<int>(std::min(whole, 4096.0)) : 1;
    const int corners = is_star ? count * 2 : count;
    const double step = 2 * pi / corners;
    double angle = -pi / 2 + turn * radians;
    std::vector<Vec2> vertices, in, out;
    for (int corner = 0; corner < corners; ++corner) {
        const bool far = !is_star || corner % 2 == 0;
        const double radius = far ? outer : inner, round = (far ? outer_round : inner_round) / 100;
        const double cosine = det::cos(angle), sine = det::sin(angle);
        const Vec2 at{centre.x + radius * cosine, centre.y + radius * sine};
        // The tangent along the circle, as long as the roundness's share of the arc to the next corner.
        const double reach = 2 * pi * radius / (count * 4.0) * round;
        const Vec2 along{-sine * reach, cosine * reach};
        vertices.push_back(at);
        in.push_back({-along.x, -along.y});
        out.push_back(along);
        angle += step;
    }
    return contour_of(PathKey{true, std::move(vertices), std::move(in), std::move(out)});
}

void transform_points(PathContour& contour, const geom::AffineD& matrix) {
    const auto apply = [&](Vec2 point) { return Vec2{matrix.a * point.x + matrix.c * point.y + matrix.e, matrix.b * point.x + matrix.d * point.y + matrix.f}; };
    contour.start = apply(contour.start);
    for (auto& segment : contour.segments) segment.end = apply(segment.end), segment.control1 = apply(segment.control1), segment.control2 = apply(segment.control2);
}

geom::AffineD matrix_of(const Transform& transform, double frame, double turned = 0) {
    const Lanes2 anchor = at(transform.anchor, frame), scale = at(transform.scale, frame);
    const Lanes2 position = transform.split ? Lanes2{at(transform.x, frame), at(transform.y, frame)} : at(transform.position, frame);
    const double turn = at(transform.rotation, frame) * radians + turned, skew = at(transform.skew, frame) * radians, axis = at(transform.skew_axis, frame) * radians;
    const auto rotate = [](double angle) { return geom::AffineD{det::cos(angle), det::sin(angle), -det::sin(angle), det::cos(angle), 0, 0}; };
    geom::AffineD out = geom::AffineD{1, 0, 0, 1, position[0], position[1]} * rotate(turn);
    if (skew != 0) out = out * rotate(-axis) * geom::AffineD{1, 0, -det::sin(skew) / det::cos(skew), 1, 0, 0} * rotate(axis);
    return out * geom::AffineD{scale[0] / 100, 0, 0, scale[1] / 100, 0, 0} * geom::AffineD{1, 0, 0, 1, -anchor[0], -anchor[1]};
}

mrender::Affine single(const geom::AffineD& matrix) {
    return {static_cast<float>(matrix.a), static_cast<float>(matrix.b), static_cast<float>(matrix.c), static_cast<float>(matrix.d), static_cast<float>(matrix.e),
            static_cast<float>(matrix.f)};
}

// ── drawing ─────────────────────────────────────────────────────────────────

// A group's drawing at a frame, in its item order: each style with the geometry it paints (what came before it, in
// the group's space), each child group with its own drawing, each repeat with the drawing it repeats.
struct Op {
    const Item* item = nullptr;
    std::vector<PathContour> geometry;
    std::vector<Op> child;            // a group's, or a repeater's: what it repeats
    geom::AffineD matrix;             // a group's transform
    double opacity = 1;               // a group's
    std::vector<RepeatedCopy> copies;  // a repeater's
};

std::vector<PathContour> shape_geometry(const Item& item, double frame) {
    std::vector<PathContour> out;
    switch (item.kind) {
        case Kind::path: {
            const PathKey path = at(item.path, frame);
            if (path.vertices.size() >= 1) out.push_back(contour_of(path));
            break;
        }
        case Kind::rect: {
            const Lanes2 centre = at(item.position, frame);
            out.push_back(rectangle({centre[0], centre[1]}, at(item.size, frame), at(item.roundness, frame)));
            break;
        }
        case Kind::ellipse: {
            const Lanes2 centre = at(item.position, frame);
            out.push_back(ellipse({centre[0], centre[1]}, at(item.size, frame)));
            break;
        }
        case Kind::star: {
            const Lanes2 centre = at(item.position, frame);
            out.push_back(star({centre[0], centre[1]}, at(item.points, frame), at(item.outer_radius, frame), at(item.inner_radius, frame), at(item.outer_roundness, frame),
                               at(item.inner_roundness, frame), at(item.rotation, frame), item.star));
            break;
        }
        default: break;
    }
    if (item.reversed)
        for (auto& contour : out) contour = reversed(contour);
    return out;
}

// What of `geometry` a trim leaves at a frame.
void trim(const Item& item, double frame, std::vector<PathContour>& geometry) {
    const double start = at(item.start, frame) / 100, end = at(item.end, frame) / 100, offset = at(item.offset, frame) / 360;
    const Trim by{start, end, offset, item.individually ? Trim::Contours::chained : Trim::Contours::each};
    if (by.whole() && offset == 0) return;
    std::vector<ShapeContour> views;
    for (const auto& contour : geometry) views.push_back(contour.view());
    geometry = trim_contours(views, by);
}

// A group's paints with what each lays its ink on. A modifier changes every shape before it, whoever paints it: a trim
// after a stroke, or after a group whose strokes are its own, trims what they paint (the format's rendering model).
// `later`: the modifiers that come after this group in those that hold it, the nearest first.
constexpr std::size_t most_drawn = 65536;  // what one repeater and those inside it lay
// How many things `ops` draw, a repeater's as many times as it repeats them.
std::size_t weight(const std::vector<Op>& ops) {
    std::size_t total = 0;
    for (const Op& op : ops) total += (op.item->kind == Kind::repeater ? op.copies.size() : 1) * std::max<std::size_t>(weight(op.child), 1);
    return total;
}

std::vector<Op> plan(const Group& group, double frame, std::vector<PathContour>& geometry, std::span<const Item* const> later = {}) {
    std::vector<Op> ops;
    for (std::size_t index = 0; index < group.items.size(); ++index) {
        const Item& item = group.items[index];
        const auto after = [&] {
            std::vector<const Item*> out;
            for (const Item& next : std::span(group.items).subspan(index + 1))
                if (next.kind == Kind::trim) out.push_back(&next);
            out.insert(out.end(), later.begin(), later.end());
            return out;
        };
        switch (item.kind) {
            case Kind::group: {
                Op op{.item = &item};
                std::vector<PathContour> held;
                op.child = plan(*item.group, frame, held, after());
                op.matrix = item.group->transform ? matrix_of(*item.group->transform, frame) : geom::AffineD{};
                op.opacity = item.group->transform ? at(item.group->transform->opacity, frame) / 100 : 1;
                for (auto& contour : held) {
                    transform_points(contour, op.matrix);
                    geometry.push_back(std::move(contour));
                }
                ops.push_back(std::move(op));
                break;
            }
            case Kind::path: case Kind::rect: case Kind::ellipse: case Kind::star:
                for (auto& contour : shape_geometry(item, frame)) geometry.push_back(std::move(contour));
                break;
            case Kind::fill: case Kind::stroke: case Kind::gradient_fill: case Kind::gradient_stroke:
            {
                Op op{.item = &item, .geometry = geometry};
                for (const Item* modifier : after()) trim(*modifier, frame, op.geometry);
                ops.push_back(std::move(op));
                break;
            }
            case Kind::trim: trim(item, frame, geometry); break;
            case Kind::repeater: {
                Repeater repeater;
                repeater.copies = at(item.copies, frame);
                repeater.offset = at(item.offset, frame);
                const Lanes2 shift = item.transform.split ? Lanes2{at(item.transform.x, frame), at(item.transform.y, frame)} : at(item.transform.position, frame);
                const Lanes2 growth = at(item.transform.scale, frame), anchor = at(item.transform.anchor, frame);
                repeater.shift = {shift[0], shift[1]};
                repeater.turn = at(item.transform.rotation, frame) * radians;
                repeater.growth = {growth[0] / 100, growth[1] / 100};
                repeater.anchor = {anchor[0], anchor[1]};
                repeater.first_opacity = at(item.start_opacity, frame) / 100;
                // The end's opacity is the one after the last copy's, as After Effects fades them (Skottie's note).
                const double count = std::max(1.0, std::ceil(repeater.copies));
                repeater.last_opacity = repeater.first_opacity + (at(item.end_opacity, frame) / 100 - repeater.first_opacity) * (count - 1) / count;
                repeater.later_above = item.above;
                // Repeaters one inside another multiply: what they lay together is bounded, the outer one's copies fewer.
                const std::size_t each = std::max({weight(ops), geometry.size(), std::size_t{1}});
                repeater.copies = std::min(repeater.copies, static_cast<double>(std::max<std::size_t>(most_drawn / each, 1)));
                Op op{.item = &item, .child = std::move(ops), .copies = repeat(repeater)};
                // What comes after sees every copy's geometry.
                std::vector<PathContour> copied;
                for (const RepeatedCopy& copy : op.copies) {
                    const auto matrix = visual::copy_matrix(copy);
                    const geom::AffineD exact{matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f};
                    for (PathContour contour : geometry) {
                        transform_points(contour, exact);
                        copied.push_back(std::move(contour));
                    }
                }
                geometry = std::move(copied);
                ops.clear();
                ops.push_back(std::move(op));
                break;
            }
        }
    }
    return ops;
}

// A gradient's stops: the colour stops (offset, r, g, b) as written — two at one offset a hard edge — and, where the
// gradient has alpha stops (offset, a), every stop of either kind with the other channel mixed along its own stops;
// times `opacity`.
std::vector<mrender::GradientStop> stops_of(const std::vector<double>& values, int count, double opacity) {
    std::vector<std::array<double, 4>> colours;
    std::vector<std::array<double, 2>> alphas;
    const std::size_t colour_values = static_cast<std::size_t>(std::max(0, count)) * 4;
    for (std::size_t index = 0; index + 3 < values.size() && index < colour_values; index += 4)
        colours.push_back({values[index], values[index + 1], values[index + 2], values[index + 3]});
    for (std::size_t index = colour_values; index + 1 < values.size(); index += 2) alphas.push_back({values[index], values[index + 1]});
    if (colours.empty()) return {};
    // A channel's values just before and just after `offset`: equal but where stops meet there (a hard edge, the
    // first of them and the last); before the first stop its first, after the last its last.
    const auto sides = [](const auto& stops, double offset, std::size_t channel) -> std::pair<double, double> {
        if (stops.empty()) return {1, 1};
        if (offset < stops.front()[0]) return {stops.front()[channel], stops.front()[channel]};
        if (offset > stops.back()[0]) return {stops.back()[channel], stops.back()[channel]};
        std::optional<double> left, right;
        for (const auto& stop : stops)
            if (stop[0] == offset) {
                if (!left) left = stop[channel];
                right = stop[channel];
            }
        if (left) return {*left, *right};
        for (std::size_t index = 1; index < stops.size(); ++index)
            if (offset < stops[index][0]) {
                const double span = stops[index][0] - stops[index - 1][0];
                const double value = mix(stops[index - 1][channel], stops[index][channel], span > 0 ? (offset - stops[index - 1][0]) / span : 1);
                return {value, value};
            }
        return {stops.back()[channel], stops.back()[channel]};
    };
    std::vector<double> offsets;
    for (const auto& stop : colours) offsets.push_back(stop[0]);
    for (const auto& stop : alphas) offsets.push_back(stop[0]);
    std::ranges::sort(offsets);
    offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
    std::vector<mrender::GradientStop> out;
    for (const double offset : offsets) {
        const auto red = sides(colours, offset, 1), green = sides(colours, offset, 2), blue = sides(colours, offset, 3), alpha = sides(alphas, offset, 1);
        const auto stop = [&](double r, double g, double b, double a) {
            return mrender::GradientStop{static_cast<float>(std::clamp(offset, 0.0, 1.0)),
                                         mrender::Color{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(std::clamp(a * opacity, 0.0, 1.0))}};
        };
        out.push_back(stop(red.first, green.first, blue.first, alpha.first));
        if (red.first != red.second || green.first != green.second || blue.first != blue.second || alpha.first != alpha.second)
            out.push_back(stop(red.second, green.second, blue.second, alpha.second));
    }
    return out;
}

void paint(const Op& op, double frame, double opacity, mrender::DisplayList& list) {
    const Item& item = *op.item;
    if (op.geometry.empty()) return;
    const mrender::Path path = visual::path_of(std::span<const PathContour>(op.geometry));
    const double alpha = std::clamp(at(item.opacity, frame) / 100 * opacity, 0.0, 1.0);
    if (alpha <= 0) return;
    mrender::Paint ink;
    std::vector<mrender::GradientStop> stops;
    if (item.kind == Kind::fill || item.kind == Kind::stroke) {
        const Lanes4 colour = at(item.color, frame);
        ink = mrender::Paint::solid({static_cast<float>(colour[0]), static_cast<float>(colour[1]), static_cast<float>(colour[2]), static_cast<float>(alpha)});
    } else {
        stops = stops_of(at(item.gradient.stops, frame), item.gradient.count, alpha);
        if (stops.empty()) return;
        const Lanes2 start = at(item.gradient.start, frame), end = at(item.gradient.end, frame);
        ink.kind = mrender::Paint::Kind::gradient;
        ink.gradient.kind = item.gradient.radial ? mrender::GradientKind::radial : mrender::GradientKind::linear;
        ink.gradient.start = {static_cast<float>(start[0]), static_cast<float>(start[1])};
        ink.gradient.end = mrender::Point{static_cast<float>(end[0]), static_cast<float>(end[1])};
        ink.gradient.radius = static_cast<float>(std::hypot(end[0] - start[0], end[1] - start[1]));
        if (item.gradient.radial) {
            // The focal point: the highlight's share of the radius (within ±99 %, as Lottie's players keep it) along
            // the start→end direction turned by its angle; none, the centre.
            const double share = std::clamp(at(item.gradient.highlight_length, frame) / 100, -0.99, 0.99);
            ink.gradient.end = ink.gradient.start;
            if (share != 0) {
                const double turn = mlibs::math::det::atan2(end[1] - start[1], end[0] - start[0]) + at(item.gradient.highlight_angle, frame) * mlibs::math::det::pi / 180;
                const double reach = share * static_cast<double>(ink.gradient.radius);
                ink.gradient.end = {static_cast<float>(start[0] + reach * mlibs::math::det::cos(turn)), static_cast<float>(start[1] + reach * mlibs::math::det::sin(turn))};
            }
        }
        ink.gradient.stops = stops;
    }
    if (item.kind == Kind::fill || item.kind == Kind::gradient_fill) {
        list.fill_path(path, item.rule == geom::FillRule::even_odd ? mrender::FillRule::even_odd : mrender::FillRule::nonzero, ink);
        return;
    }
    const double width = at(item.stroking.width, frame);
    if (!(width > 0)) return;
    std::vector<float> dashes;
    for (const auto& dash : item.stroking.dashes) dashes.push_back(static_cast<float>(std::max(0.0, at(dash, frame))));
    if (std::ranges::all_of(dashes, [](float length) { return length == 0; })) dashes.clear();
    const mrender::StrokeStyle style{.width = static_cast<float>(width),
                                     .cap = item.stroking.cap,
                                     .join = item.stroking.join,
                                     .miter_limit = static_cast<float>(std::max(1.0, at(item.stroking.miter, frame))),
                                     .dashes = dashes,
                                     .dash_offset = static_cast<float>(at(item.stroking.dash_offset, frame))};
    list.stroke_path(path, style, ink);
}

// How many paints ops lay, counting a repeater's as many (its copies overlap): one or none can take a layer's opacity
// on itself, the same pixels as the layer laid apart at that opacity.
std::size_t paints(const std::vector<Op>& ops) {
    std::size_t count = 0;
    for (const Op& op : ops) {
        if (op.item->kind == Kind::repeater) count += 2 * paints(op.child);
        else if (op.item->kind == Kind::group) count += paints(op.child);
        else ++count;
    }
    return count;
}

void draw_ops(const std::vector<Op>& ops, double frame, double opacity, mrender::DisplayList& list);

// A group's or a copy's drawing at `opacity`. Its opacity is the whole's, not each paint's (the shapes of a group at
// one half do not show one another): several paints are laid apart and composited at it, one takes it on itself.
void draw_together(const std::vector<Op>& ops, const mrender::Affine& matrix, double frame, double opacity, mrender::DisplayList& list) {
    if (opacity <= 0) return;
    const bool layered = opacity < 1 && paints(ops) > 1;
    if (layered) list.push_layer(static_cast<float>(opacity), mrender::BlendMode::normal);
    list.push_transform(matrix);
    draw_ops(ops, frame, layered ? 1 : opacity, list);
    list.pop_transform();
    if (layered) list.pop_layer();
}

void draw_ops(const std::vector<Op>& ops, double frame, double opacity, mrender::DisplayList& list) {
    // The last item is drawn first: the first in the list is on top.
    for (std::size_t index = ops.size(); index-- > 0;) {
        const Op& op = ops[index];
        switch (op.item->kind) {
            case Kind::group: draw_together(op.child, single(op.matrix), frame, opacity * op.opacity, list); break;
            case Kind::repeater:
                for (const RepeatedCopy& copy : op.copies) draw_together(op.child, visual::copy_matrix(copy), frame, opacity * copy.opacity, list);
                break;
            default: paint(op, frame, opacity, list); break;
        }
    }
}

struct Drawer {
    const SceneData& scene;

    const Layer* find(const Composition& composition, int index) const {
        for (const Layer& layer : composition.layers)
            if (layer.index == index) return &layer;
        return nullptr;
    }
    // A layer's matrix with its parents', each at the frame its own keys are read at.
    geom::AffineD world(const Composition& composition, const Layer& layer, double frame, int depth = 0) const {
        const double local = frame - layer.start;
        double turn = 0;
        if (layer.auto_orient && !layer.transform.split && layer.transform.position.animated()) {
            // Turned along its path: the direction the position moves in at that frame.
            const Lanes2 before = at(layer.transform.position, local - 0.01), after = at(layer.transform.position, local + 0.01);
            if (before != after) turn = det::atan2(after[1] - before[1], after[0] - before[0]);
        }
        const geom::AffineD own = matrix_of(layer.transform, local, turn);
        if (!layer.parent || depth > 64) return own;
        const Layer* parent = find(composition, *layer.parent);
        if (!parent) return own;
        return world(composition, *parent, frame, depth + 1) * own;
    }

    void mask(const Layer& layer, double frame, mrender::DisplayList& list, std::size_t& opened) const {
        // Adds as one matte (their union), subtracts as one inverted, each intersect its own; each in the layer's space.
        const auto draw_masks = [&](auto&& keep, bool inverted_union) {
            bool any = false;
            for (const Mask& mask : layer.masks) any |= keep(mask);
            if (!any) return;
            list.push_matte(inverted_union ? mrender::MatteMode::alpha_inverted : mrender::MatteMode::alpha);
            for (const Mask& mask : layer.masks) {
                if (!keep(mask)) continue;
                const PathContour contour = contour_of(at(mask.path, frame));
                const PathContour closed{contour.start, contour.segments, true};
                const double alpha = std::clamp(at(mask.opacity, frame) / 100, 0.0, 1.0);
                list.fill_path(visual::path_of(std::span<const PathContour>(&closed, 1)), mrender::FillRule::nonzero, mrender::Paint::solid({1, 1, 1, static_cast<float>(alpha)}));
            }
            list.matte_content();
            ++opened;
        };
        draw_masks([](const Mask& mask) { return mask.mode == lt::MaskMode::add && !mask.inverted; }, false);
        draw_masks([](const Mask& mask) { return (mask.mode == lt::MaskMode::subtract && !mask.inverted) || (mask.mode == lt::MaskMode::add && mask.inverted); }, true);
        for (const Mask& mask : layer.masks)
            if (mask.mode == lt::MaskMode::intersect)
                draw_masks([&](const Mask& other) { return &other == &mask; }, mask.inverted);
    }

    void content(const Composition& composition, const Layer& layer, double frame, mrender::DisplayList& list, int depth) const {
        const double local = frame - layer.start;
        switch (layer.kind) {
            case LayerKind::shape: {
                std::vector<PathContour> geometry;
                const auto ops = plan(layer.shapes, local, geometry);
                draw_ops(ops, local, 1, list);
                break;
            }
            case LayerKind::text: {
                // The document in force: the last whose frame has come (the first before any).
                const Text* shown = layer.texts.empty() ? nullptr : &layer.texts.front();
                for (const Text& text : layer.texts)
                    if (text.frame <= local) shown = &text;
                if (!shown || shown->glyphs.empty()) break;
                const mrender::Path path = visual::path_of(std::span<const PathContour>(shown->glyphs));
                const auto stroke = [&] {
                    if (shown->stroke && shown->stroke_width > 0)
                        list.stroke_path(path, {.width = static_cast<float>(shown->stroke_width), .join = mrender::LineJoin::round}, mrender::Paint::solid(*shown->stroke));
                };
                if (!shown->stroke_over_fill) stroke();
                if (shown->fill) list.fill_path(path, mrender::FillRule::nonzero, mrender::Paint::solid(*shown->fill));
                if (shown->stroke_over_fill) stroke();
                break;
            }
            case LayerKind::solid:
                list.fill_rect({0, 0, static_cast<float>(layer.width), static_cast<float>(layer.height)}, mrender::Paint::solid(layer.solid));
                break;
            case LayerKind::precomposition: {
                const auto found = scene.precompositions.find(layer.reference);
                if (found == scene.precompositions.end() || depth > deepest) break;
                const double inner = layer.time_remap ? at(*layer.time_remap, local) * scene.frame_rate : local / layer.stretch;
                list.push_clip(mrender::Rect{0, 0, static_cast<float>(layer.width), static_cast<float>(layer.height)});
                composition_at(found->second, inner, list, depth + 1);
                list.pop_clip();
                break;
            }
            default: break;
        }
        (void)composition;
    }

    // `blend`: whether the layer lays itself by its blend mode (a matted one's is laid with its matte).
    void layer_at(const Composition& composition, const Layer& layer, double frame, mrender::DisplayList& list, int depth, bool blend = true) const {
        if (frame < layer.in_point || frame >= layer.out_point) return;
        const double local = frame - layer.start;
        const double opacity = std::clamp(at(layer.transform.opacity, local) / 100, 0.0, 1.0);
        if (opacity <= 0) return;
        list.push_transform(single(world(composition, layer, frame)));
        const auto mode = blend ? layer.blend : mrender::BlendMode::normal;
        // A shape layer that lays one paint takes its opacity on that paint: the same pixels, no layer of its own.
        std::vector<PathContour> geometry;
        std::vector<Op> ops;
        if (layer.kind == LayerKind::shape) ops = plan(layer.shapes, local, geometry);
        const bool folded = opacity < 1 && mode == mrender::BlendMode::normal && layer.kind == LayerKind::shape && layer.masks.empty() && paints(ops) <= 1;
        const bool layered = !folded && (opacity < 1 || mode != mrender::BlendMode::normal);
        if (layered) list.push_layer(static_cast<float>(opacity), mode);
        std::size_t mattes = 0;
        mask(layer, local, list, mattes);
        if (layer.kind == LayerKind::shape) draw_ops(ops, local, folded ? opacity : 1, list);
        else content(composition, layer, frame, list, depth);
        for (; mattes > 0; --mattes) list.pop_matte();
        if (layered) list.pop_layer();
        list.pop_transform();
    }

    // Layer `index` of `composition` through its matte, when it has one: the matte is the layer `tp` names or the one
    // just above, drawn through its own matte in turn (mattes chain); a blend mode lays the matted result.
    void matted(const Composition& composition, std::size_t index, double frame, mrender::DisplayList& list, int depth, int chain = 0) const {
        const auto& layers = composition.layers;
        const Layer& layer = layers[index];
        if (!layer.matte || chain > 16) {
            layer_at(composition, layer, frame, list, depth);
            return;
        }
        std::size_t source = index;
        if (layer.matte_parent) {
            for (std::size_t other = 0; other < layers.size(); ++other)
                if (layers[other].index == layer.matte_parent) source = other;
        } else if (index > 0) {
            source = index - 1;
        }
        if (source == index) {
            layer_at(composition, layer, frame, list, depth);
            return;
        }
        const bool blended = layer.blend != mrender::BlendMode::normal;
        if (blended) list.push_layer(1, layer.blend);
        list.push_matte(*layer.matte);
        matted(composition, source, frame, list, depth, chain + 1);
        list.matte_content();
        layer_at(composition, layer, frame, list, depth, false);
        list.pop_matte();
        if (blended) list.pop_layer();
    }

    void composition_at(const Composition& composition, double frame, mrender::DisplayList& list, int depth) const {
        const auto& layers = composition.layers;
        for (std::size_t index = layers.size(); index-- > 0;) {
            const Layer& layer = layers[index];
            if (layer.hidden || layer.matte_source || layer.kind == LayerKind::nothing) continue;
            // A layer another takes as its matte is drawn only as that matte, whether it says so (`td`) or not.
            const bool a_matte = (index + 1 < layers.size() && layers[index + 1].matte && !layers[index + 1].matte_parent) ||
                                 std::ranges::any_of(layers, [&](const Layer& other) { return other.matte && other.matte_parent && other.matte_parent == layer.index; });
            if (a_matte) continue;
            matted(composition, index, frame, list, depth);
        }
    }
};

}  // namespace

std::string Refusal::text() const {
    return std::format("{}: {}{} ({})", at.empty() ? "/" : at, what, left_out ? ", left out" : ", drawn without it", instead);
}

Scene import(const mlibs::lottie::Animation& animation, const Options& options) {
    Mapper mapper{animation, options, {}};
    auto data = std::make_shared<SceneData>();
    data->frame_rate = animation.frame_rate > 0 ? animation.frame_rate : 60;
    data->root = mapper.composition(animation.layers);
    for (const auto& asset : animation.assets)
        if (const auto* precomposition = std::get_if<lt::Precomposition>(&asset.kind)) data->precompositions.emplace(asset.id, mapper.composition(precomposition->layers));
        else if (std::holds_alternative<lt::Image>(asset.kind)) mapper.refuse(asset.at, "an image asset", "hanim draws vectors", true);
    Scene out;
    out.width = animation.width, out.height = animation.height;
    out.frame_rate = data->frame_rate;
    out.in_point = animation.in_point, out.out_point = animation.out_point;
    // Precompositions drawn by several layers, one inside another, multiply: what the whole lays is bounded here.
    constexpr std::size_t most_layers = 100'000;
    std::map<std::pair<const Composition*, int>, std::size_t> counted;
    const auto inner = [&](this const auto& self, const Layer& layer, int depth) -> std::size_t {
        if (layer.kind != LayerKind::precomposition || depth > deepest) return 0;
        const auto found = data->precompositions.find(layer.reference);
        if (found == data->precompositions.end()) return 0;
        const auto [kept, first] = counted.try_emplace({&found->second, depth}, 0);
        if (first) {
            std::size_t total = 0;
            for (const Layer& held : found->second.layers) total = std::min(most_layers + 1, total + 1 + self(held, depth + 1));
            kept->second = total;
        }
        return kept->second;
    };
    std::size_t laid = 0;
    for (Layer& layer : data->root.layers) {
        const std::size_t with = 1 + inner(layer, 0);
        if (laid + with <= most_layers) {
            laid += with;
            continue;
        }
        mapper.refuse(layer.at, std::format("layers that draw more than {} layers, precompositions drawn in each other again and again", most_layers), "draw each precomposition once", true);
        layer.kind = LayerKind::nothing;
    }
    out.refused = std::move(mapper.refused);
    out.data_ = std::move(data);
    return out;
}

void Scene::draw(seconds time, mrender::DisplayList& list) const { draw_frame(in_point + time.count() * frame_rate, list); }

void Scene::draw_frame(double frame, mrender::DisplayList& list) const {
    if (!data_) return;
    Drawer{*data_}.composition_at(data_->root, frame, list, 0);
}

}  // namespace hanim::lottie
