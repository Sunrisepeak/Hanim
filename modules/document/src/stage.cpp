// What is of the stage and not of one object (hanim.document's Stage): the view of the plane, particles, time turned
// back — and a moment recorded.
module hanim.document;

import std;
import mlibs.geom;
import mlibs.math;

namespace hanim::document {

namespace {

void collect(const StepSpec& step, std::vector<const StepSpec*>& out) {
    if (step.kind == StepKind::view_to || step.kind == StepKind::rewind) out.push_back(&step);
    for (const auto& item : step.items) collect(item, out);
}

mlibs::geom::Point point_of(Vec2 at) { return {static_cast<float>(at.x), static_cast<float>(at.y)}; }
mlibs::geom::Color colour_of(const Rgba& colour) { return {colour.r, colour.g, colour.b, colour.a}; }

// Where an object's root stands in a frame of its track.
Vec2 place_of(const FrameView& frame) { return frame.parts.empty() ? Vec2{} : Vec2{frame.parts.front().local.tx, frame.parts.front().local.ty}; }

}  // namespace

double seen_of(const FrameView& frame) {
    const auto value = frame.value(0, object_opacity.id);
    return value ? std::clamp((*value)[0], 0.0, 1.0) : 1.0;
}

Stage::Pose Stage::View::value(double time) const noexcept {
    const double part = duration > 0 ? ease(std::clamp((time - start) / duration, 0.0, 1.0)) : 1.0;
    // A zoom is a factor: halfway from 1 to 4 is 2.
    return {{from.at.x + (to.at.x - from.at.x) * part, from.at.y + (to.at.y - from.at.y) * part}, from.zoom * dm::exp(dm::log(to.zoom / from.zoom) * part),
            from.turn + (to.turn - from.turn) * part};
}

Stage::Pose Stage::pose(double time) const noexcept {
    Pose now{.at = middle_};
    for (const View& view : views_)
        if (time >= view.start) now = view.value(time);
    return now;
}

mlibs::geom::Affine Stage::view(double time) const noexcept {
    using mlibs::geom::Affine;
    const Pose now = pose(time);
    const auto zoom = static_cast<float>(now.zoom);
    return Affine::translate(static_cast<float>(middle_.x), static_cast<float>(middle_.y)) * Affine::scale(zoom, zoom) *
           Affine::rotation(static_cast<float>(dm::cos(now.turn)), static_cast<float>(-dm::sin(now.turn))) *
           Affine::translate(static_cast<float>(-now.at.x), static_cast<float>(-now.at.y));
}

double Stage::turned_back(double time) const noexcept {
    double at = time;
    for (const Rewind& rewind : rewinds_) {
        if (time < rewind.start) break;
        const double part = rewind.duration > 0 ? rewind.ease(std::clamp((time - rewind.start) / rewind.duration, 0.0, 1.0)) : 1.0;
        at = rewind.from + (rewind.to - rewind.from) * part;
    }
    return at;
}

std::expected<Stage, Problems> Stage::of(const Document& document, std::span<const ObjectRef> refs, const PreparedProgram& plan, Engine& engine,
                                         PlaybackRef playback, const Seek& seek, const Sights& sights) {
    Stage out;
    Problems problems;
    out.cast = Cast::of(document, refs, plan);
    out.middle_ = {document.width / 2, document.height / 2};
    for (const ObjectSpec& object : document.objects) {
        out.pinned_.push_back(object.pinned);
        out.unpainted_.push_back(object.shape.kind != ShapeKind::picture && !object.fill && !object.stroke);
    }
    out.insides_ = document.insides;
    const auto marker = [&](const std::string& name, const std::string& where) {
        const auto found = std::ranges::find(plan.markers(), name, &ProgramMarker::name);
        if (found == plan.markers().end()) problems.push_back({where, std::format("no marker `{}` in the program", name)});
        return found == plan.markers().end() ? 0.0 : found->time.count();
    };
    // The view's courses and the rewinds, by the time each step begins.
    std::vector<const StepSpec*> steps;
    collect(document.program, steps);
    std::vector<std::pair<double, const StepSpec*>> timed;
    for (const StepSpec* step : steps)
        for (const ProgramNodeInfo& node : plan.nodes())
            if (node.label == step->where) timed.emplace_back(node.start.count(), step);
    std::ranges::stable_sort(timed, {}, &std::pair<double, const StepSpec*>::first);
    for (const auto& [start, step] : timed) {
        const Ease easing = step->ease.value_or(ease::in_out_cubic);
        if (step->kind == StepKind::view_to)
            out.views_.push_back({start, step->duration.value_or(seconds(1.5)).count(), easing, out.pose(start), {step->vector, step->radius, step->number}});
        else
            out.rewinds_.push_back({start, step->duration.value_or(seconds(2)).count(), out.turned_back(start), step->name.empty() ? step->from : marker(step->name, step->where + "/to"), easing});
    }
    // The fills between colours: an object's own, from a morph on its target's — a colour alone is a gradient of one.
    const auto index_of = [&](const std::string& id) {
        return static_cast<std::size_t>(std::ranges::find(document.objects, id, &ObjectSpec::id) - document.objects.begin());
    };
    std::map<std::string, std::string> into;  // a morph's pointer → what it morphs into
    const auto morphed = [&](this const auto& self, const StepSpec& step) -> void {
        if (step.kind == StepKind::morph) into[step.where] = step.into;
        for (const auto& item : step.items) self(item);
    };
    morphed(document.program);
    const auto filled = [](const ObjectSpec& object) {
        const Rgba colour = object.fill.value_or(Rgba{0, 0, 0, 0});
        return object.gradient.value_or(GradientSpec{.from = {0, 0}, .to = {1, 0}, .stops = {{0, colour}, {1, colour}}});
    };
    const auto stroked = [](const ObjectSpec& object) {
        const Rgba colour = object.stroke ? object.stroke->color : Rgba{0, 0, 0, 0};
        return object.stroke_gradient.value_or(GradientSpec{.from = {0, 0}, .to = {1, 0}, .stops = {{0, colour}, {1, colour}}});
    };
    for (std::size_t index = 0; index < out.cast.track_of.size(); ++index) {
        if (!out.cast.track_of[index]) continue;
        const auto& track = plan.tracks()[*out.cast.track_of[index]];
        const ObjectSpec* now = &document.objects[index];
        for (std::size_t segment = track.first_segment; segment < track.first_segment + track.segment_count; ++segment) {
            const ObjectSpec* next = now;
            for (std::size_t node = plan.segments()[segment].node; node != invalid_program_index; node = plan.nodes()[node].parent)
                if (const auto found = into.find(plan.nodes()[node].label); found != into.end()) {
                    next = &document.objects[index_of(found->second)];
                    break;
                }
            if (document.objects[index].fill && (now->gradient || next->gradient)) out.fills_[segment] = {filled(*now), filled(*next)};
            if (document.objects[index].stroke && (now->stroke_gradient || next->stroke_gradient)) out.strokes_[segment] = {stroked(*now), stroked(*next)};
            now = next;
        }
    }
    // An object a step begins to move once time turns back goes on; the others go back with it.
    if (!out.rewinds_.empty()) {
        out.goes_on_.assign(document.objects.size(), 0);
        for (std::size_t index = 0; index < out.cast.track_of.size(); ++index)
            if (out.cast.track_of[index]) {
                const auto& track = plan.tracks()[*out.cast.track_of[index]];
                const auto& last = plan.segments()[track.first_segment + track.segment_count - 1];
                out.goes_on_[index] = last.start.count() >= out.rewinds_.front().start;
            }
    }
    // What is found from others (a document whose reader said so), before anything asks where something is.
    if (document.linking && problems.empty()) {
        auto made = document.linking({document, plan, engine, playback, out, seek, sights});
        if (!made) return std::unexpected(std::move(made.error()));
        out.linked_ = std::move(*made);
    }
    std::optional<double> at;  // where the playback is, for what is asked through the stage
    for (std::size_t index = 0; index < document.emitters.size(); ++index) {
        const EmitterSpec& spec = document.emitters[index];
        const std::string where = std::format("/emitters/{}", index);
        Source source{.spec = spec};
        if (!spec.marker.empty()) source.spec.emitter.start += marker(spec.marker, where + "/start");
        if (!spec.under.empty()) source.under = index_of(spec.under);
        if (!spec.on.empty()) {
            const std::size_t carrier = index_of(spec.on);
            if (!out.cast.track_of[carrier]) {
                source.stands = document.objects[carrier].at;
            } else {
                // Where it is when each grain is born is found as grains are drawn (`born_at`), and kept for as long as a
                // grain born then can live: as many places as that, however long the program.
                source.carrier = carrier;
                const Emitter& emitter = source.spec.emitter;
                source.last_step = std::floor(plan.duration().count() * source.rate + 1);
                const double longest = emitter.life + std::abs(emitter.life_spread);
                source.carried.assign(static_cast<std::size_t>(std::ceil(longest * source.rate)) + 4, {-1, {}});
            }
        }
        out.sources_.push_back(std::move(source));
    }
    if (!problems.empty()) return std::unexpected(std::move(problems));
    return out;
}

std::expected<Vec2, std::string> Stage::born_at(Engine& engine, PlaybackRef playback, const Source& source, double time, const Seek& seek, std::optional<double>& at) const {
    const double place = std::clamp(time * source.rate, 0.0, source.last_step);
    const auto before = static_cast<std::int64_t>(place);
    std::array<Vec2, 2> ends;
    for (std::int64_t side = 0; side < 2; ++side) {
        const std::int64_t step = std::min(before + side, static_cast<std::int64_t>(std::min(source.last_step, 9e18)));
        auto& kept = source.carried[static_cast<std::size_t>(step) % source.carried.size()];
        if (kept.first != step) {
            const auto found = frame(engine, playback, *source.carrier, static_cast<double>(step) / source.rate, seek, at);
            if (!found) return std::unexpected(found.error());
            kept = {step, place_of(found->geometry)};
        }
        ends[static_cast<std::size_t>(side)] = kept.second;
    }
    const double part = place - static_cast<double>(before);
    return Vec2{ends[0].x + (ends[1].x - ends[0].x) * part, ends[0].y + (ends[1].y - ends[0].y) * part};
}

std::expected<void, std::string> Stage::draw(Engine& engine, PlaybackRef playback, const Source& source, double time, const Seek& seek, std::optional<double>& at,
                                             mrender::DisplayList& list, std::vector<EmittedParticle>& seen) const {
    const Emitter& emitter = source.spec.emitter;
    const double left = source.spec.until ? std::clamp((*source.spec.until - time) / 0.5, 0.0, 1.0) : 1.0;
    if (left <= 0) return {};
    sample(emitter, time, seen);
    if (seen.empty()) return {};
    if (source.spec.light) list.push_layer(1, mrender::BlendMode::plus);
    for (const EmittedParticle& one : seen) {
        Vec2 offset = source.stands;
        if (source.carrier) {
            // Born where its object was then.
            const auto born = born_at(engine, playback, source, birth(emitter, one.index).time, seek, at);
            if (!born) return std::unexpected(born.error());
            offset = *born;
        }
        const Vec2 placed{one.at.x + offset.x, one.at.y + offset.y};
        const auto size = static_cast<float>(one.size);
        if (!(size > 0) || !(one.color.a > 0)) continue;
        const mlibs::geom::Point middle = point_of(placed);
        list.fill_round_rect({middle.x - size / 2, middle.y - size / 2, size, size}, mlibs::geom::CornerRadii::all(size / 2), mrender::Paint::solid(mlibs::geom::Color{one.color.r, one.color.g, one.color.b, one.color.a * static_cast<float>(left)}));
    }
    if (source.spec.light) list.pop_layer();
    return {};
}

std::size_t Stage::combined() const noexcept { return linked_ ? linked_->combined() : 0; }

std::expected<EngineFrame, std::string> Stage::frame(Engine& engine, PlaybackRef playback, std::size_t object, double time, const Seek& seek,
                                                     std::optional<double>& at) const {
    if (linked_) return linked_->frame(*this, engine, playback, object, time, seek, at);
    if (const double moment = moment_of(object, time); at != moment) {
        if (auto sought = seek(seconds(moment)); !sought) return std::unexpected(sought.error());
        at = moment;
    }
    auto frame = engine.frame(playback, *cast.track_of[object]);
    if (!frame) return std::unexpected(frame.error().text());
    return *frame;
}

mrender::Paint picture_paint(mrender::ImageRef image, int width, int height, Vec2 box) {
    const double scale = std::max(box.x / std::max(width, 1), box.y / std::max(height, 1));
    mrender::Paint paint;
    paint.kind = mrender::Paint::Kind::image;
    paint.color = {1, 1, 1, 1};
    paint.image = image;
    paint.image_transform = mlibs::geom::Affine::translate(static_cast<float>(-width * scale / 2), static_cast<float>(-height * scale / 2)) *
                            mlibs::geom::Affine::scale(static_cast<float>(scale), static_cast<float>(scale));
    return paint;
}

void Recorder::show(std::size_t object, const mrender::Paint& paint) {
    const auto found = shows_.find(object);
    if (found != shows_.end() && found->second.image == paint.image && found->second.image_transform == paint.image_transform) return;
    shows_.insert_or_assign(object, paint);
    std::erase_if(bindings_, [object](const auto& bound) { return bound.second.first == object; });
}

std::expected<void, std::string> Recorder::record(Engine& engine, PlaybackRef playback, const Stage& stage, seconds time, const Stage::Seek& seek, mrender::DisplayList& list) {
    list.clear();
    return record(engine, playback, stage, time, seek, [&](std::optional<std::size_t>) -> mrender::DisplayList& { return list; });
}

std::expected<void, std::string> Recorder::record(Engine& engine, PlaybackRef playback, const Stage& stage, seconds time, const Stage::Seek& seek, const Into& into) {
    shown_.clear();
    const double back = stage.turned_back(time.count());
    std::optional<double> at;  // where the playback is
    const auto seen_through = [&](mrender::DisplayList& list, bool pinned, double moment, const auto& drawn) -> std::expected<void, std::string> {
        const bool moved = !pinned && !stage.views_.empty();
        if (moved) list.push_transform(stage.view(moment));
        auto done = drawn();
        if (moved) list.pop_transform();
        return done;
    };
    const auto emitters = [&](std::optional<std::size_t> under) -> std::expected<void, std::string> {
        for (const Stage::Source& source : stage.sources_)
            if (source.under == under) {
                // One that begins once time turns back goes on, as an object a later step moves does.
                const double moment = stage.rewinds() && source.spec.emitter.start >= stage.rewinds_.front().start ? time.count() : back;
                mrender::DisplayList& list = into(std::nullopt);
                const auto done = seen_through(list, source.spec.pinned, back, [&] { return stage.draw(engine, playback, source, moment, seek, at, list, seen_); });
                if (!done) return done;
            }
        return {};
    };
    // What objects drawn `inside` it are clipped to: the outlines of `of` together, as they stand on the stage now.
    const auto clip = [&](mrender::DisplayList& list, std::span<const std::size_t> of) -> std::expected<void, std::string> {
        clip_.clear();
        auto rule = mrender::FillRule::nonzero;
        for (const std::size_t one : of) {
            const auto frame = stage.frame(engine, playback, one, time.count(), seek, at);
            if (!frame) return std::unexpected(frame.error());
            const FrameView& view = frame->geometry;
            world_.resize(std::max(world_.size(), view.parts.size()));
            const auto base = !stage.pinned_[one] && !stage.views_.empty() ? stage.view(back) : mlibs::geom::Affine{};
            for (std::size_t part = 0; part < view.parts.size(); ++part) {
                const auto matrix = view.parts[part].local.matrix();
                const mlibs::geom::Affine local{static_cast<float>(matrix[0]), static_cast<float>(matrix[1]), static_cast<float>(matrix[2]),
                                                static_cast<float>(matrix[3]), static_cast<float>(matrix[4]), static_cast<float>(matrix[5])};
                const auto parent = view.parts[part].info.parent;
                world_[part] = (parent < part ? world_[parent] : base) * local;
            }
            for (const MorphContourInfo& contour : view.contours) {
                if (!contour.cubic_count || contour.part >= view.parts.size()) continue;
                const auto cubics = view.cubics.subspan(contour.first_cubic, contour.cubic_count);
                const auto placed = [&, &by = world_[contour.part]](const auto& point) { return by.apply({static_cast<float>(point.x), static_cast<float>(point.y)}); };
                clip_.move_to(placed(cubics.front().start));
                for (const auto& cubic : cubics) clip_.cubic_to(placed(cubic.control1), placed(cubic.control2), placed(cubic.end));
                clip_.close();
                if (of.size() == 1 && view.parts[contour.part].fill_rule == mlibs::geom::FillRule::even_odd) rule = mrender::FillRule::even_odd;
            }
        }
        list.push_clip(clip_, rule);
        return {};
    };
    for (std::size_t index = 0; index < stage.cast.track_of.size(); ++index) {
        if (auto done = emitters(index); !done) return done;
        const double moment = stage.moment_of(index, time.count());
        if (!stage.cast.track_of[index] || !stage.cast.drawn(index) || !stage.cast.seen_at(index, seconds(moment))) continue;
        // What it is inside, and what that is inside, and so on: before its own frame, which these leave.
        mrender::DisplayList& list = into(index);
        std::size_t clips = 0;
        for (std::size_t of = index; of < stage.insides_.size() && !stage.insides_[of].empty(); of = stage.insides_[of].front(), ++clips)
            if (auto clipped = clip(list, stage.insides_[of]); !clipped) return clipped;
        const auto frame = stage.frame(engine, playback, index, time.count(), seek, at);
        if (!frame || !frame->animation) return std::unexpected(frame ? std::string("no frame") : frame.error());
        auto bound = bindings_.find(frame->segment_index);
        if (bound == bindings_.end()) {
            std::vector<vector_render::MaterialBinding> materials;
            std::array<std::vector<mrender::GradientStop>, 4> stops;
            const auto paint = [](const GradientSpec& gradient, std::vector<mrender::GradientStop>& held) {
                for (const auto& [offset, colour] : gradient.stops) held.push_back({static_cast<float>(offset), colour_of(colour)});
                mrender::Paint made;
                made.kind = mrender::Paint::Kind::gradient;
                made.gradient = {.kind = gradient.radial ? mrender::GradientKind::radial : mrender::GradientKind::linear, .start = point_of(gradient.from),
                                 .end = point_of(gradient.radial ? gradient.from : gradient.to), .radius = static_cast<float>(gradient.radius), .stops = held};
                return made;
            };
            if (const auto found = stage.fills_.find(frame->segment_index); found != stage.fills_.end())
                materials.push_back({.part = "shape", .from = paint(found->second.from, stops[0]), .to = paint(found->second.to, stops[1])});
            if (const auto found = stage.strokes_.find(frame->segment_index); found != stage.strokes_.end())
                materials.push_back({.part = "shape", .from = paint(found->second.from, stops[2]), .to = paint(found->second.to, stops[3]), .stroke = true});
            if (const auto found = shows_.find(index); found != shows_.end()) materials.push_back({.part = "shape", .from = found->second, .to = found->second});
            auto made = vector_render::PreparedVector::bind(*frame->animation, frame->effects ? *frame->effects : PreparedEffects{}, materials);
            if (!made) return std::unexpected("it cannot be drawn: " + made.error().text());
            bound = bindings_.emplace(frame->segment_index, std::pair{index, std::move(*made)}).first;
        }
        const vector_render::PreparedVector& drawing = bound->second.second;
        const auto needs = drawing.requirements();
        world_.resize(std::max(world_.size(), needs.world_transforms));
        parameters_.resize(std::max(parameters_.size(), needs.backend_parameters));
        layers_.resize(std::max(layers_.size(), needs.effect_layers));
        const double seen = seen_of(frame->geometry);
        // An outline with no paint draws nothing, and names no pixel.
        const bool only_cuts = stage.unpainted_[index] && std::ranges::none_of(frame->geometry.parts, [](const FramePart& part) {
                                   return (part.fill && part.fill->a > 0) || (part.stroke && part.stroke->color.a > 0);
                               });
        auto drawn = seen_through(list, stage.pinned_[index], back, [&]() -> std::expected<void, std::string> {
            if (seen <= 0 || only_cuts) return {};
            list.begin_node(static_cast<std::uint32_t>(index + 1));
            if (seen < 1) list.push_layer(static_cast<float>(seen));
            const auto recorded = drawing.record(frame->geometry, frame->effect_values, list, {&recording_, world_, parameters_, layers_});
            if (seen < 1) list.pop_layer();
            list.end_node();
            if (!recorded) return std::unexpected("drawing failed: " + recorded.error().text());
            return {};
        });
        if (!drawn) return drawn;
        for (; clips > 0; --clips) list.pop_clip();
        if (const auto& parts = frame->geometry.parts; !parts.empty()) {
            const auto filled = std::ranges::find_if(parts, [](const FramePart& part) { return part.fill.has_value(); });
            Rgba colour = filled != parts.end() ? *filled->fill : Rgba{0, 0, 0, 0};
            if (const auto found = stage.fills_.find(frame->segment_index); found != stage.fills_.end() && !found->second.from.stops.empty()) {
                const auto& stops = found->second.from.stops;
                const Rgba middle = stops[stops.size() / 2].second;
                colour = {middle.r, middle.g, middle.b, colour.a * middle.a};
            }
            if (frame->effects)
                for (const auto& effect : frame->effects->effects())
                    if (effect.id == "opacity" && effect.offset < frame->effect_values.size()) colour.a *= std::clamp(frame->effect_values[effect.offset], 0.0f, 1.0f);
            colour.a *= static_cast<float>(seen);
            const Vec2 at = place_of(frame->geometry);
            const auto view = !stage.pinned_[index] && !stage.views_.empty() ? stage.view(back) : mlibs::geom::Affine{};
            shown_.push_back({.object = index,
                              .at = {view.a * at.x + view.c * at.y + view.e, view.b * at.x + view.d * at.y + view.f},
                              .color = colour,
                              .scale = std::abs(parts.front().local.sx) * std::sqrt(std::abs(static_cast<double>(view.a * view.d - view.b * view.c)))});
        }
    }
    return emitters(std::nullopt);
}

}  // namespace hanim::document
