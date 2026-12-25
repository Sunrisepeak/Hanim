# hanim-core consumer

A project outside the repository that depends on hanim's core alone (`default-features = false`) and `mlibs.utils`, by path, with no dev dependencies.

```sh
mlibs-devtools consumer hanim-core
mlibs-devtools consumer hanim-core --keep-project --output /tmp/hanim-core.report.xdef.json
```

The executable prepares a triangle-to-circle correspondence, samples one contour at six unordered times, compares bulk and streaming cubics, checks the endpoint boundaries and requires repeated seeks to give the same bits; a two-channel `Timeline` supplies progress and translation, and a log category writes real JSON-lines records.

- Runs dev and release through mcpp; `MCPP` selects the executable.
- Audits what mcpp resolved and compiled: exactly the consumer, `sunrisepeak.hanim` and the mlibs math, utils, memory and geom packages, with no UI, specification, testing, renderer or host packages; no repository source outside them.
- The repository's lock stays unchanged.

It does not exercise objects, the engine, a renderer or performance. Design: [hanim's core](../../../docs/core.md).
