module hanim.program;
import std;

namespace hanim::anim {

// A cue on each of a track's beats (`pulse`, a wait between), skipping a beat that falls inside the last one.
Program on_beats(ObjectInput object, std::span<const double> beats, BeatOptions options) {
    if (!options.cue.duration) options.cue.duration = seconds(.18);
    const double cue = options.cue.duration->count();
    if (!std::isfinite(cue) || cue < 0) return invalid_program(ProgramFailure{ProgramError::invalid_time});
    if (options.cue.easing && !options.cue.easing->valid()) return invalid_program(ProgramFailure{ProgramError::invalid_ease});
    std::vector<double> times;
    for (const double beat : beats) {
        if (!std::isfinite(beat) || beat < 0) return invalid_program(ProgramFailure{ProgramError::invalid_time});
        times.push_back(beat);
    }
    std::ranges::sort(times);
    times.erase(std::unique(times.begin(), times.end()), times.end());
    const std::size_t every = std::max<std::size_t>(1, options.every);
    std::vector<Program> steps;
    double cursor = 0;  // where the last cue ends
    std::size_t used = 0;
    for (std::size_t index = options.first; index < times.size() && (options.count == 0 || used < options.count); index += every) {
        if (times[index] < cursor) continue;  // the last cue still runs
        if (times[index] > cursor) steps.push_back(wait(seconds(times[index] - cursor)));
        steps.push_back(pulse(object, options.factor, options.cue));
        cursor = times[index] + cue;
        ++used;
    }
    if (steps.empty()) return wait(seconds(0));
    return sequence(steps);
}

}  // namespace hanim::anim
