module hanim.core;

import std;

namespace hanim {

namespace {

constexpr std::array<std::string_view, 15> cue_vocabulary{"pulse", "shake", "wobble", "bounce", "flash", "heartbeat", "rubber_band", "swing",
                                                          "tada",  "nudge", "bob",    "breathe", "spin", "sway",      "blink"};

double between(double from, double to, double t) noexcept { return from + (to - from) * t; }
Vec2 between(Vec2 from, Vec2 to, double t) noexcept { return {between(from.x, to.x, t), between(from.y, to.y, t)}; }

// The leg `progress` is in and how far through it, eased.
struct Within {
    std::size_t leg = 0;
    double      eased = 0;
};
Within within(const Cue& cue, double progress) noexcept {
    if (cue.loops) progress = progress <= 0 ? 0 : progress - std::floor(progress);
    progress = std::clamp(progress, 0.0, 1.0);
    if (progress >= 1) return {cue.count - 1, 1};
    double round = progress * cue.rounds;
    round -= std::floor(round);
    double before = 0;
    for (std::size_t index = 0; index + 1 < cue.count; ++index) {
        const double share = cue.legs[index].share;
        if (round < before + share) return {index, share > 0 ? cue.legs[index].ease((round - before) / share) : 1};
        before += share;
    }
    const CueLeg& last = cue.legs[cue.count - 1];
    return {cue.count - 1, last.share > 0 ? last.ease(std::min(1.0, (round - before) / last.share)) : 1};
}

}  // namespace

std::span<const std::string_view> cue_names() noexcept { return cue_vocabulary; }

PresencePose Cue::pose(double progress) const noexcept {
    if (count == 0) return {};
    const Within in = within(*this, progress);
    // A round begins at rest: a spin's end, a whole turn, is rest again.
    const PresencePose from = in.leg == 0 ? PresencePose{} : legs[in.leg - 1].pose;
    const PresencePose& to = legs[in.leg].pose;
    return {between(from.offset, to.offset, in.eased), between(from.scale, to.scale, in.eased), between(from.rotation, to.rotation, in.eased)};
}

double Cue::opacity(double progress) const noexcept {
    if (count == 0) return 1;
    const Within in = within(*this, progress);
    return between(in.leg == 0 ? 1.0 : legs[in.leg - 1].opacity, legs[in.leg].opacity, in.eased);
}

std::expected<Cue, PresenceError> cue(std::string_view name, const CueOptions& options) {
    Cue out;
    out.name = std::string(name);
    const auto lasts = [&](double length) { out.duration = seconds(length); };
    const auto leg = [&](double share, PresencePose pose, Ease ease = ease::in_out_sine, double opacity = 1) { out.legs[out.count++] = {share, pose, opacity, ease}; };
    const auto grown = [](Vec2 by) { return PresencePose{.scale = by}; };
    const auto turned = [](double by) { return PresencePose{.rotation = by}; };
    if (name == "pulse") {
        leg(.5, grown(options.scale.value_or(Vec2{1.08, 1.08}))), leg(.5, {});
    } else if (name == "shake") {
        const Vec2 aside = options.offset.value_or(Vec2{8, 0});
        leg(.25, {.offset = aside}), leg(.5, {.offset = {-aside.x, -aside.y}}), leg(.25, {});
    } else if (name == "wobble") {
        const double angle = options.radians.value_or(.12);
        leg(.25, turned(angle)), leg(.5, turned(-angle)), leg(.25, {});
    } else if (name == "bounce") {
        // Two hops, the second a third as high: up decelerating, down accelerating, as thrown.
        const double height = options.distance.value_or(28);
        lasts(.8);
        leg(.3, {.offset = {0, -height}}, ease::out_quad), leg(.3, {}, ease::in_quad), leg(.2, {.offset = {0, -height / 3}}, ease::out_quad), leg(.2, {}, ease::in_quad);
    } else if (name == "flash") {
        out.rounds = options.times.value_or(2);
        lasts(.3 * out.rounds);
        leg(.5, {}, ease::in_out_sine, 0), leg(.5, {});
    } else if (name == "heartbeat") {
        // Two beats, the second softer, then a rest before the next.
        const Vec2 full = options.scale.value_or(Vec2{1.15, 1.15}), soft{1 + (full.x - 1) * .7, 1 + (full.y - 1) * .7};
        lasts(.9);
        leg(.14, grown(full)), leg(.14, {}), leg(.14, grown(soft)), leg(.28, {}), leg(.3, {});
    } else if (name == "rubber_band") {
        lasts(.8);
        leg(.3, grown({1.25, .75})), leg(.25, grown({.75, 1.25})), leg(.2, grown({1.15, .85})), leg(.25, {});
    } else if (name == "swing") {
        // Each swing less than the one before.
        const double angle = options.radians.value_or(.26);
        lasts(1);
        leg(.2, turned(angle)), leg(.2, turned(-.66 * angle)), leg(.2, turned(.4 * angle)), leg(.2, turned(-.2 * angle)), leg(.2, {});
    } else if (name == "tada") {
        // Shrinks a little turning, grows shaking from side to side, and comes back.
        constexpr double angle = .05, step = 1.0 / 7;
        lasts(1);
        leg(step, {.scale = {.9, .9}, .rotation = -angle});
        for (int side = 0; side < 5; ++side) leg(step, {.scale = {1.1, 1.1}, .rotation = side % 2 == 0 ? angle : -angle});
        leg(step, {});
    } else if (name == "nudge") {
        lasts(.5);
        leg(.4, {.offset = options.offset.value_or(Vec2{8, 0})}, ease::out_quad), leg(.6, {});
    } else if (name == "bob") {
        lasts(2.4), out.loops = true;
        leg(.5, {.offset = {0, -options.distance.value_or(6)}}), leg(.5, {});
    } else if (name == "breathe") {
        lasts(3), out.loops = true;
        leg(.5, grown(options.scale.value_or(Vec2{1.04, 1.04}))), leg(.5, {});
    } else if (name == "spin") {
        lasts(1.2), out.loops = true;
        leg(1, turned(2 * std::numbers::pi), ease::linear);
    } else if (name == "sway") {
        const double angle = options.radians.value_or(.08);
        lasts(2.4), out.loops = true;
        leg(.25, turned(angle)), leg(.5, turned(-angle)), leg(.25, {});
    } else if (name == "blink") {
        lasts(1), out.loops = true;
        leg(.5, {}, ease::in_out_sine, 0), leg(.5, {});
    } else {
        return std::unexpected(PresenceError::unknown_presence);
    }
    if (options.duration) out.duration = *options.duration;
    // A bounce is thrown up and falls: its legs' own eases are what it is.
    if (options.ease && name != "bounce")
        for (std::size_t index = 0; index < out.count; ++index)
            if (name != "nudge" || index == 0) out.legs[index].ease = *options.ease;
    const double length = out.duration.count();
    if (!std::isfinite(length) || length < 0 || (out.loops && length <= 0)) return std::unexpected(PresenceError::invalid_time);
    if (options.ease && !options.ease->valid()) return std::unexpected(PresenceError::invalid_ease);
    if (out.rounds < 1 || out.rounds > 100) return std::unexpected(PresenceError::invalid_value);
    for (std::size_t index = 0; index < out.count; ++index) {
        const PresencePose& pose = out.legs[index].pose;
        for (const double value : {pose.offset.x, pose.offset.y, pose.rotation})
            if (!std::isfinite(value)) return std::unexpected(PresenceError::invalid_value);
        for (const double value : {pose.scale.x, pose.scale.y})
            if (!std::isfinite(value) || value == 0) return std::unexpected(PresenceError::invalid_value);
    }
    return out;
}

}  // namespace hanim
