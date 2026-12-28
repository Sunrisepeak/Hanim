# hanim.studio examples

Animations to copy, each a document (`<name>.animation.xdef.json`) built from hanim's recipes, read, opened and drawn by [studio_test](../tests/studio_test.cpp). Change shapes and timings, then `hanim document.check --file …` and `hanim document.render --file … --frames 8`. Each strip is that output. A film cut from documents: [One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot).

| Example | What it shows | Uses |
|---|---|---|
| [attention-button](media/attention-button.strip.png) | A call to action stretches like rubber and its arrow nudges twice | `rubber_band`, `nudge` |
| [bounce](media/bounce.strip.png) | A ball drops, bounces lower, rolls into a box and becomes it; a star springs open | `drop`, `morph`, spring `scale_to`, `wobble` |
| [card-shuffle](media/card-shuffle.strip.png) | Three cards are dealt, reordered, two exchange places | `rise_in`, `reorder`, `swap` |
| [confetti](media/confetti.strip.png) | Pieces drop in, spinning, and settle | `drop_in`, `spin`, `stagger` |
| [error-shake](media/error-shake.strip.png) | A field refuses its input: shake and tint, a hint, a blinking caret | `shake`, `fill_to`, `blink` |
| [flash-alert](media/flash-alert.strip.png) | A warning zooms in and flashes three times | `zoom_in`, `flash` |
| [formula-morph](media/formula-morph.strip.png) | x² becomes x³ with only the exponent moving; a fraction's bar stretches | `formula`, `morph` |
| [graph-wave](media/graph-wave.strip.png) | A number plane with two functions fades in and nudges | `graph`, `fade_in` |
| [idle-cloud](media/idle-cloud.strip.png) | An idle scene: a cloud bobs, the sun turns | `bob`, `spin` |
| [like-heart](media/like-heart.strip.png) | A heart pops in and beats; sparks rise away | `pop_in`, `heartbeat`, `rise_out` |
| [live-shapes](media/live-shapes.strip.png) | The four ways two outlines make one, live, while the cards turn | `combine`, `morph` |
| [loader-dots](media/loader-dots.strip.png) | Three dots bob one after another | `bob`, `stagger` |
| [logo-reveal](media/logo-reveal.strip.png) | The mark spins in, the words slide in, the mark breathes | `spin_in`, `slide_in`, `breathe` |
| [menu-open](media/menu-open.strip.png) | A menu unfolds, its items slide in, then it folds away | `unfold_in`, `fold_out` |
| [notification-badge](media/notification-badge.strip.png) | The bell swings, the badge pops in and does a tada | `swing`, `pop_in`, `tada` |
| [orbit-atom](media/orbit-atom.strip.png) | The nucleus breathes, electrons orbit at their own pace | `breathe`, `orbit` |
| [page-transition](media/page-transition.strip.png) | The old page slides away, the new one slides in | `slide_out`, `slide_in` |
| [picture-in-picture](media/picture-in-picture.strip.png) | Two animations inside one, each in a rounded box, looping | `picture` |
| [play-pause](media/play-pause.strip.png) | A play button pops in and morphs into pause | `pop_in`, `morph` |
| [progress-steps](media/progress-steps.strip.png) | Steps completed one by one, the last celebrated | `fill_to`, `tada` |
| [sign-off](media/sign-off.strip.png) | A name rises, is underlined, a seal drops on | `write_in`, `drop_in`, `unwrite` |
| [sine-draws-itself](media/sine-draws-itself.strip.png) | A dot goes round a circle and its height draws the sine | `at`, `line`, `trace`, `orbit` |
| [spark-and-label](media/spark-and-label.strip.png) | A spark flies through a 3D scene; a ring, a label and its way follow it | `at` node, `trace`, emitter |
| [success-check](media/success-check.strip.png) | A disc pops in, the check is written, the disc pulses | `pop_in`, `write_in` |
| [toast](media/toast.strip.png) | A toast rises, its icon pulses, waits, sinks away | `rise_in`, `wait`, `sink_out` |
| [typing-indicator](media/typing-indicator.strip.png) | A bubble pops in, its dots blink in turn | `pop_in`, `blink` |
| [world-orbit](media/world-orbit.strip.png) | A crate, a ball, a surface and axes under an orbiting camera | `world`, `camera_orbit` |
| [character-reach](media/character-reach.strip.png) | A figure walks in, its head and hand following a ball | `character` |
| [character-walk](character-walk.animation.xdef.json) | A figure walks in, waves and runs on | `character`: `goes`, `gaits` |
| [following-camera](media/following-camera.strip.png) | A camera goes with a figure that walks, then runs | `camera_through`, `camera_hand` |
| [throw-and-catch](media/throw-and-catch.strip.png) | A figure throws a light and catches it with the other hand | `place_through`, `place_to` |

`reel.timeline.xdef.json` places `bounce`, `card-shuffle` and `confetti` one after another on a video track (ten seconds at 30 frames a second); `timeline.check`, `at` and `edit` work on it. `button.machine.xdef.json` and `arm.rig.xdef.json` are a state machine and a rig.
