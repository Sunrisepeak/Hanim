// hanim.core — deterministic animation primitives: every animation a pure function
// of time.
//
// Standard library and mlibs.math only. It knows nothing of nodes, views or rendering; the
// view layer of openmui maps its values onto properties, and a game, a video
// composition or another UI framework can use it the same way.
//
//   :math      elementary functions with identical bits on every platform
//   :time      clocks (interactive, virtual, render) and frame rates
//   :ease      easing curves as data
//   :value     what can be animated (lanes), colours in OKLab, transforms
//   :motion    tween, keyframes, spring, decay, interruptible motion, interpolate
//   :path      motion along a curve by arc length
//   :shape     renderer-independent prepared closed-contour morphs
//   :timeline  clips placed in time, nested, with markers
//   :set       the batch of a running UI, evaluated in one pass
//   :presence  entrances and exits defined once: a pose at the far end, a pace, a fade
//   :cue       attention cues and idle loops defined once: legs from rest and back
//   :recipe    an entrance, an exit or a cue by its name and one number, for what draws itself
//   :travel    going to a place as a hand does, taken over on its way; the trail behind it
//   :trim      a path drawn on: its part between two fractions of its length, as exact curves
//   :repeater  copies of a drawing, each a step further along
//   :range     which of many elements (a text's letters) an effect reaches, and how much
//   :camera    a camera's pose and its courses: orbit, dolly (and dolly zoom), follow, look at
//   :shutter   motion blur: the instants of a frame's exposure and what each weighs
//   :emitter   particles that are only seen, alive at a moment found from that moment alone
export module hanim.core;

export import :math;
export import :time;
export import :ease;
export import :value;
export import :motion;
export import :path;
export import :shape;
export import :timeline;
export import :set;
export import :choreography;
export import :presence;
export import :cue;
export import :recipe;
export import :travel;
export import :camera;
export import :trim;
export import :repeater;
export import :range;
export import :shutter;
export import :emitter;

export namespace hanim {

inline constexpr int version_major = 0;
inline constexpr int version_minor = 1;
inline constexpr int version_patch = 0;

}  // namespace hanim
