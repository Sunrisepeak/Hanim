// hanim-player — hanim's animations in a page.
//
//     import { play } from "hanim-player";
//     const player = await play(canvas, document);      // an animation@1 or a machine@1, an object or its text
//     await player.seek(0.5);
//     await player.set("hovered", true);                // a machine's input
//
// `load()` gives the module itself: its operations (`operations`: a method each, from the catalog), the same as tools
// for an agent on the page (`tools`), and pictures without a canvas (`draw`) — under Node too.
import program from "../bin/hanim-player.js";
import { bind } from "../src/catalog/player.ops.js";

// A request refused or failed: what the player said, with the document's problems when it has them.
export class PlayerError extends Error {
  constructor(record, data) {
    super(record.text);
    this.name = "PlayerError";
    this.code = record.code;
    this.hint = record.hint;
    this.problems = data?.problems ?? [];
  }
}

const seconds = () => performance.now() / 1000;

export class Runtime {
  #module;
  #clock;
  #changed = new Set(); // called after every operation: a canvas may have a new picture to show

  constructor(module, clock) {
    this.#module = module;
    this.#clock = clock;
    this.operations = bind(async (name, args) => {
      const records = this.#request({ op: name, ...args });
      const data = records.findLast((record) => record.kind === "data")?.data;
      const failed = records.find((record) => record.kind === "error");
      if (failed) throw new PlayerError(failed, data);
      for (const show of this.#changed) show();
      return data;
    });
  }

  // A request's records.
  #request(request) {
    const line = this.#module.stringToNewUTF8(JSON.stringify(request));
    try {
      const said = this.#module.UTF8ToString(this.#module._hanim_player_request(line, this.#clock()));
      return said.split("\n").filter(Boolean).map((record) => JSON.parse(record));
    } finally {
      this.#module._free(line);
    }
  }

  /** The operations as tools for an agent on the page, in WebMCP's shape: `catalog` is `hanim-player/catalog`. */
  tools(catalog) {
    return catalog.tools.map(({ name, description, inputSchema }) => ({
      name,
      description,
      inputSchema,
      execute: (args) => this.operations[name.slice(name.indexOf(".") + 1)](args),
    }));
  }

  /** A player's picture now, `scale` pixels a unit of its document: null when it is the one drawn last. */
  draw(player, scale = 1) {
    const drawn = this.#module._hanim_player_draw(player, this.#clock(), scale);
    if (drawn < 0) throw new Error(this.#module.UTF8ToString(this.#module._hanim_player_error()));
    if (drawn === 0) throw new RangeError(`no player ${player}`);
    if (drawn === 1) return null;
    const width = this.#module._hanim_player_width(), height = this.#module._hanim_player_height();
    const at = this.#module._hanim_player_pixels();
    return { width, height, data: new Uint8ClampedArray(this.#module.HEAPU8.buffer, at, width * height * 4).slice() };
  }

  /** Whether a player plays: an animation at its end does not. */
  playing(player) {
    return this.#module._hanim_player_playing(player) !== 0;
  }

  /** A document played on a canvas: `play` with this module. */
  async mount(canvas, document, { sources, play = !matchMedia("(prefers-reduced-motion: reduce)").matches, speed, scale = devicePixelRatio, fit = true } = {}) {
    const opened = await this.operations.open(sources ? { document, sources } : { document });
    return new Player(this, this.#changed, canvas, opened, { play, speed, scale, fit });
  }
}

/** A document on a canvas. Its frames are the browser's: none while nothing moves, nor while the canvas is off screen. */
export class Player {
  #runtime;
  #changed;
  #canvas;
  #scale;
  #frame = 0;
  #seen = true;
  #watch;
  #show = () => {
    if (!this.#frame && this.#seen && !this.closed) this.#frame = requestAnimationFrame(() => this.#draw());
  };

  constructor(runtime, changed, canvas, opened, { play, speed, scale, fit }) {
    Object.assign(this, opened); // player, kind, size, duration, markers, inputs, sources
    this.closed = false;
    this.#runtime = runtime;
    this.#changed = changed;
    this.#canvas = canvas;
    this.#scale = scale;
    if (fit && !canvas.style.width) {
      canvas.style.width = `${this.size[0]}px`;
      canvas.style.aspectRatio = `${this.size[0]} / ${this.size[1]}`;
    }
    this.#watch = new IntersectionObserver((entries) => {
      this.#seen = entries[entries.length - 1].isIntersecting;
      this.#show();
    });
    this.#watch.observe(canvas);
    changed.add(this.#show);
    this.#draw();
    if (play) this.play(speed);
  }

  #draw() {
    this.#frame = 0;
    const picture = this.#runtime.draw(this.player, this.#scale);
    if (picture) {
      const { width, height, data } = picture;
      if (this.#canvas.width !== width || this.#canvas.height !== height) Object.assign(this.#canvas, { width, height });
      this.#canvas.getContext("2d").putImageData(new ImageData(data, width, height), 0, 0);
    }
    if (this.#runtime.playing(this.player)) this.#show();
  }

  #do(operation, args) {
    return this.#runtime.operations[operation]({ player: this.player, ...args });
  }

  play(speed) {
    return this.#do("play", speed === undefined ? {} : { speed });
  }
  pause() {
    return this.#do("pause");
  }
  seek(time) {
    return this.#do("seek", { time });
  }
  set(input, value) {
    return this.#do("set", { input, value });
  }
  fire(input) {
    return this.#do("fire", { input });
  }
  state() {
    return this.#do("state");
  }
  async close() {
    if (this.closed) return;
    this.closed = true;
    cancelAnimationFrame(this.#frame);
    this.#watch.disconnect();
    this.#changed.delete(this.#show);
    await this.#runtime.operations.close({ player: this.player });
  }
}

/** The module, made: its program fetched beside this file, or given (`wasm`: its bytes; `locate`: a file's address). */
export async function load({ wasm, locate, clock = seconds } = {}) {
  return new Runtime(await program({ ...(wasm && { wasmBinary: wasm }), ...(locate && { locateFile: locate }) }), clock);
}

let shared;
/** A document played on a canvas; the page's players share one module. */
export async function play(canvas, document, options) {
  shared ??= load();
  return (await shared).mount(canvas, document, options);
}
