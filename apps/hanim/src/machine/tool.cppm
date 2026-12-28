// hanim.machine.tool — hanim's animation state machines (hanim.machine; `<name>.machine.xdef.json`, kind machine@1) as
// an agent's subject, `machine`: its catalog's operations (machine.ops.xdef.ts) — a machine checked, tried at a moment
// of its trial, changed at a JSON pointer. The `hanim` command serves it beside `document` and `timeline`.
//
// Over a directory it is also a designed subject (meng.agent.design@1): each machine's inputs, states (nested as the
// chart nests them), transitions, bindings and trial as nodes — `<m>/inputs/<name>`, `<m>/states/<name>/<child>…`,
// `<m>/transitions/<i>`, `<m>/bindings/<i>`, `<m>/trial/<i>` —, their properties typed and written by `machine.set`,
// the structure by `machine.insert`, `remove` and `move`, every edit read whole before it is written; a machine's
// time is its trial's: when each state is active (a span each time it is), each write a marker. A generic editor
// shows and edits it as it is.
export module hanim.machine.tool;

import std;
export import meng.agent;
import meng.agent.documents;
export import :catalog;

export namespace hanim::machine::tool {

class Machines final : public meng::agent::documents::Designed {
public:
    // The machines of `directory` (its own *.machine.xdef.json), designed; a request's relative file is its. None:
    // each request names its file, no design.
    explicit Machines(std::filesystem::path directory = {});

    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The design (over a directory).
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = false, .time = true};
    }
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;

private:
};

}  // namespace hanim::machine::tool
