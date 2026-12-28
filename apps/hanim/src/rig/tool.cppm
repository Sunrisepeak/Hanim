// hanim.rig.tool — hanim's two-dimensional rigs (hanim.skeleton.rig; `<name>.rig.xdef.json`, kind rig@1) as an agent's
// subject, `rig`: its catalog's operations (rig.ops.xdef.ts) — a rig checked, posed at a moment of a clip, changed at
// a JSON pointer. The `hanim` command serves it beside `document`, `timeline` and `machine`.
//
// Over a directory it is also a designed subject (meng.agent.design@1): each rig's bones, slots, skins and their
// attachments (regions, meshes, masks), constraints and clips with their tracks as nodes — `<r>/bones/<name>`,
// `<r>/slots/<name>`, `<r>/skins/<skin>/<i>`, `<r>/ik/<name>`, `<r>/clips/<clip>/<bones|slots|deforms|ik>/<i>` —, their
// properties typed and written by `rig.set`, the structure by `rig.insert`, `remove` and `move` (the shared changes
// of meng.agent.documents), every edit read whole before it is written; a rig's time is its clips', a clip's its tracks and
// keys; its picture is the pose at a moment, the masks laid as track mattes and the bones over it. A generic editor
// shows and edits it as it is.
export module hanim.rig.tool;

import std;
export import meng.agent;
import meng.agent.documents;
export import :catalog;

export namespace hanim::rig::tool {

class Rigs final : public meng::agent::documents::Designed {
public:
    // The rigs of `directory` (its own *.rig.xdef.json), designed; a request's relative file is its, and so are the
    // pictures the attachments name (PNG; one not there is drawn in its colour alone). None: each request names its
    // file, no design.
    explicit Rigs(std::filesystem::path directory = {});

    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // The design (over a directory).
    [[nodiscard]] meng::agent::Facets facets() const noexcept override {
        return {.sources = true, .operations = true, .structure = true, .properties = true, .preview = true, .time = true};
    }
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    // A rig (`<r>`, the setup pose) or one of its clips (`<r>/clips/<clip>`, at `time`), framed by where it goes over
    // the clip, `scale` pixels a unit.
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    // What drew a pixel of that picture at scale 1: the attachment, its slot, the slot's bone.
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;

private:
};

}  // namespace hanim::rig::tool
