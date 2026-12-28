# The agent surface

The stage is a `Subject` of the agent kernel ([meng.agent](https://github.com/meng-engine/magent/blob/main/)): `hanim::agent::Stage`, module
`hanim.agent`, feature `agent`; a consumer of the engine alone links none of it. Its operations are `hanim.control`'s
catalog, [hanim.ops.xdef.ts](../hanim.ops.xdef.ts) (the table and listings in `src/agent/` are generated), and their
order of use is [hanim.ops.md](../src/agent/hanim.ops.md). The typed entrance for a native host is
`hanim::control::Controller`, with the same catalog. Every operation is decided by openas first.

| | |
|---|---|
| Subject and addresses | `animation`, interface `hanim.animation@0.1`. A playback is `{"slot": …, "generation": …}` as `animation.play` and `animation.list` give it; a program is the name its owner offered it under (`Stage::offer`) |
| State | The engine's time and every playback's state, position, rate and progress; the hash covers those |
| Observation | `animation.list`, `animation.inspect`, `animation.plan` and `animation.prepare` (a program's duration and markers) |
| Control | `animation.play`, `pause`, `resume`, `reverse`, `rate`, `cancel` (held, or back to the first pose), `release` |
| Time | `animation.seek` (seconds) and `animation.seek-progress` (0 to 1): a playback sought to a position is that position's pose; the engine's clock is its owner's (`Engine::advance`) |
| Budgets | `ProgramLimits` bound a program, `EngineLimits` the engine |
| Not here | Preview (a branch without touching the playback), causes (which layers gave a value) and source (from a drawn part back to its animation): `capabilities` says so and the contract suite reports them unsupported. A program is a C++ builder or a document offered by name, not request data |

## The native adapter

```cpp
auto access = std::make_shared<meng::agent::control::Access>(meng::agent::control::policy_for_profile("dev"));
meng::agent::control::InvocationContext context;
hanim::control::Controller controller(engine, access, context);
meng::agent::control::Invocation request{.actor = {openas::Kind::agent, "animator", {}}, .remote = true,
                                         .access = access, .session = access->open_session()};
auto current = controller.list(request);                  // check current, current->executed, current->value
```

The Controller borrows the Engine and context, which must outlive it, and is synchronous and serial. It owns no event
loop or thread. A transport validates its own payloads and binds actor, session and remote metadata; an Invocation is
not an authentication token.

| Operations | Effect |
|---|---|
| `animation.prepare`, `list`, `inspect`, `plan` | read |
| `animation.play`, `seek`, `seek-progress`, `pause`, `resume`, `reverse`, `rate` | reversible |
| `animation.cancel`, `release` | irreversible |

- `Reply<T>` is a receipt or `Failure`. An admitted dry run returns `executed=false` with no value, reads included:
  it previews admission only. `Failure::admission` keeps `ask` apart from `refuse`; only `run` reaches the Engine, and
  `Failure::engine` keeps the Engine's refusal. Permissions are checked before handles are queried.
- Reversibility is openas classification, not an undo journal; the host keeps what it needs to undo.
- Admission belongs to `meng.agent.control`'s `OperationScope`: it binds the originating actor and session before
  callbacks, keeps authority on nested calls, and revoked or foreign sessions are refused. A UI host carries its own
  invocation into an engine with `omui::to_control_invocation`.
- Trace spans and refusals are under `hanim.control`.

Objects, resource access lists, automatic history and asynchronous cancellation are not covered. A headless review
prepares, inspects, seeks intermediate times, captures through a renderer under the same scope, replays backwards and
releases; [tools](../tools) and [hanim-play](../tools/consumers/play/README.md) do this. Tests:
`mcpp test -p sunrisepeak.hanim.studio` ([stage_test](../apps/hanim/tests/stage_test.cpp): the agent contract's suite
on a stage, then a program played by name, sought, paused and released).
