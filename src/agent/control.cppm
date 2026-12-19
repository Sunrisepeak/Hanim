export module hanim.control;
import std;
export import hanim.engine;
export import meng.agent.control;
export import :catalog;  // generated from hanim.ops.xdef.ts (ops-gen)

export namespace hanim::control {
// The catalog's entries: names, openas effects, parameters, results, costs, undo.
[[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() noexcept;
enum class Error : std::uint8_t { admission, engine };
struct Failure {
    Error code = Error::admission;
    openas::Decision decision = openas::Decision::refuse;
    std::optional<EngineFailure> engine;
};
template<class T> struct Receipt { bool executed = false; std::optional<T> value; };
template<> struct Receipt<void> { bool executed = false; };
template<class T> using Reply = std::expected<Receipt<T>,Failure>;

// Borrowed Engine/context; both must outlive this serial control adapter.
// Trusted hosts supply Access and session handles; no sessions or transport
// are created here. Share the context with dependent renderer/tool operations.
class Controller {
public:
    Controller(Engine& engine,std::shared_ptr<const meng::agent::control::Access> access,
               meng::agent::control::InvocationContext& context) : engine_(engine),access_(std::move(access)),context_(context) {}
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
    [[nodiscard]] Reply<PreparedProgram> prepare(const meng::agent::control::Invocation&,const Program&,ProgramLimits = {});
    [[nodiscard]] Reply<PlaybackRef> play(const meng::agent::control::Invocation&,const Program&,ProgramLimits = {});
    [[nodiscard]] Reply<PlaybackRef> play(const meng::agent::control::Invocation&,PreparedProgram);
    [[nodiscard]] Reply<std::vector<PlaybackInfo>> list(const meng::agent::control::Invocation&);
    [[nodiscard]] Reply<PlaybackInfo> inspect(const meng::agent::control::Invocation&,PlaybackRef);
    [[nodiscard]] Reply<PreparedProgram> plan(const meng::agent::control::Invocation&,PlaybackRef);
    [[nodiscard]] Reply<void> seek(const meng::agent::control::Invocation&,PlaybackRef,seconds);
    [[nodiscard]] Reply<void> seek_progress(const meng::agent::control::Invocation&,PlaybackRef,double);
    [[nodiscard]] Reply<void> pause(const meng::agent::control::Invocation&,PlaybackRef);
    [[nodiscard]] Reply<void> resume(const meng::agent::control::Invocation&,PlaybackRef);
    [[nodiscard]] Reply<void> reverse(const meng::agent::control::Invocation&,PlaybackRef);
    [[nodiscard]] Reply<void> rate(const meng::agent::control::Invocation&,PlaybackRef,double);
    [[nodiscard]] Reply<void> cancel(const meng::agent::control::Invocation&,PlaybackRef,CancelMode = CancelMode::hold);
    [[nodiscard]] Reply<void> release(const meng::agent::control::Invocation&,PlaybackRef);
private:
    Engine& engine_;
    std::shared_ptr<const meng::agent::control::Access> access_;
    meng::agent::control::InvocationContext& context_;
};
}
