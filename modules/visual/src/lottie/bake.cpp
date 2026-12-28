// hanim.lottie: a drawing over time baked into a Lottie animation (HX2) — sampled at every frame, each value keyed
// where it changes, written with mlibs.lottie's writer.
module hanim.lottie;

import std;
import mlibs.math;
import mlibs.geom;

namespace hanim::lottie {

namespace {

namespace lt = mlibs::lottie;
constexpr double degrees = 180 / 3.14159265358979323846;

lt::Easing handle(double x, double y) { return {{x}, {y}, {}}; }

// A course of values a frame apart as a property: keys where the value changes (and either side of a change, so a
// line between two keys is what the frames between them have), or one value when it never does. `hold`: the
// frames after which the next value cannot be reached by a line (a path whose points change in number).
template <class T>
lt::Property<T> keyed(const std::vector<T>& values, const std::vector<bool>& hold, std::size_t& keyframes) {
    lt::Property<T> out;
    if (values.empty()) return out;
    if (std::ranges::all_of(values, [&](const T& value) { return value == values.front(); })) {
        out.value = values.front();
        return out;
    }
    out.animated = true;
    const std::size_t last = values.size() - 1;
    for (std::size_t frame = 0; frame <= last; ++frame) {
        const bool changes = frame == 0 || frame == last || !(values[frame] == values[frame - 1]) || !(values[frame] == values[frame + 1]) ||
                             (frame < hold.size() && hold[frame]) || (frame > 0 && frame - 1 < hold.size() && hold[frame - 1]);
        if (!changes) continue;
        lt::Keyframe<T> key;
        key.time = static_cast<double>(frame);
        key.value = values[frame];
        key.hold = frame < hold.size() && hold[frame];
        if (frame != last && !key.hold) key.out = handle(0, 0), key.in = handle(1, 1);
        out.keyframes.push_back(std::move(key));
        ++keyframes;
    }
    return out;
}

lt::Bezier bezier_of(const PathContour& contour) {
    lt::Bezier out;
    out.closed = contour.closed;
    const auto point = [](Vec2 at) { return lt::Point{at.x, at.y}; };
    out.vertices.push_back(point(contour.start));
    out.in_tangents.push_back({0, 0});
    out.out_tangents.push_back({0, 0});
    Vec2 from = contour.start;
    for (std::size_t index = 0; index < contour.segments.size(); ++index) {
        const ShapeSegment& segment = contour.segments[index];
        Vec2 leave{}, enter{};
        if (segment.verb == ShapeVerb::cubic) {
            leave = {segment.control1.x - from.x, segment.control1.y - from.y};
            enter = {segment.control2.x - segment.end.x, segment.control2.y - segment.end.y};
        } else if (segment.verb == ShapeVerb::quadratic) {
            // A quadratic as the cubic it is: its control two thirds of the way from each end.
            leave = {(segment.control1.x - from.x) * 2 / 3, (segment.control1.y - from.y) * 2 / 3};
            enter = {(segment.control1.x - segment.end.x) * 2 / 3, (segment.control1.y - segment.end.y) * 2 / 3};
        }
        out.out_tangents.back() = {leave.x, leave.y};
        const bool closing = contour.closed && index + 1 == contour.segments.size() && segment.end.x == contour.start.x && segment.end.y == contour.start.y;
        if (closing) {
            out.in_tangents.front() = {enter.x, enter.y};  // the segment back to the start: the first vertex's in
        } else {
            out.vertices.push_back(point(segment.end));
            out.in_tangents.push_back({enter.x, enter.y});
            out.out_tangents.push_back({0, 0});
        }
        from = segment.end;
    }
    return out;
}

lt::Color colour_of(const Rgba& rgba) { return {rgba.r, rgba.g, rgba.b, std::nullopt}; }

}  // namespace

std::expected<Baked, std::string> bake(const Sampler& sample, const BakeOptions& options) {
    if (!(options.frame_rate > 0) || !(options.duration.count() >= 0) || options.width <= 0 || options.height <= 0)
        return std::unexpected("a frame rate, a duration and a size above zero");
    // (A document's length comes from a file: a loop a million times over is not a file to bake.)
    const double counted = std::floor(options.duration.count() * options.frame_rate + 1e-9) + 1;
    if (!(counted <= 1e6)) return std::unexpected(std::format("{:.0f} frames: a file is baked of 1000000 at most (a shorter stretch, or a lower rate)", counted));
    const auto frames = static_cast<std::size_t>(counted);
    // Every part's state frame by frame, by its id; a part not drawn at a frame is transparent there.
    struct Course {
        std::string id;
        std::optional<std::string> parent;
        std::vector<std::optional<BakedPart>> at;
    };
    std::vector<Course> courses;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto parts = sample(seconds{static_cast<double>(frame) / options.frame_rate});
        if (!parts) return std::unexpected(std::format("frame {}: {}", frame, parts.error()));
        for (const BakedPart& part : *parts) {
            auto found = std::ranges::find(courses, part.id, &Course::id);
            if (found == courses.end()) {
                courses.push_back({part.id, part.parent && *part.parent < parts->size() ? std::optional((*parts)[*part.parent].id) : std::nullopt, {}});
                found = courses.end() - 1;
            }
            found->at.resize(frames);
            found->at[frame] = part;
        }
    }
    Baked out;
    out.animation.version = 10001;  // the specification it keeps to, 1.0.1
    out.animation.name = options.name;
    out.animation.frame_rate = options.frame_rate;
    out.animation.in_point = 0;
    out.animation.out_point = static_cast<double>(frames);
    out.animation.width = options.width, out.animation.height = options.height;
    for (std::size_t index = 0; index < courses.size(); ++index) {
        const Course& course = courses[index];
        lt::Layer layer;
        layer.type = 4;
        layer.name = course.id;
        layer.index = static_cast<int>(index + 1);
        if (course.parent)
            if (const auto parent = std::ranges::find(courses, *course.parent, &Course::id); parent != courses.end())
                layer.parent = static_cast<int>(parent - courses.begin()) + 1;
        layer.in_point = 0, layer.out_point = static_cast<double>(frames);
        layer.extra.members.push_back({"st", "0"});
        std::vector<lt::Vector> position, scale;
        std::vector<double> rotation, skew, opacity, width;
        std::vector<lt::Color> fill, stroke;
        std::vector<double> fill_opacity, stroke_opacity;
        std::size_t contour_count = 0;
        for (const auto& state : course.at)
            if (state) contour_count = std::max(contour_count, state->contours.size());
        std::vector<std::vector<lt::Bezier>> paths(contour_count);
        std::vector<bool> hold(frames, false);
        const BakedPart* first = nullptr;
        for (const auto& state : course.at)
            if (state && !first) first = &*state;
        if (!first) continue;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const BakedPart& part = course.at[frame] ? *course.at[frame] : *first;
            const bool shown = course.at[frame] && part.drawn;
            position.push_back({part.local.tx, part.local.ty});
            scale.push_back({part.local.sx * 100, part.local.sy * 100});
            rotation.push_back(part.local.rotate * degrees);
            skew.push_back(-part.local.skew_x * degrees);
            opacity.push_back(shown ? std::clamp(part.opacity, 0.0, 1.0) * 100 : 0);
            fill.push_back(part.fill ? colour_of(*part.fill) : lt::Color{});
            fill_opacity.push_back(part.fill ? part.fill->a * 100.0 : 0);
            stroke.push_back(part.stroke ? colour_of(part.stroke->color) : lt::Color{});
            stroke_opacity.push_back(part.stroke ? part.stroke->color.a * 100.0 : 0);
            width.push_back(part.stroke ? part.stroke->width : 0);
            for (std::size_t contour = 0; contour < contour_count; ++contour) {
                lt::Bezier bezier = contour < part.contours.size() ? bezier_of(part.contours[contour]) : lt::Bezier{};
                if (!paths[contour].empty() && paths[contour].back().vertices.size() != bezier.vertices.size()) hold[frame - 1] = true;
                paths[contour].push_back(std::move(bezier));
            }
        }
        lt::Transform transform;
        transform.anchor = lt::PositionProperty{.value = lt::Vector{0, 0}};
        transform.position = keyed(position, {}, out.keyframes);
        transform.scale = keyed(scale, {}, out.keyframes);
        transform.rotation = keyed(rotation, {}, out.keyframes);
        if (std::ranges::any_of(skew, [](double value) { return value != 0; })) {
            transform.skew = keyed(skew, {}, out.keyframes);
            transform.skew_axis = lt::ScalarProperty{.value = 0.0};
        }
        transform.opacity = keyed(opacity, {}, out.keyframes);
        layer.transform = std::move(transform);
        lt::Group group;
        for (std::size_t contour = 0; contour < contour_count; ++contour) {
            lt::Shape path{.type = "sh", .name = std::format("{} {}", course.id, contour), .kind = lt::Path{keyed(paths[contour], hold, out.keyframes)}};
            group.items.push_back(std::move(path));
        }
        if (first->fill) {
            lt::Fill paint{.opacity = keyed(fill_opacity, {}, out.keyframes), .color = keyed(fill, {}, out.keyframes),
                           .rule = first->fill_rule == mlibs::geom::FillRule::even_odd ? lt::FillRule::even_odd : lt::FillRule::non_zero};
            group.items.push_back(lt::Shape{.type = "fl", .kind = std::move(paint)});
        }
        if (first->stroke) {
            lt::Stroke paint{.opacity = keyed(stroke_opacity, {}, out.keyframes), .color = keyed(stroke, {}, out.keyframes), .style = {}};
            paint.style.width = keyed(width, {}, out.keyframes);
            paint.style.cap = first->stroke->cap == StrokeCap::round ? lt::LineCap::round : first->stroke->cap == StrokeCap::square ? lt::LineCap::square : lt::LineCap::butt;
            paint.style.join = first->stroke->join == StrokeJoin::miter ? lt::LineJoin::miter : first->stroke->join == StrokeJoin::bevel ? lt::LineJoin::bevel : lt::LineJoin::round;
            paint.style.miter_limit = first->stroke->miter_limit;
            group.items.push_back(lt::Shape{.type = "st", .kind = std::move(paint)});
        }
        lt::Transform identity;
        identity.anchor = lt::PositionProperty{.value = lt::Vector{0, 0}};
        identity.position = lt::PositionProperty{.value = lt::Vector{0, 0}};
        identity.scale = lt::VectorProperty{.value = lt::Vector{100, 100}};
        identity.rotation = lt::ScalarProperty{.value = 0.0};
        identity.opacity = lt::ScalarProperty{.value = 100.0};
        group.items.push_back(lt::Shape{.type = "tr", .kind = lt::ShapeTransform{std::move(identity)}});
        layer.kind = lt::ShapeLayer{{lt::Shape{.type = "gr", .name = course.id, .kind = std::move(group)}}};
        out.animation.layers.push_back(std::move(layer));
    }
    // Lottie draws its first layer on top; the parts' later ones are.
    std::ranges::reverse(out.animation.layers);
    if (options.background) {
        const Rgba& under = *options.background;
        const auto byte = [](float channel) { return static_cast<int>(std::lround(std::clamp(channel, 0.0f, 1.0f) * 255)); };
        lt::Layer solid;
        solid.type = 1;
        solid.name = "background";
        solid.index = static_cast<int>(out.animation.layers.size() + 1);
        solid.in_point = 0, solid.out_point = static_cast<double>(frames);
        solid.extra.members.push_back({"st", "0"});
        lt::Transform place;
        place.anchor = lt::PositionProperty{.value = lt::Vector{0, 0}};
        place.position = lt::PositionProperty{.value = lt::Vector{0, 0}};
        place.scale = lt::VectorProperty{.value = lt::Vector{100, 100}};
        place.rotation = lt::ScalarProperty{.value = 0.0};
        place.opacity = lt::ScalarProperty{.value = std::clamp(static_cast<double>(under.a), 0.0, 1.0) * 100};
        solid.transform = std::move(place);
        solid.kind = lt::SolidLayer{options.width, options.height,
                                    mlibs::geom::hex_text({under.r, under.g, under.b, 1},
                                                          mlibs::geom::HexAlpha::never)};
        out.animation.layers.push_back(std::move(solid));
    }
    out.bytes = lt::write(out.animation).size();
    return out;
}

}  // namespace hanim::lottie
