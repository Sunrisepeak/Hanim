# hanim's tools

This repository's own tools (D-327): not given to users, not depended on from outside.

| Directory | |
|---|---|
| [devtools](devtools) | `hanim-devtools`: the repositories' common commands for this repository (lint, tests through the governor, API listings, CI plans) |
| `consumers` | Out-of-tree consumer probes, each a fresh project that depends on hanim as a user's does (`hanim-devtools consumer`): `core`, `features`, `play`, `api-probe` |
