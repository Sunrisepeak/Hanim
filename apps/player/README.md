# hanim.player

hanim's animations played in a page: a document, a Lottie file or a state machine opened, played, sought and drawn on a canvas, as an npm package (`hanim-player`) of one WebAssembly program and a thin JavaScript module.

```js
import { play } from "hanim-player";

const player = await play(canvas, animation);          // `animation@1`, or a Lottie file
await player.seek(0.5);                                // any moment, in any order
const button = await play(canvas, machine, { sources: { rest, glow } });   // `machine@1`
button.set("hovered", true);
```

- **The studio's picture.** Documents are read by [`hanim.document`](../../modules/document) and drawn by mrender's raster, so a page shows what the studio renders headless, to the pixel.
- **Refused out loud.** A document with problems opens nothing and lists each at its JSON pointer (`error.problems`); what a Lottie file has that is not drawn is listed in `player.refused` ([hanim.lottie](../../modules/visual)).
- **Rests when still.** It asks for frames only while it plays and is on screen; a person who prefers reduced motion does not get autoplay.
- **An agent on the page** has the same operations: `load()` gives `operations` and `tools(catalog)` in WebMCP's shape; under Node `load()` and `draw()` need no page.

```sh
mcpp pack -p sunrisepeak.hanim.player --target wasm32-emscripten --profile web -o hanim-player.tar.gz
npm install ./hanim-player.tar.gz                      # the archive is the npm package; no dependency, no script
```

| 2026-12-22, bytes (gzip) | WebAssembly | JavaScript |
|---|---:|---:|
| `hanim-player` 0.1.0 | 1,706,756 (627,965) | 33,452 (7,306) |
| Rive 2.61.0, its lite runtime | 939,774 (387,563) | 49,201 (18,810) |

The program is 1.8 times Rive's, mostly framework code; [`size.budget.xdef.json`](size.budget.xdef.json) holds what is measured.

## Agent surface

The subject `player` (`hanim.player@1`; [catalog](player.ops.xdef.ts), [reference](src/catalog/player.ops.md)): `player.open`, `close`, `play`, `pause`, `seek`, `set`, `fire`, `state`; its clock is the page's. Natively it answers the same requests as lines on standard input.

## Limits

- A page refuses formulas, graphs, 3D worlds, combinations and relations: those need the studio's extensions.
- Pictures are drawn on the CPU, on the page's thread; a machine's bound properties are only read in `state`.

`mcpp test -p sunrisepeak.hanim.player` (the subject's contract and each kind of document; with `HANIM_PLAYER_PACKAGE`, the packed package in headless Chromium against the native pixels).
