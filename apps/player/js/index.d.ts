// hanim-player — hanim's animations in a page.

import type { PlayerOps } from "../src/catalog/player.ops.js";
export type { PlayerOps };

/** `animation@1`, `machine@1` (hanim's documents) or a Lottie animation: the object, or its text. */
export type Document = string | object;

export interface Marker { name: string; time: number }
export type Input = { name: string; type: "boolean" | "number" | "trigger" } | { name: string; type: "choice"; choices: string[] };

/** What `player.open` answers. */
export interface Opened {
  /** Its number: what the other operations take. */
  player: number;
  kind: "animation" | "lottie" | "machine";
  /** The stage, in the document's units. */
  size: [width: number, height: number];
  /** Seconds; null: it has no end (a loop without one, a machine). */
  duration: number | null;
  markers?: Marker[];
  /** What of a Lottie file is not drawn: where it is (a JSON pointer), and what to write instead. */
  refused?: Problem[];
  /** A machine's. */
  inputs?: Input[];
  sources?: { name: string; markers: Marker[]; refused: Problem[] }[];
}

export interface Problem { where: string; text: string }

export interface State {
  player: number;
  time: number;
  playing: boolean;
  ended: boolean;
  speed: number;
  /** A machine's: its active states, outermost first; its inputs' values; what it plays, oldest first; its bound properties. */
  active?: string[];
  inputs?: Record<string, boolean | number | string | null>;
  plays?: { source: string; time: number; weight: number }[];
  bound?: Record<string, number>;
}

/** A request refused, or a document with problems: nothing was opened. */
export class PlayerError extends Error {
  readonly code: string;
  readonly hint?: string;
  /** A document's problems, all of them: where each is (a JSON pointer) and what is wrong. */
  readonly problems: Problem[];
}

export interface Picture { width: number; height: number; /** Straight alpha, R G B A, rows from the top. */ data: Uint8ClampedArray }

export interface MountOptions {
  /** A machine's: the document each of its sources plays, by name. */
  sources?: Record<string, Document>;
  /** Whether it plays at once (default: unless the person prefers reduced motion). */
  play?: boolean;
  /** Times its own pace. */
  speed?: number;
  /** Pixels a unit of the document (default: the display's `devicePixelRatio`). */
  scale?: number;
  /** Whether a canvas with no width of its own takes the document's size (default: true). */
  fit?: boolean;
}

/** A document on a canvas. Its frames are the browser's: none while nothing moves, nor while the canvas is off screen. */
export interface Player extends Opened {
  readonly closed: boolean;
  play(speed?: number): Promise<State>;
  pause(): Promise<State>;
  seek(time: number): Promise<State>;
  /** Writes a machine's input: a boolean, a number, or one of a choice's names. */
  set(input: string, value: boolean | number | string): Promise<State>;
  /** Fires a machine's trigger. */
  fire(input: string): Promise<State>;
  state(): Promise<State>;
  close(): Promise<void>;
}

export interface Runtime {
  /** The catalog's operations, a method each. */
  readonly operations: PlayerOps;
  /** The operations as tools for an agent on the page, in WebMCP's shape: `catalog` is `hanim-player/catalog`. */
  tools(catalog: { tools: { name: string; description: string; inputSchema: object }[] }): Tool[];
  /** A player's picture now, `scale` pixels a unit: null when it is the one drawn last. Needs no canvas. */
  draw(player: number, scale?: number): Picture | null;
  /** Whether a player plays: an animation at its end does not. */
  playing(player: number): boolean;
  mount(canvas: HTMLCanvasElement, document: Document, options?: MountOptions): Promise<Player>;
}

export interface Tool {
  name: string;
  description: string;
  inputSchema: object;
  execute(args: Record<string, unknown>): Promise<unknown>;
}

export interface LoadOptions {
  /** The program's bytes (default: fetched beside the module). */
  wasm?: ArrayBuffer | Uint8Array;
  /** The address of a file the module asks for by name. */
  locate?: (file: string) => string;
  /** The page's clock, in seconds (default: performance.now()). */
  clock?: () => number;
}

/** The module, made: one set of players. */
export function load(options?: LoadOptions): Promise<Runtime>;
/** A document played on a canvas; the page's players share one module. */
export function play(canvas: HTMLCanvasElement, document: Document, options?: MountOptions): Promise<Player>;
