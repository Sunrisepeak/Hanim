// The recipe library (L6): entrances, exits, attention cues, idle loops and
// moves, each an ordinary program of relative property writes from the
// actual pose, the group opacity effect, the stroke's trim and the squash —
// what any object (or a part of it) takes from wherever it is.
module hanim.program;
import std;

namespace hanim::anim {
namespace {

constexpr double two_pi = 2 * std::numbers::pi;

// A recipe's options with its own defaults where unset, checked.
struct Timing {
    seconds duration;
    Ease easing;
    std::string part;
};
std::expected<Timing, ProgramFailure> timing(const RecipeOptions& options, double fallback, Ease ease, double divisions = 1) {
    const seconds duration = options.duration.value_or(seconds(fallback));
    const double length = duration.count();
    if (!std::isfinite(length) || length < 0 || (length > 0 && length < std::numeric_limits<double>::denorm_min() * divisions))
        return std::unexpected(ProgramFailure{ProgramError::invalid_time});
    const Ease chosen = options.easing.value_or(ease);
    if (!chosen.valid()) return std::unexpected(ProgramFailure{ProgramError::invalid_ease});
    return Timing{duration, chosen, options.part};
}
Program bad_value() { return invalid_program(ProgramFailure{ProgramError::animation}.because(MorphFailure{MorphError::invalid_property})); }
bool finite(double value) { return std::isfinite(value) && std::abs(value) < 1e12; }
bool finite(Vec2 value) { return finite(value.x) && finite(value.y); }
bool invertible(double value) { return std::isfinite(value) && std::abs(value) > 1e-9 && std::abs(value) < 1e9; }

// A pose written at once: the start of an entrance.
BoundAnimation at_once(const ObjectInput& object, PropertyTargets targets) { return to(object, std::move(targets)).duration(seconds(0)); }
// A timed relative change, faded from `from` to `to` (no fade when equal).
BoundAnimation change(const ObjectInput& object, PropertyTargets targets, const Timing& t, float from = 1, float to_opacity = 1) {
    auto animation = to(object, std::move(targets)).duration(t.duration).easing(t.easing);
    if (from != to_opacity) animation = animation.with_effect(fx::opacity(from, to_opacity));
    return animation;
}

// An entrance: the pose `start` at once, then back to where it was, fading in.
Program enter(const ObjectInput& object, const Timing& t, PropertyTargets start, PropertyTargets back) {
    start.part = t.part;
    back.part = t.part;
    return sequence({Program(at_once(object, std::move(start))), Program(change(object, std::move(back), t, 0, 1))});
}
// An exit: to `away`, fading out.
Program leave(const ObjectInput& object, const Timing& t, PropertyTargets away) {
    away.part = t.part;
    return change(object, std::move(away), t, 1, 0);
}
PropertyTargets offset(Vec2 by) { return {.offset = by}; }
PropertyTargets scaled(Vec2 by) { return {.scale_factor = by}; }
PropertyTargets turned(double by) { return {.rotation_offset = by}; }
// Nothing moved: a layer of nothing, added to where it is, so that another step may move it meanwhile.
PropertyTargets still() { return {.offset = Vec2{0, 0}, .blend = Blend::add}; }

// A pose relative to rest as the relative writes that reach it: only what
// the pose changes (nothing: the still pose, an opacity-only course).
PropertyTargets targets_of(const PresencePose& pose) {
    PropertyTargets out;
    if (pose.offset != Vec2{0, 0}) out.offset = pose.offset;
    if (pose.scale != Vec2{1, 1}) out.scale_factor = pose.scale;
    if (pose.rotation != 0) out.rotation_offset = pose.rotation;
    if (!out.offset && !out.scale_factor && !out.rotation_offset) return still();
    return out;
}
// The writes that come back from it.
PropertyTargets back_of(const PresencePose& pose) {
    PropertyTargets out;
    if (pose.offset != Vec2{0, 0}) out.offset = Vec2{-pose.offset.x, -pose.offset.y};
    if (pose.scale != Vec2{1, 1}) out.scale_factor = Vec2{1 / pose.scale.x, 1 / pose.scale.y};
    if (pose.rotation != 0) out.rotation_offset = -pose.rotation;
    if (!out.offset && !out.scale_factor && !out.rotation_offset) return still();
    return out;
}

// Why hanim.core gives no such course, as a program says it.
Program refused(PresenceError error) {
    switch (error) {
    case PresenceError::invalid_time: return invalid_program(ProgramFailure{ProgramError::invalid_time});
    case PresenceError::invalid_ease: return invalid_program(ProgramFailure{ProgramError::invalid_ease});
    default: return bad_value();
    }
}

// A course of hanim.core's played on an object: the one definition of every
// entrance and exit (the UI's transitions play the same courses).
Program play_presence(const ObjectInput& object, std::string_view name, const PresenceOptions& values, const RecipeOptions& options) {
    PresenceOptions chosen = values;
    chosen.duration = options.duration;
    chosen.ease = options.easing;
    const auto made = presence(name, chosen);
    if (!made) return refused(made.error());
    const Presence& c = *made;
    const Timing t{c.duration, c.ease, options.part};
    if (c.writes) {
        const PartTarget target = part(object, t.part);
        if (c.kind == PresenceKind::exit) return to(target, ch::trim_start = 1.0).duration(t.duration).easing(t.easing);
        return sequence({Program(to(target, ch::trim_end = 0.0).duration(seconds(0))),
                         Program(to(target, ch::trim_end = 1.0).duration(t.duration).easing(t.easing))});
    }
    if (c.drop > 0) {
        PropertyTargets above = offset({0, -c.drop});
        above.part = t.part;
        return sequence({Program(at_once(object, std::move(above))), drop(part(object, t.part), {0, c.drop}, {.duration = t.duration})});
    }
    if (c.kind == PresenceKind::enter) return enter(object, t, targets_of(c.away), back_of(c.away));
    return leave(object, t, targets_of(c.away));
}

}  // namespace

// ── Entrances ── (hanim.core's courses: their poses, paces and fades are defined there)

Program fade_in(ObjectInput object, RecipeOptions options) { return play_presence(object, "fade_in", {}, options); }
Program rise_in(ObjectInput object, double distance, RecipeOptions options) { return play_presence(object, "rise_in", {.distance = distance}, options); }
Program sink_in(ObjectInput object, double distance, RecipeOptions options) { return play_presence(object, "sink_in", {.distance = distance}, options); }
Program slide_in(ObjectInput object, Vec2 from, RecipeOptions options) { return play_presence(object, "slide_in", {.offset = from}, options); }
Program settle_in(ObjectInput object, double scale, RecipeOptions options) { return play_presence(object, "settle_in", {.scale = scale}, options); }
Program pop_in(ObjectInput object, RecipeOptions options) { return play_presence(object, "pop_in", {}, options); }
Program zoom_in(ObjectInput object, RecipeOptions options) { return play_presence(object, "zoom_in", {}, options); }
Program spin_in(ObjectInput object, double radians, RecipeOptions options) { return play_presence(object, "spin_in", {.radians = radians}, options); }
Program unfold_in(ObjectInput object, RecipeOptions options) { return play_presence(object, "unfold_in", {}, options); }
Program turn_through(PartTarget target, std::span<const Rotation> keys, seconds duration, const ch::Channel<Rotation>& channel) {
    if (keys.empty() || !std::isfinite(duration.count()) || duration.count() < 0) return invalid_program(ProgramFailure{ProgramError::invalid_time});
    const RotationCourse course = RotationCourse::through(keys, duration);
    const auto kept = course.keys();
    const auto write = [&](std::size_t key, std::optional<std::array<Rotation, 2>> controls) {
        PropertyTargets targets;
        targets.part = target.part;
        targets.values = {channel.value(kept[key])};
        targets.values.front().controls = controls;
        return to(target.object, std::move(targets));
    };
    std::vector<Program> steps{Program(write(0, std::nullopt).duration(seconds(0)))};
    const seconds each(kept.size() > 1 ? duration.count() / static_cast<double>(kept.size() - 1) : 0.0);
    for (std::size_t key = 1; key < kept.size(); ++key) steps.push_back(Program(write(key, course.controls(key - 1)).duration(each).easing(ease::linear)));
    return sequence(std::span<const Program>(steps));
}

Program write_in(ObjectInput object, RecipeOptions options) { return play_presence(object, "write_in", {}, options); }
Program drop_in(ObjectInput object, double height, RecipeOptions options) { return play_presence(object, "drop_in", {.height = height}, options); }

// ── Exits ──

Program fade_out(ObjectInput object, RecipeOptions options) { return play_presence(object, "fade_out", {}, options); }
Program rise_out(ObjectInput object, double distance, RecipeOptions options) { return play_presence(object, "rise_out", {.distance = distance}, options); }
Program sink_out(ObjectInput object, double distance, RecipeOptions options) { return play_presence(object, "sink_out", {.distance = distance}, options); }
Program slide_out(ObjectInput object, Vec2 to_offset, RecipeOptions options) { return play_presence(object, "slide_out", {.offset = to_offset}, options); }
Program settle_out(ObjectInput object, double scale, RecipeOptions options) { return play_presence(object, "settle_out", {.scale = scale}, options); }
Program pop_out(ObjectInput object, RecipeOptions options) { return play_presence(object, "pop_out", {}, options); }
Program zoom_out(ObjectInput object, RecipeOptions options) { return play_presence(object, "zoom_out", {}, options); }
Program spin_out(ObjectInput object, double radians, RecipeOptions options) { return play_presence(object, "spin_out", {.radians = radians}, options); }
Program fold_out(ObjectInput object, RecipeOptions options) { return play_presence(object, "fold_out", {}, options); }
Program unwrite(ObjectInput object, RecipeOptions options) { return play_presence(object, "unwrite", {}, options); }

// ── Attention ── (hanim.core's cues: their legs, paces and eases are defined there)

namespace {

// From one pose to the next as the relative writes that make the step: only what changes.
PropertyTargets step_of(const PresencePose& from, const PresencePose& to) {
    PropertyTargets out;
    if (to.offset != from.offset) out.offset = Vec2{to.offset.x - from.offset.x, to.offset.y - from.offset.y};
    if (to.scale != from.scale) out.scale_factor = Vec2{to.scale.x / from.scale.x, to.scale.y / from.scale.y};
    if (to.rotation != from.rotation) out.rotation_offset = to.rotation - from.rotation;
    return out;
}

// A cue played on an object, a step a leg (a loop's: one round of it).
Program play_cue(const ObjectInput& object, std::string_view name, CueOptions values, const RecipeOptions& options) {
    values.duration = options.duration;
    values.ease = options.easing;
    const auto made = cue(name, values);
    if (!made) return refused(made.error());
    const seconds round = made->duration / static_cast<double>(made->rounds);
    // Its shortest leg still a length of time.
    const double shortest = std::ranges::min(std::span(made->legs).first(made->count), {}, &CueLeg::share).share;
    if (round.count() > 0 && round.count() < std::numeric_limits<double>::denorm_min() / shortest) return invalid_program(ProgramFailure{ProgramError::invalid_time});
    std::vector<Program> steps;
    for (std::uint32_t turn = 0; turn < made->rounds; ++turn) {
        PresencePose was;
        double seen = 1;
        for (const CueLeg& leg : std::span(made->legs).first(made->count)) {
            const seconds lasts = round * leg.share;
            PropertyTargets targets = step_of(was, leg.pose);
            targets.part = options.part;
            const bool moves = targets.offset || targets.scale_factor || targets.rotation_offset, fades = leg.opacity != seen;
            if (!moves && !fades) {
                steps.push_back(wait(lasts));
            } else {
                if (!moves) targets.offset = Vec2{0, 0};
                auto animation = to(object, std::move(targets)).duration(lasts).easing(leg.ease);
                if (fades) animation = animation.with_effect(fx::opacity(static_cast<float>(seen), static_cast<float>(leg.opacity)));
                steps.push_back(std::move(animation));
            }
            was = leg.pose, seen = leg.opacity;
        }
    }
    return sequence(std::span<const Program>(steps));
}

// Whether a step there and back can be written: twice an amount, and one over a factor, still numbers.
bool can_double(double value) { return std::isfinite(value) && std::abs(value) <= std::numeric_limits<double>::max() / 2; }
bool can_invert(double value) { return std::isfinite(value) && std::abs(value) > 1.0 / std::numeric_limits<double>::max(); }

}  // namespace

Program pulse(ObjectInput object, Vec2 factor, RecipeOptions options) {
    return can_invert(factor.x) && can_invert(factor.y) ? play_cue(object, "pulse", {.scale = factor}, options) : bad_value();
}
Program shake(ObjectInput object, Vec2 amplitude, RecipeOptions options) {
    return can_double(amplitude.x) && can_double(amplitude.y) ? play_cue(object, "shake", {.offset = amplitude}, options) : bad_value();
}
Program wobble(ObjectInput object, double radians, RecipeOptions options) {
    return can_double(radians) ? play_cue(object, "wobble", {.radians = radians}, options) : bad_value();
}
Program bounce(ObjectInput object, double height, RecipeOptions options) {
    return finite(height) ? play_cue(object, "bounce", {.distance = height}, options) : bad_value();
}
Program flash(ObjectInput object, int times, RecipeOptions options) {
    return times >= 1 && times <= 100 ? play_cue(object, "flash", {.times = static_cast<std::uint32_t>(times)}, options) : bad_value();
}
Program heartbeat(ObjectInput object, double factor, RecipeOptions options) {
    return invertible(factor) ? play_cue(object, "heartbeat", {.scale = Vec2{factor, factor}}, options) : bad_value();
}
Program rubber_band(ObjectInput object, RecipeOptions options) { return play_cue(object, "rubber_band", {}, options); }
Program swing(ObjectInput object, double radians, RecipeOptions options) {
    return finite(radians) ? play_cue(object, "swing", {.radians = radians}, options) : bad_value();
}
Program tada(ObjectInput object, RecipeOptions options) { return play_cue(object, "tada", {}, options); }
Program nudge(ObjectInput object, Vec2 by, RecipeOptions options) {
    return finite(by) ? play_cue(object, "nudge", {.offset = by}, options) : bad_value();
}

Program turn(ObjectInput object, double radians, RecipeOptions options) {
    auto t = timing(options, .35, ease::standard);
    if (!t) return invalid_program(t.error());
    if (!finite(radians)) return bad_value();
    auto targets = turned(radians);
    targets.part = t->part;
    return change(object, std::move(targets), *t);
}

// ── Idle loops ──

namespace {
std::optional<ProgramFailure> invalid_loop(seconds period, double count) {
    if (!std::isfinite(period.count()) || period.count() <= 0) return ProgramFailure{ProgramError::invalid_time};
    if (!(count >= 1)) return ProgramFailure{ProgramError::invalid_time};
    return {};
}
}  // namespace
namespace {
Program play_loop(const ObjectInput& object, std::string_view name, CueOptions values, seconds period, double count, RecipeOptions options) {
    if (auto e = invalid_loop(period, count)) return invalid_program(*e);
    options.duration = period;
    return loop(play_cue(object, name, std::move(values), options), count);
}
}  // namespace
Program bob(ObjectInput object, double amplitude, seconds period, double count, RecipeOptions options) {
    return finite(amplitude) ? play_loop(object, "bob", {.distance = amplitude}, period, count, std::move(options)) : bad_value();
}
Program breathe(ObjectInput object, double factor, seconds period, double count, RecipeOptions options) {
    return invertible(factor) ? play_loop(object, "breathe", {.scale = Vec2{factor, factor}}, period, count, std::move(options)) : bad_value();
}
Program spin(ObjectInput object, seconds period, double count, RecipeOptions options) { return play_loop(object, "spin", {}, period, count, std::move(options)); }
Program sway(ObjectInput object, double radians, seconds period, double count, RecipeOptions options) {
    return finite(radians) ? play_loop(object, "sway", {.radians = radians}, period, count, std::move(options)) : bad_value();
}
Program blink(ObjectInput object, seconds period, double count, RecipeOptions options) { return play_loop(object, "blink", {}, period, count, std::move(options)); }
Program orbit(ObjectInput object, double radius, seconds period, double count, RecipeOptions options) {
    if (auto e = invalid_loop(period, count)) return invalid_program(*e);
    auto t = timing({.duration = period, .easing = options.easing, .part = options.part}, period.count(), ease::linear);
    if (!t) return invalid_program(t.error());
    if (!finite(radius) || radius <= 0) return bad_value();
    // A circle through where it is, about the point `radius` above it, clockwise on the screen.
    const double k = radius * .5522847498307936, r = radius;
    MotionPath circle;
    circle.move_to({0, 0}).cubic_to({k, 0}, {r, -r + k}, {r, -r}).cubic_to({r, -r - k}, {k, -2 * r}, {0, -2 * r})
        .cubic_to({-k, -2 * r}, {-r, -r - k}, {-r, -r}).cubic_to({-r, -r + k}, {-k, 0}, {0, 0});
    return loop(Program(follow_path(object, std::move(circle), {.part = t->part}).duration(period).easing(t->easing)), count);
}
// ── Moves ──

Program arc_to(ObjectInput object, Vec2 target, double bend, RecipeOptions options) {
    auto t = timing(options, .6, ease::in_out_cubic);
    if (!t) return invalid_program(t.error());
    if (!finite(target) || !finite(bend)) return bad_value();
    return to(object, {.position = target, .part = t->part}).duration(t->duration).easing(t->easing).with_effect(fx::translation_path(PointPath::bend(bend)));
}
Program swap(ObjectInput a, ObjectInput b, Vec2 a_to_b, double bend, RecipeOptions options) {
    auto t = timing(options, .6, ease::in_out_cubic);
    if (!t) return invalid_program(t.error());
    if (!finite(a_to_b) || !finite(bend)) return bad_value();
    // Both bend the same way along their own way: they pass each other on either side.
    return parallel({Program(to(a, {.offset = a_to_b, .part = t->part}).duration(t->duration).easing(t->easing).with_effect(fx::translation_path(PointPath::bend(bend)))),
                     Program(to(b, {.offset = Vec2{-a_to_b.x, -a_to_b.y}, .part = t->part}).duration(t->duration).easing(t->easing)
                                 .with_effect(fx::translation_path(PointPath::bend(bend))))});
}
Program reorder(std::span<const ObjectInput> objects, std::span<const Vec2> offsets, seconds step, RecipeOptions options) {
    auto t = timing(options, .5, ease::in_out_cubic);
    if (!t) return invalid_program(t.error());
    if (objects.empty() || objects.size() != offsets.size() || !std::isfinite(step.count()) || step.count() < 0) return bad_value();
    std::vector<Program> moves;
    for (std::size_t k = 0; k < objects.size(); ++k) {
        if (!finite(offsets[k])) return bad_value();
        moves.push_back(to(objects[k], {.offset = offsets[k], .part = t->part}).duration(t->duration).easing(t->easing).with_effect(fx::translation_path(PointPath::bend(.15))));
    }
    return stagger(step, std::span<const Program>(moves));
}

// ── Pixels ──

namespace {
// One pixel's flight: its part, where it goes (relative), how far it turns,
// when it starts (a fraction of the spread: 0 the nearest, 1 the farthest), its ink.
struct Flight {
    std::string id;
    Vec2        away;
    double      turn = 0;
    double      reach = 0;
    Rgba        color;
};
std::expected<std::vector<Flight>, Program> flights(const PixelGrid& grid, const ScatterOptions& options) {
    if (!finite(options.distance) || options.distance < 0 || !finite(options.spin) || !std::isfinite(options.spread) || options.spread < 0 ||
        options.spread >= 1 || (options.from && !finite(*options.from)) || !(std::isfinite(grid.cell) && grid.cell > 0))
        return std::unexpected(bad_value());
    const auto cells = pixel_cells(grid);
    if (!cells) return std::unexpected(bad_value());
    const auto centre_of = [&](const PixelCell& cell) { return Vec2{(cell.x + .5) * grid.cell, (cell.y + .5) * grid.cell}; };
    Vec2 from{};
    if (options.from) from = *options.from;
    else if (!cells->empty()) {
        Vec2 low{1e300, 1e300}, high{-1e300, -1e300};
        for (const PixelCell& cell : *cells) {
            const Vec2 c = centre_of(cell);
            low = {std::min(low.x, c.x), std::min(low.y, c.y)};
            high = {std::max(high.x, c.x), std::max(high.y, c.y)};
        }
        from = {(low.x + high.x) / 2, (low.y + high.y) / 2};
    }
    // The reach: 0 the nearest, 1 the farthest — so the whole flight takes the duration asked for.
    double nearest = 1e300, farthest = 0;
    for (const PixelCell& cell : *cells) {
        const double across = centre_of(cell).x - from.x, down = centre_of(cell).y - from.y, distance = dm::sqrt(across * across + down * down);
        nearest = std::min(nearest, distance);
        farthest = std::max(farthest, distance);
    }
    std::vector<Flight> out;
    out.reserve(cells->size());
    for (const PixelCell& cell : *cells) {
        // Three numbers of the pixel's own, from the seed and where it is.
        const std::uint64_t key = mlibs::math::mix64(options.seed ^ mlibs::math::mix64((static_cast<std::uint64_t>(cell.y) << 32) | static_cast<std::uint32_t>(cell.x)));
        const double wander = mlibs::math::unit24(key), length = mlibs::math::unit24(mlibs::math::mix64(key)),
                     twist = mlibs::math::unit24(mlibs::math::mix64(key ^ mlibs::math::golden));
        const Vec2 c = centre_of(cell);
        const double dx = c.x - from.x, dy = c.y - from.y, near = dm::sqrt(dx * dx + dy * dy);
        const double heading = (near > 1e-9 ? dm::atan2(dy, dx) : wander * two_pi) + (wander - .5) * .9;
        const double far = options.distance * (.6 + .8 * length);
        out.push_back({pixel_id(cell.x, cell.y), {dm::cos(heading) * far, dm::sin(heading) * far}, options.spin * (2 * twist - 1),
                       farthest > nearest ? (near - nearest) / (farthest - nearest) : 0, grid.inks[cell.ink].color});
    }
    return out;
}
Rgba clear(Rgba color) { return {color.r, color.g, color.b, 0}; }
}  // namespace

Program scatter_out(ObjectInput object, const PixelGrid& grid, ScatterOptions options, RecipeOptions recipe) {
    auto t = timing(recipe, .9, ease::out_cubic, 2);
    if (!t) return invalid_program(t.error());
    auto made = flights(grid, options);
    if (!made) return made.error();
    const seconds flight = t->duration * (1 - options.spread);
    std::vector<Program> each;
    each.reserve(made->size());
    for (const Flight& f : *made)
        each.push_back(delay(t->duration * (options.spread * f.reach),
                             to(object, {.offset = f.away, .fill = clear(f.color), .part = f.id, .rotation_offset = f.turn}).duration(flight).easing(t->easing)));
    return parallel(std::span<const Program>(each));
}

Program assemble_in(ObjectInput object, const PixelGrid& grid, ScatterOptions options, RecipeOptions recipe) {
    auto t = timing(recipe, .9, ease::out_cubic, 2);
    if (!t) return invalid_program(t.error());
    auto made = flights(grid, options);
    if (!made) return made.error();
    const seconds flight = t->duration * (1 - options.spread);
    PropertySet away;
    std::vector<Program> back;
    away.reserve(made->size());
    back.reserve(made->size());
    for (const Flight& f : *made) {
        away.push_back({.offset = f.away, .fill = clear(f.color), .part = f.id, .rotation_offset = f.turn});
        back.push_back(delay(t->duration * (options.spread * (1 - f.reach)),
                             to(object, {.offset = Vec2{-f.away.x, -f.away.y}, .fill = f.color, .part = f.id, .rotation_offset = -f.turn})
                                 .duration(flight)
                                 .easing(t->easing)));
    }
    return sequence({Program(to(object, std::move(away)).duration(seconds(0))), parallel(std::span<const Program>(back))});
}

namespace {
using enum RecipeKind;
constexpr std::array catalogue{
    RecipeInfo{"fade_in", entrance},
    RecipeInfo{"rise_in", entrance, RecipeParam::number, "distance", 24},
    RecipeInfo{"sink_in", entrance, RecipeParam::number, "distance", 24},
    RecipeInfo{"slide_in", entrance, RecipeParam::pair, "from", 0, {-40, 0}},
    RecipeInfo{"settle_in", entrance, RecipeParam::number, "scale", .96},
    RecipeInfo{"pop_in", entrance},
    RecipeInfo{"zoom_in", entrance},
    RecipeInfo{"spin_in", entrance, RecipeParam::angle, "degrees", -1.2},
    RecipeInfo{"unfold_in", entrance},
    RecipeInfo{"write_in", entrance},
    RecipeInfo{"drop_in", entrance, RecipeParam::number, "height", 160},
    RecipeInfo{"fade_out", exit},
    RecipeInfo{"rise_out", exit, RecipeParam::number, "distance", 24},
    RecipeInfo{"sink_out", exit, RecipeParam::number, "distance", 24},
    RecipeInfo{"slide_out", exit, RecipeParam::pair, "to", 0, {40, 0}},
    RecipeInfo{"settle_out", exit, RecipeParam::number, "scale", .96},
    RecipeInfo{"pop_out", exit},
    RecipeInfo{"zoom_out", exit},
    RecipeInfo{"spin_out", exit, RecipeParam::angle, "degrees", 1.2},
    RecipeInfo{"fold_out", exit},
    RecipeInfo{"unwrite", exit},
    RecipeInfo{"pulse", attention, RecipeParam::pair, "factor", 0, {1.08, 1.08}},
    RecipeInfo{"shake", attention, RecipeParam::pair, "amplitude", 0, {8, 0}},
    RecipeInfo{"wobble", attention, RecipeParam::angle, "degrees", .12},
    RecipeInfo{"bounce", attention, RecipeParam::number, "height", 28},
    RecipeInfo{"flash", attention, RecipeParam::times, "times", 2},
    RecipeInfo{"heartbeat", attention, RecipeParam::number, "scale", 1.15},
    RecipeInfo{"rubber_band", attention},
    RecipeInfo{"swing", attention, RecipeParam::angle, "degrees", .26},
    RecipeInfo{"tada", attention},
    RecipeInfo{"nudge", attention, RecipeParam::pair, "by", 0, {8, 0}},
    RecipeInfo{"bob", loop, RecipeParam::number, "amplitude", 6, {}, 2.4},
    RecipeInfo{"breathe", loop, RecipeParam::number, "scale", 1.04, {}, 3},
    RecipeInfo{"spin", loop, RecipeParam::none, {}, 0, {}, 1.2},
    RecipeInfo{"sway", loop, RecipeParam::angle, "degrees", .08, {}, 2.4},
    RecipeInfo{"orbit", loop, RecipeParam::number, "radius", 16, {}, 2},
    RecipeInfo{"blink", loop, RecipeParam::none, {}, 0, {}, 1},
    RecipeInfo{"turn", move, RecipeParam::angle, "degrees", std::numbers::pi / 2},
};
}  // namespace

std::span<const RecipeInfo> recipes() noexcept { return catalogue; }

const RecipeInfo* find_recipe(std::string_view name) noexcept {
    const auto found = std::ranges::find(catalogue, name, &RecipeInfo::name);
    return found == catalogue.end() ? nullptr : &*found;
}

std::optional<Program> recipe(std::string_view name, ObjectInput object, RecipeValue value, RecipeOptions options) {
    const RecipeInfo* info = find_recipe(name);
    if (!info) return std::nullopt;
    const double n = value.number.value_or(info->number);
    const Vec2 v = value.vector.value_or(info->vector);
    const seconds period = value.period.value_or(seconds(info->period));
    const double count = value.count;
    auto o = std::move(object);
    if (name == "fade_in") return fade_in(std::move(o), options);
    if (name == "rise_in") return rise_in(std::move(o), n, options);
    if (name == "sink_in") return sink_in(std::move(o), n, options);
    if (name == "slide_in") return slide_in(std::move(o), v, options);
    if (name == "settle_in") return settle_in(std::move(o), n, options);
    if (name == "pop_in") return pop_in(std::move(o), options);
    if (name == "zoom_in") return zoom_in(std::move(o), options);
    if (name == "spin_in") return spin_in(std::move(o), n, options);
    if (name == "unfold_in") return unfold_in(std::move(o), options);
    if (name == "write_in") return write_in(std::move(o), options);
    if (name == "drop_in") return drop_in(std::move(o), n, options);
    if (name == "fade_out") return fade_out(std::move(o), options);
    if (name == "rise_out") return rise_out(std::move(o), n, options);
    if (name == "sink_out") return sink_out(std::move(o), n, options);
    if (name == "slide_out") return slide_out(std::move(o), v, options);
    if (name == "settle_out") return settle_out(std::move(o), n, options);
    if (name == "pop_out") return pop_out(std::move(o), options);
    if (name == "zoom_out") return zoom_out(std::move(o), options);
    if (name == "spin_out") return spin_out(std::move(o), n, options);
    if (name == "fold_out") return fold_out(std::move(o), options);
    if (name == "unwrite") return unwrite(std::move(o), options);
    if (name == "pulse") return pulse(std::move(o), v, options);
    if (name == "shake") return shake(std::move(o), v, options);
    if (name == "wobble") return wobble(std::move(o), n, options);
    if (name == "bounce") return bounce(std::move(o), n, options);
    if (name == "flash") return flash(std::move(o), static_cast<int>(n), options);
    if (name == "heartbeat") return heartbeat(std::move(o), n, options);
    if (name == "rubber_band") return rubber_band(std::move(o), options);
    if (name == "swing") return swing(std::move(o), n, options);
    if (name == "tada") return tada(std::move(o), options);
    if (name == "nudge") return nudge(std::move(o), v, options);
    if (name == "bob") return bob(std::move(o), n, period, count, options);
    if (name == "breathe") return breathe(std::move(o), n, period, count, options);
    if (name == "spin") return spin(std::move(o), period, count, options);
    if (name == "sway") return sway(std::move(o), n, period, count, options);
    if (name == "orbit") return orbit(std::move(o), n, period, count, options);
    if (name == "blink") return blink(std::move(o), period, count, options);
    if (name == "turn") return turn(std::move(o), n, options);
    return std::nullopt;
}

}  // namespace hanim::anim
