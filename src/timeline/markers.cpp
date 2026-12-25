// hanim.timeline:markers.
module hanim.timeline;

import std;

namespace hanim::timeline {

namespace {

bool by_time(const Marker& one, const Marker& other) { return one.at < other.at; }

}  // namespace

std::vector<Marker> track(const Timeline& timeline, std::optional<MarkerKind> kind) {
    std::vector<Marker> out;
    for (const Marker& marker : timeline.markers)
        if (!kind || marker.kind == *kind) out.push_back(marker);
    std::ranges::stable_sort(out, by_time);
    return out;
}

std::optional<Marker> after(std::span<const Marker> markers, Flicks time, bool strictly) {
    std::optional<Marker> found;
    for (const Marker& marker : markers)
        if ((strictly ? marker.at > time : marker.at >= time) && (!found || marker.at < found->at)) found = marker;
    return found;
}

std::optional<Marker> before(std::span<const Marker> markers, Flicks time) {
    std::optional<Marker> found;
    for (const Marker& marker : markers)
        if (marker.at <= time && (!found || marker.at >= found->at)) found = marker;
    return found;
}

std::optional<Marker> nearest(std::span<const Marker> markers, Flicks time) {
    std::optional<Marker> found;
    Flicks gap = 0;
    for (const Marker& marker : markers) {
        const Flicks apart = marker.at >= time ? marker.at - time : time - marker.at;
        if (!found || apart < gap || (apart == gap && marker.at < found->at)) found = marker, gap = apart;
    }
    return found;
}

std::vector<Marker> between(std::span<const Marker> markers, Flicks from, Flicks to) {
    std::vector<Marker> out;
    for (const Marker& marker : markers)
        if (marker.at >= from && marker.at < to) out.push_back(marker);
    std::ranges::stable_sort(out, by_time);
    return out;
}

std::vector<double> seconds_of(std::span<const Marker> markers) {
    std::vector<double> out;
    out.reserve(markers.size());
    for (const Marker& marker : markers) out.push_back(to_seconds(marker.at));
    return out;
}

std::vector<Placed> align(std::span<const Placed> steps, std::span<const Marker> markers, const AlignOptions& options) {
    std::vector<Placed> out(steps.begin(), steps.end());
    if (markers.empty() || steps.empty()) return out;
    std::vector<Flicks> instants;
    instants.reserve(markers.size());
    for (const Marker& marker : markers) instants.push_back(marker.at);
    std::ranges::sort(instants);
    switch (options.how) {
        case Alignment::snap:
            for (Placed& step : out) {
                const Flicks* best = nullptr;
                Flicks gap = 0;
                for (const Flicks& instant : instants) {
                    const Flicks apart = instant >= step.at ? instant - step.at : step.at - instant;
                    if (!best || apart < gap) best = &instant, gap = apart;
                }
                if (best && (options.tolerance <= 0 || gap <= options.tolerance)) step.at = *best;
            }
            break;
        case Alignment::hold:
            for (Placed& step : out) {
                const auto next = std::ranges::lower_bound(instants, step.at);
                if (next != instants.end()) step.at = *next;
            }
            break;
        case Alignment::follow: {
            // By start: the order the steps are in on the timeline, whatever order they were given in.
            std::vector<std::size_t> order(out.size());
            std::iota(order.begin(), order.end(), std::size_t{0});
            std::ranges::stable_sort(order, [&](std::size_t one, std::size_t other) { return steps[one].at < steps[other].at; });
            const std::size_t first = std::min(options.skip, instants.size() - 1);
            const std::size_t room = instants.size() - first;
            const Flicks period = instants.size() >= 2 ? instants.back() - instants[instants.size() - 2] : 0;
            for (std::size_t rank = 0; rank < order.size(); ++rank) {
                Placed& step = out[order[rank]];
                if (rank < room) step.at = instants[first + rank];
                else if (period > 0) step.at = instants.back() + period * static_cast<Flicks>(rank - room + 1);
                else step.at = instants.back() + (steps[order[rank]].at - steps[order[room - 1]].at);
            }
            break;
        }
    }
    return out;
}

}  // namespace hanim::timeline
