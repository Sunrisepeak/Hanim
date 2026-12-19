# tests

Tests across members; each package's own tests are in its `tests/`.

| Directory | |
|---|---|
| [consumers](consumers) | Out-of-tree consumer probes, each a fresh project that depends on hanim as a user's does: `core` (the core alone), `features` (each feature's source and dependency closure), `play` (playback with the renderer), `api-probe` (the public surface) |
