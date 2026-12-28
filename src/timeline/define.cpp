// The declarations of "hanim/define" (hanim.timeline:define).
module hanim.timeline;

import std;

namespace hanim::timeline {

std::string_view define_types() {
    return R"ts(// hanim/define — hanim's data formats written as TypeScript data modules
// (D-139, D-209): a timeline, a machine, an animation. A module's default export is one define call,
// evaluated to the JSON hanim reads.

/** What a define call makes: the document of one kind, evaluated to JSON. */
export interface Defined<Kind extends string> {
    readonly kind: Kind;
}

// ── timelines (hanim.timeline) ─────────────────────────────────────────

/** A time: "90f" (frames), "1.5s", "250ms", "123fl" (flicks), or a number of seconds. */
export type Time = string | number;
/** A key of a property: [time, value], or [time, value, ease] ("out_cubic", "cubic-bezier(…)", "hold"). */
export type Key = [Time, number] | [Time, number, string];
export interface Clip {
    name?: string;
    /** What it shows or plays: a file, "shot:<name>", "line:<id>" … */
    source?: string;
    at?: Time;
    length: Time;
    /** Where in its source it begins (0 or later). */
    in?: Time;
    /** A number, or a speed curve: keys over the clip's own time (speeds above 0; polynomial eases or "hold"). */
    speed?: number | Key[];
    level?: number;
    fade?: { in?: Time; out?: Time; ease?: string };
    properties?: { name: string; keys: Key[] }[];
    doc?: string;
}
export interface Track {
    name?: string;
    kind?: "video" | "audio" | "animation" | "events";
    muted?: boolean;
    clips?: Clip[];
    doc?: string;
}
export interface Timeline {
    doc?: string;
    name?: string;
    /** Frames a second, or "30000/1001". */
    rate?: number | string;
    sample_rate?: number;
    /** [width, height]. */
    size?: [number, number];
    /** A cue by default; a beat or an onset carries a strength (0 … 1). */
    markers?: { at: Time; name: string; kind?: "cue" | "beat" | "onset" | "word" | "chapter"; strength?: number }[];
    tracks?: Track[];
}
/** `export default defineTimeline({ name: "promo", rate: 60, tracks: [{ name: "picture", kind: "video", clips: […] }] })`. */
export declare function defineTimeline(timeline: Timeline): Defined<"timeline">;

/** How a first cut is directed: each rule with its default where it is not said. */
export interface Direction {
    /** Frames a second: a beat starts and ends on one. */
    rate?: number;
    /** Seconds a beat with a visible change lasts at the least and at the most; a change of `full` of the frame (0 … 1) lasts the longest. */
    shortest?: number;
    longest?: number;
    full?: number;
    /** Seconds a beat with no visible change lasts. */
    still?: number;
    /** Characters of a caption read a second, and the seconds it stands at the least. */
    reading?: number;
    glance?: number;
    /** A change within this share of the frame is pushed in on, to `fill` of the frame's shorter side, `deepest` times at the most; a next place within `stay` keeps the camera; `move`: seconds it takes. */
    near?: number;
    fill?: number;
    deepest?: number;
    stay?: number;
    move?: number;
    /** Of a record: a stretch longer than `idle` seconds with nothing happening takes `pause`. */
    idle?: number;
    pause?: number;
    /** Seconds a caption's words take to come, and to go. */
    fade?: number;
    /** The transition into a beat that added nodes, removed some, changed words, moved nodes, and any other: recipes' names. */
    appear?: string;
    vanish?: string;
    retext?: string;
    relocate?: string;
    otherwise?: string;
    /** A music file under it all, and a sound's name at each visible beat. */
    score?: string;
    cue?: string;
}
/** `export default defineDirection({ longest: 1.6, deepest: 2 })`. */
export declare function defineDirection(direction: Direction): Defined<"direction">;

// ── machines (hanim.machine) ───────────────────────────────────────────

/** A condition over inputs: a comparison, `all`, `any` or `not` of conditions, or true (always) and false (never). */
export type Condition =
    | boolean
    | { input: string; is: boolean }
    | { input: string; fired: true }
    | { input: string; "==": number } | { input: string; "!=": number }
    | { input: string; "<": number } | { input: string; "<=": number }
    | { input: string; ">": number } | { input: string; ">=": number }
    | { all: Condition[] } | { any: Condition[] } | { not: Condition };
export interface MachineInput {
    name: string;
    type: "boolean" | "number" | "trigger";
    initial?: boolean | number;
    doc?: string;
}
/** What a state plays: a source the host resolves by name, at a speed; with a length, looped or held at its end. */
export interface Play {
    source: string;
    speed?: number;
    /** Seconds. */
    length?: number;
    loop?: boolean;
}
export interface MachineState {
    name: string;
    /** Its children all active at once (regions). */
    parallel?: boolean;
    /** The child entered first. */
    initial?: string;
    states?: MachineState[];
    play?: Play;
    /** Where a designer draws it: [x, y] (no meaning to the machine). */
    at?: [number, number];
    doc?: string;
}
export interface MachineTransition {
    /** A state's name, or "*" for every state. */
    from: string;
    to: string;
    on?: string;
    when?: Condition;
    /** Taken this many seconds after its state was entered. */
    after?: number;
    /** The crossfade's seconds (the machine's `blend` when unset). */
    fade?: number;
    ease?: string;
    doc?: string;
}
/** A property bound to an input: mapped by `from` → `to` (through `ease`: a curve); both ways, a change to the property writes the input. */
export interface Binding {
    property: string;
    input: string;
    map?: { from?: [number, number]; to?: [number, number]; ease?: string; clamp?: boolean };
    both_ways?: boolean;
}
/** A write of a trial, at its second. */
export type Write = { at: number; set: string; value: number | boolean } | { at: number; fire: string } | { at: number; send: string };
export interface Machine {
    doc?: string;
    /** What states play, by name (the order a host's sources are counted in); from the plays when unset. */
    sources?: string[];
    inputs?: MachineInput[];
    events?: string[];
    states: MachineState[];
    initial?: string;
    transitions?: MachineTransition[];
    /** Compound states, each crossfading its active child. */
    layers?: string[];
    blend?: { fade?: number; ease?: string };
    bindings?: Binding[];
    /** Writes at instants to try it by: what an editor plays and seeks. */
    trial?: Write[];
    /** The trial's seconds. */
    length?: number;
}
/** `export default defineMachine({ inputs: [{ name: "hovered", type: "boolean" }], states: [{ name: "idle" }, { name: "hover" }], … })`. */
export declare function defineMachine(machine: Machine): Defined<"machine">;
)ts";
}

}  // namespace hanim::timeline
