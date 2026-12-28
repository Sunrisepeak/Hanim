# hanim.skeleton.cts

The conformance suite of skeletal animation: a crowd of characters held to the world contract (`hanim.skeleton@1`) and the characters as a subject held to the agent contract, with the procedural biped the tests and benchmarks play.

```cpp
mlibs::cts::against({.subject = "hanim.skeleton"},
                    [] { hanim::skeleton::cts::declare(hanim::skeleton::cts::Family{}); });
```

| It offers | What |
|---|---|
| `declare(Family)`, `declare(Seeking)` | The world contract: the same steps, the same bits on any number of workers; an image restored runs on; a branch runs alike |
| `biped`, `rig`, `machine`, `strides`, `stroller`, `strolls` | A biped of 23 joints (or more), clips made from formulas, a state machine, blend spaces and a matching table |
| `crowd`, `striders`, `cutters`, `standers`, `wanderers` | Crowds with fades, blend spaces, inertial cuts, standing feet and motion matching |
| `mannequin()` | The biped with a skinned body as `.glb` bytes, the same on every machine |

The suite is for tests and benchmarks only; a package of its own so that the skeletal core carries no test framework.
The design is in [docs/skeleton.md](../../../docs/skeleton.md).

`mcpp test -p sunrisepeak.hanim.skeleton.cts`
