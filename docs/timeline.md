# The timeline in depth

The timeline every editor shares: a video editor's, a sequencer's, an animation editor's, `gongfu.studio`'s. It takes the standard library, [hanim.core](../src/core) (its eases and keyed tracks) and [mlibs.json](https://github.com/meng-engine/mlibs/blob/main/modules/base/json).

```cpp
import hanim.timeline;
namespace tl = hanim::timeline;

auto t = tl::read_timeline(json, "promo.timeline.xdef.json");   // every problem at its JSON pointer, line and column
std::vector<tl::Playing> now;
tl::playing(*t, t->rate.frame_time(90), now);              // which clips, where in their sources, at what level
auto undo = tl::apply(*t, *tl::split(*t, 0, 0, mlibs::time::flicks_per_second));   // a change gives back its inverse
tl::apply(*t, *undo);                                            // and the timeline is exactly as it was
```

- **Exact time.** Times are flicks, 1/705,600,000 of a second. Every common frame rate (24 to 120, and the NTSC 1000/1001 rates) and sample rate (44.1, 48, 96 kHz) divides a second into a whole number of them, so a frame or a sample is never a rounding and two machines agree on every edit.
- **What a timeline holds.** Tracks of a kind (video, audio, animation, events) hold clips in order, never overlapping. A clip is a piece of a source placed `at` for a `length`, starting `in` into its source at a `speed`, with a `level` (opacity or gain), fades with an ease, and properties keyed over its own time with hanim's curves. Markers name moments.
- **What plays when.** `playing` answers, for a moment, each clip that covers it: where in its source and at what level. It refills one list, so a player calling it every frame reuses it. `Clip::value` gives a keyed property at a moment.
- **Edits that undo exactly.** Every change is made of three steps (insert, remove, replace a clip). `apply` makes a change, each step keeping its track in order and without overlap, and answers the change that undoes it. A change that cannot be made is not made at all. The usual edits are built from the steps: insert, remove, ripple remove, move (to a track of the same kind), trim (the source staying under the same time), stretch (all it holds faster or slower) and split (the second half going on where the first stopped). They fit the runtime's reversible actions: an edit's inverse is its undo.
- **The file.** `*.timeline.xdef.ts` (`defineTimeline({ name, rate, size, markers, tracks })`, imported from `"hanim/define"`, whose kinds and TypeScript declarations are `hanim.timeline:define`'s) is written for people and agents; the library reads the JSON it evaluates to . Times are text: `90f` (frames), `1.5s`, `250ms`, or `123fl` (flicks) for a time that is neither. Every problem is reported at its line and column with the nearest right word, and what `write_timeline` writes (JSON) reads back as itself.

- **A show directed from what changed.** `direct(beats, width, height, rules)` makes a show's timeline from the beats of a history — each beat what it shows, its words, the regions of the frame its pixels changed, its nodes by what happened to them — measured by whoever holds the history (omui measures a design's). Four conventional tracks: `states` (a clip a beat; its name the transition into it, a registered recipe's name: `settle_in`, `fade_out`, the theme's `morph`), `camera` (`x`, `y`, `zoom` keyed, eased as navigation), `captions` (a clip a group of words), and a marker at each beat for a score's beats. A beat lasts by the share of the frame it changed, between `shortest` and `longest`; one with no visible change lasts `still` (0.3 s) and its words join the next visible beat's, whose group lasts long enough to read them; a small change is pushed in on so its longer side fills a third of the frame's shorter side, the picture kept inside the frame, and the camera stays for a next place close by. A beat measured with how long its change is seen to move at its transition's own pace carries it on its `states` clip (`moving`, seconds): a player paces the transition to fill the beat. Its sound, when the rules give one: `score` (a music file) under the whole show as a `music` track, and `cue` (a sound's name) on each visible beat's first frame as an `sfx` track of `sound:<name>` clips — the format a film's sound is read from. A pure function: the same beats and rules give the same timeline to the bit (its written text's hash is pinned). The rules are data, every one with a default: `read_direction` reads `{ "$format": "direction@1", "direction": { … } }`, each problem at its place.

Tests (`mcpp test -p sunrisepeak.hanim`, tests/timeline): exact frame and sample times; times as text both ways; reading, and what plays at moments (fades, half speed, eased keys); located problems; each edit, its undo and its redo restoring the file's very text, and refused edits leaving it as it was; a minute of frames hashed, the same on GCC, LLVM and wasm.

## Optional adapters

| Package | Purpose |
|---|---|
| [audio](https://github.com/meng-engine/meng/blob/main/modules/kernel/audio/timeline) | Frozen keys/clip fades on an audio sample clock; read-only visual queries and the mixer's prepared gain source. Neither parent imports the adapter. |

Without a GUI: the [hanim command](../apps/hanim)'s subject `timeline` (module `hanim.timeline.tool`) — a timeline checked, read at a moment, edited and an edit taken back, with its operations' catalog (`timeline.ops.xdef.ts`):

```sh
xdef snapshot showcase/promo-video/short.timeline.xdef.ts --write   # the JSON it works on
hanim timeline.check --file short.timeline.xdef.json                # tracks, clips, markers, length — or every problem at its pointer
hanim timeline.at --file short.timeline.xdef.json --time 1s         # what plays: each clip, where in its source, at what level
hanim timeline.edit --file short.timeline.xdef.json --edit split --track 0 --clip 0 --at 15f
hanim timeline.undo --file short.timeline.xdef.json                 # the file's text before the edit, exactly
```

The edit `keys` replaces a clip's keyed property (`--property opacity --keys '[[0,0],[0.5,1,"out_cubic"]]'`: seconds over the clip's own time, a value, the ease to the next key; no keys remove it). Over a directory the subject is designed: a clip's properties include each keyed property as `keys.<name>`, typed `keys`, its `write` that edit, so a dope sheet moves and scales keys of any clip by the property's own request.

An edit refused (outside its clip, an overlap) leaves the file as it was; the text before each edit is kept beside the file (`.<file>.history.xdef.jsonl`, the last 64).
