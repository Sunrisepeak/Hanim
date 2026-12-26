// "hanim" (hanim.document): an animation made in code (D-421). A module exports as many as it likes, takes them apart and
// puts them together as any values; run once, each is a document, a function of its time alone.
//
//     import { animation } from "hanim";
//     export const drop = animation({ size: [640, 360], objects: […], program: { do: "sequence", items: […] } });

/** What a function of content makes: a value of one kind, which other content may hold and a tool draws, plays or writes. */
export interface Content<Kind extends string> {
    readonly kind: Kind;
}

export type Vec2 = [number, number];
export type Vec3 = [number, number, number];
/** "#rgb", "#rrggbb" or "#rrggbbaa". */
export type Color = string;
/** "linear", "in_out_cubic", "out_back", "cubic-bezier(…)", "spring(…)" … (`hanim document format --part ease`). */
export type Ease = string;
/** A turn: a quaternion [x, y, z, w], or an axis and its degrees. */
export type Turn = [number, number, number, number] | { axis: Vec3; degrees: number };
export type Gradient = { linear: [Vec2, Vec2]; stops: Color[] } | { radial: [number, number, number]; stops: Color[] };

/** A picture in the picture: a file (PNG, JPEG, WebP, or a moving WebP or PNG) or another animation, filling a box of
 *  `size` about the object's origin; at the object's moment t it shows its own `start + speed * t`. */
export type Picture = { size: Vec2; radius?: number; start?: number; speed?: number; loop?: boolean }
    & ({ file: string } | { animation: Animation | Content<"animation"> });

/** What an object of the plane is: one key says it. */
export type Shape =
    | { rect: Vec2 | { size: Vec2; radius?: number } } | { circle: number } | { ellipse: Vec2 }
    | { polygon: Vec2[] } | { star: { points: number; outer: number; inner: number } } | { path: string }
    | { text: string | { text: string; size?: number; weight?: number; spacing?: number; split?: "none" | "letters" | "words"; align?: "centre" | "left" | "right"; face?: "sans" | "mono" } }
    | { formula: { latex: string; size?: number } }
    | { graph: { x: number[]; y: number[]; size: Vec2; functions: { y: string; color?: Color }[] } }
    | { combine: { how: "unite" | "subtract" | "intersect" | "exclude"; of: string[]; keep?: boolean } }
    | { picture: Picture }
    | { [link: string]: unknown };
export interface PlaneObject {
    id: string;
    shape: Shape;
    /** Where it stands: a place, or taken from others (`hanim document format --part links`). */
    at?: unknown;
    fill?: Color | Gradient;
    stroke?: { color: Color | Gradient; width?: number };
    rotation?: number;
    scale?: number | Vec2;
    glow?: number;
    reach?: number;
    /** Drawn only from the beginning of its first step to the end of its last (a morph's target, which no step moves: never). */
    hidden?: boolean;
    pinned?: boolean;
    /** Drawn only where that object's outline is at the moment (a split text: its letters); it is drawn itself by its own `hidden`. */
    inside?: string;
}

/** What a node of the world is: one key says it. */
export type Mesh =
    | { box: Vec3 } | { sphere: number } | { cylinder: { radius: number; height: number } }
    | { text: { text: string; size?: number; weight?: number; spacing?: number; thickness?: number; face?: "sans" | "mono" } }
    | { plate: { path: string; thickness?: number; unit?: number } }
    | { surface: { y: string; x?: Vec2; z?: Vec2; cells?: number } } | { axes: number } | { gltf: string }
    | { cloud: { form: Form; count?: number; size?: number; color?: Color | Color[]; along?: Vec3; light?: number; lamps?: number; rim?: number; vary?: number; seed?: number } };
/** What points of light lie on. */
export type Form =
    | { sphere: number } | { box: Vec3 } | { torus: Vec2 } | { surface: { y: string; x?: Vec2; z?: Vec2 } }
    | { character: string } | { text: { text: string; height?: number } } | { [form: string]: unknown };
/** A place, or a node's (a figure's joint's) as it is at the moment, `plus` in the world's axes or, `turned`, in its own:
 *  where a camera is or looks (it may `lag` behind), where a node is held or goes (no `lag`). */
export type Point = Vec3 | { node: string; joint?: string; plus?: Vec3; turned?: boolean; lag?: number };
export interface WorldNode {
    id: string;
    mesh: Mesh;
    color?: Color;
    roughness?: number;
    metallic?: number;
    glow?: number;
    reach?: number;
    hidden?: boolean;
    at?: Point;
    rotation?: Turn;
    scale?: number | Vec3;
    character?: {
        plays?: { clip: string; start?: number; speed?: number; fade?: number; loop?: boolean; [more: string]: unknown }[];
        looks?: { name: string; joint: string; joints?: number; at: string | Vec3; start?: number; until?: number; fade?: number; mix?: number }[];
        reaches?: { name: string; joint: string; to: string | Vec3; start?: number; until?: number; fade?: number; mix?: number }[];
        turns?: { joint: string; keys: { time: number; to: Turn; ease?: Ease }[] }[];
        [more: string]: unknown;
    };
}
/** A step: what it does, and to what. `sequence` and `parallel` hold others. */
export type Step =
    | { do: "sequence" | "parallel" | "stagger" | "loop"; items: Step[]; [more: string]: unknown }
    | { do: "wait"; duration: number }
    | { do: "marker"; name: string }
    | { do: string; object?: string; node?: string; duration?: number; ease?: Ease; [more: string]: unknown };
export interface Animation {
    size?: Vec2;
    background?: Color | [Color, Color];
    look?: string | { [setting: string]: unknown };
    objects?: PlaneObject[];
    emitters?: { [setting: string]: unknown }[];
    world?: {
        camera?: {
            at?: Point; look?: Point; fov?: number; roll?: number; focus?: string | Point; aperture?: number;
            hand?: { amount: number; rate?: number; seed?: number };
        };
        light?: Vec3 | { toward?: Vec3; color?: Color; strength?: number };
        ambient?: Color;
        shadows?: boolean;
        /** A surface of a `roughness` up to 0.5 shows the meshes about it: water at night, a polished floor. */
        reflections?: boolean;
        nodes: WorldNode[];
    };
    program: Step;
}

/** An animation: every word as `hanim document format` tells it. */
export declare function animation(animation: Animation): Content<"animation">;

/** One after another. */
export declare function sequence(...items: Step[]): Step;
/** All at once, as long as the longest. */
export declare function parallel(...items: Step[]): Step;
/** Nothing, for `duration` seconds. */
export declare function wait(duration: number): Step;
