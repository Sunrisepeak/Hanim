module hanim.skeleton;

import std;
import mlibs.geom;
import mlibs.math;

namespace hanim::skeleton {

std::expected<Space, Error> Space::make(const BlendSpace& space, const Rig& rig) {
    const auto refused = [&](const std::string& why) { return std::unexpected(Error{std::format("blend space {}: {}", space.name, why)}); };
    if (space.samples.empty()) return refused("it has no sample");
    if (!(space.settle >= 0) || !std::isfinite(space.settle)) return refused("`settle` is 0 seconds or more");
    Space made;
    std::vector<mlibs::math::Vec2> places;
    std::vector<std::string> order;  // the markers a lap meets, as the first clip that has them meets them
    std::uint32_t            first = 0;
    std::vector<std::vector<Marker>> met(space.samples.size());
    for (std::size_t index = 0; index < space.samples.size(); ++index) {
        const BlendSpace::Sample& sample = space.samples[index];
        if (sample.clip >= rig.clips.size()) return refused(std::format("sample {} plays clip {}: the rig has {}", index, sample.clip, rig.clips.size()));
        const Clip& clip = rig.clips[sample.clip];
        if (!(clip.duration > 0)) return refused(std::format("sample {} ({}) is a clip of no length", index, clip.name));
        if (!(sample.speed > 0) || !std::isfinite(sample.speed)) return refused(std::format("sample {} ({}): its speed is above 0", index, clip.name));
        places.push_back(space.along ? sample.at : mlibs::math::Vec2{sample.at.x, 0});
        for (const Marker& marker : clip.markers)
            if (std::ranges::contains(space.sync, marker.name) && marker.time >= 0 && marker.time < clip.duration) met[index].push_back(marker);
        std::ranges::stable_sort(met[index], {}, &Marker::time);
        if (order.empty() && !met[index].empty()) {
            for (const Marker& marker : met[index]) order.push_back(marker.name);
            first = static_cast<std::uint32_t>(index);
        }
    }
    auto joined = mlibs::geom::Delaunay::of(places);
    if (!joined) return refused(std::format("its samples: {}", joined.error()));
    made.joined_ = std::move(*joined);
    made.stretches_ = std::max<std::size_t>(1, order.size());
    for (std::size_t index = 0; index < space.samples.size(); ++index) {
        const Clip& clip = rig.clips[space.samples[index].clip];
        Placed placed{.duration = clip.duration, .speed = space.samples[index].speed};
        const std::vector<Marker>& mine = met[index];
        if (mine.empty()) {
            for (std::size_t stretch = 0; stretch <= made.stretches_; ++stretch) placed.starts.push_back(placed.duration * static_cast<double>(stretch) / static_cast<double>(made.stretches_));
        } else {
            // Its markers from the one that stands where the order begins.
            const auto turned = [&](std::size_t by) {
                return std::ranges::all_of(std::views::iota(std::size_t{0}, order.size()), [&](std::size_t each) { return mine[(each + by) % mine.size()].name == order[each]; });
            };
            std::size_t by = 0;
            if (mine.size() == order.size())
                while (by < mine.size() && !turned(by)) ++by;
            if (mine.size() != order.size() || by == mine.size()) {
                std::string names;
                for (const Marker& marker : mine) names += (names.empty() ? "" : ", ") + marker.name;
                std::string wanted;
                for (const std::string& name : order) wanted += (wanted.empty() ? "" : ", ") + name;
                return refused(std::format("clip {} meets its markers as {}, clip {} as {}: mark both the same way round", clip.name, names, rig.clips[space.samples[first].clip].name, wanted));
            }
            for (std::size_t each = 0; each <= mine.size(); ++each) {
                const std::size_t at = by + each;
                placed.starts.push_back(static_cast<double>(mine[at % mine.size()].time) + placed.duration * static_cast<double>(at / mine.size()));
            }
        }
        made.clips_.push_back(std::move(placed));
    }
    return made;
}

// The place's shares of the samples about it, each over its clip's length, together 1. A lap of the mix takes the sum
// of the clips' lengths by their weights and moves by the sum of what they move by: with a share over a length for a
// weight, that is the shares' own sum of the clips' speeds — the place.
Space::Shares Space::at(mlibs::math::Vec2 place) const noexcept {
    const auto about = joined_.place(place);
    std::array<double, 3> each{};
    double sum = 0;
    for (std::size_t index = 0; index < about.count; ++index) {
        const Placed& clip = clips_[about.points[index]];
        each[index] = about.shares[index] * clip.speed / clip.duration;
        sum += each[index];
    }
    Shares out;
    for (std::size_t index = 0; index < about.count; ++index) {
        const float weight = static_cast<float>(each[index] / sum);
        if (weight > 0) out.samples[out.count] = about.points[index], out.weights[out.count++] = weight;
    }
    return out;
}

double Space::advanced(double phase, const Shares& shares, double seconds) const noexcept {
    if (shares.count == 0 || !(seconds > 0)) return phase;
    while (true) {
        const double whole = std::floor(phase);
        const auto stretch = static_cast<std::size_t>(std::fmod(whole, round()));
        double length = 0;  // of this stretch in the mix
        for (std::uint32_t index = 0; index < shares.count; ++index) {
            const Placed& clip = clips_[shares.samples[index]];
            length += shares.weights[index] * (clip.starts[stretch + 1] - clip.starts[stretch]) / clip.speed;
        }
        const double left = (whole + 1 - phase) * length;
        if (left > seconds) return phase + seconds / length;
        seconds -= left;
        phase = whole + 1;
    }
}

double Space::seconds(std::uint32_t sample, double phase) const noexcept {
    const Placed& clip = clips_[sample];
    const double laps = std::floor(phase / round()), in_lap = phase - laps * round();
    const auto stretch = std::min(static_cast<std::size_t>(in_lap), stretches_ - 1);
    return laps * clip.duration + std::lerp(clip.starts[stretch], clip.starts[stretch + 1], in_lap - static_cast<double>(stretch));
}

}  // namespace hanim::skeleton
