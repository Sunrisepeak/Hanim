# Consumer: hanim played and drawn

A project outside the repository that uses hanim with its feature `agent` and the bridge to mrender: an animation played by an agent's requests and drawn by the CPU renderer, with no window and no display.

```sh
mlibs-devtools consumer hanim-play --output report.xdef.json --keep-project
mcpp run --locked --profile release -- --time 0.5 --region 80,40,160,160 --out /tmp/frame.png     # in the project kept
mcpp run --locked --profile release -- --agent-review --bend 0.35 --out /tmp/review.png
```

- **Graph**: no interface, specification, testing or site package is resolved.
- **Pixels**: start, middle and end differ; a crop has its size; a retarget goes on from the pose it was at; each PNG has a sidecar with its objects, time, region and hash.
- **Review**: sixty-one frames forward and the same back, to the same bytes, for paths, properties, parts and channels.
- **Authority**: a session that may only read, a dry run, a foreign session, a revoked one and a capture denied each end as they should; a denied capture writes no file.

`--openas-package DIR` runs it against an unpacked openas instead of the indexed one. The host here is trusted by construction; it is a check, not a server.
