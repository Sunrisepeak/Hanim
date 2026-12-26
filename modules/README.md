# modules

hanim's packages beside its core, a directory each, each with the reason it is a package of its own. Packages are `sunrisepeak.hanim.<name>`, modules `hanim.<name>`. The core is the repository's root package ([src](../src)); the command is [apps/hanim](../apps/hanim).

| Directory | Package | Why a package |
|---|---|---|
| [visual](visual) | `sunrisepeak.hanim.visual`: morphs between two drawings (`hanim.visual`) and a program's frames recorded (`hanim.render.vector`) | the bridge to mrender: every tie of hanim to the renderer is here, the core knows none |
| [document](document) | `sunrisepeak.hanim.document`: an animation as a document — read, made in an engine, recorded at any moment (preview) | a JSON reader, which the core never takes; the studio's text engine and mesh pass, which a page's player never takes |
| [scene](scene) | `sunrisepeak.hanim.scene`: a frame's channels onto mrender's 3D scene (nodes, materials, morph weights), a camera's pose as its view (experimental) | mrender's 3D scene and mesh pass, which the engine and the plane's bridge do not carry |
| [math](math) | `sunrisepeak.hanim.math`: mathematical pictures as objects — axes, number lines and planes, graphs, parametric curves, vector fields (experimental) | the text layer's formula layouts it reads (the content layer), which the core and the engine never take |
| [rhi](rhi) | `sunrisepeak.hanim.rhi`: shape morphs sampled in batches on a device | `mlibs.rhi` and a shader build stage (Slang) |
| [skeleton](skeleton) | `sunrisepeak.hanim.skeleton` and its suite `skeleton/cts`: skeletal animation as channels | ACL and glTF, third-party libraries |
