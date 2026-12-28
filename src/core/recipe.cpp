module hanim.core;

import std;

namespace hanim {

std::expected<Recipe, PresenceError> Recipe::named(std::string_view name, double amount, seconds length) {
    Recipe out;
    const auto lasts = length.count() != 0 ? std::optional(length) : std::nullopt;
    const auto number = amount != 0 ? std::optional(amount) : std::nullopt;
    const auto aside = number ? std::optional(Vec2{*number, 0}) : std::nullopt;
    if (std::ranges::contains(cue_names(), name)) {
        CueOptions values{.offset = aside, .distance = number, .radians = number, .duration = lasts};
        if (number) values.scale = Vec2{*number, *number};
        if (number && name == "flash") {
            if (!(*number >= 1 && *number <= 100)) return std::unexpected(PresenceError::invalid_value);
            values.times = static_cast<std::uint32_t>(*number);
        }
        auto made = cue(name, values);
        if (!made) return std::unexpected(made.error());
        out.plays_ = std::move(*made);
        return out;
    }
    auto made = presence(name, {.distance = number, .offset = aside, .scale = number, .radians = number, .height = number, .duration = lasts});
    if (!made) return std::unexpected(made.error());
    out.plays_ = std::move(*made);
    return out;
}

seconds Recipe::duration() const noexcept {
    if (const Presence* one = std::get_if<Presence>(&plays_)) return one->duration;
    if (const Cue* one = std::get_if<Cue>(&plays_)) return one->duration;
    return seconds{0};
}
bool Recipe::comes() const noexcept {
    const Presence* one = std::get_if<Presence>(&plays_);
    return one && one->kind == PresenceKind::enter;
}
bool Recipe::goes() const noexcept {
    const Presence* one = std::get_if<Presence>(&plays_);
    return one && one->kind == PresenceKind::exit;
}
bool Recipe::loops() const noexcept {
    const Cue* one = std::get_if<Cue>(&plays_);
    return one && one->loops;
}

RecipePose Recipe::at(seconds elapsed) const noexcept {
    const double whole = duration().count();
    double progress = whole > 0 ? elapsed.count() / whole : elapsed.count() < 0 ? 0.0 : 1.0;
    if (const Cue* one = std::get_if<Cue>(&plays_)) return {.pose = one->pose(progress), .opacity = one->opacity(progress)};
    const Presence* one = std::get_if<Presence>(&plays_);
    if (!one) return {};
    progress = std::clamp(progress, 0.0, 1.0);
    const bool enters = one->kind == PresenceKind::enter;
    if (one->drop > 0) {
        // Falling from above and bouncing: the height it still has.
        const double height = one->drop * (1 - Ease::fall()(progress));
        return {.pose = {.offset = {0, -height}}};
    }
    const double eased = one->ease(progress);
    RecipePose out{.pose = one->pose(eased), .opacity = one->opacity(eased)};
    if (one->writes) (enters ? out.to : out.from) = std::clamp(eased, 0.0, 1.0);
    return out;
}

}  // namespace hanim
