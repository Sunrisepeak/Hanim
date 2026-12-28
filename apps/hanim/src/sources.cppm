// hanim.studio:sources — animation documents as a design's sources (D-160's L0; hanim's design adapter, D-204): the
// `*.animation.xdef.json` of a directory, for Live Design's history and a workspace (meng.agent's Workspace) to
// hold beside other domains. An edit is checked whole before anything is written — every document must read and
// open — and what runs is what the documents do: each one sampled at sixteen moments across its length, every
// object's drawn state hashed. Its contract is meng.agent.sources@1 (meng.agent.cts).
export module hanim.studio:sources;

import std;
import meng.agent;
import meng.agent.documents;
import mlibs.json;

namespace hanim::studio {

// A place in a document as the design service names it: the node a pointer into its value is in, and the rest of the
// pointer below it (`stem/objects/<id>`, `fill`).
[[nodiscard]] std::pair<std::string, std::string> node_place(std::string_view stem, const mlibs::json::Node& root, std::string_view pointer);

}  // namespace hanim::studio

export namespace hanim::studio {

class DocumentSources final : public meng::agent::Sources {
public:
    // The documents of `directory` (each `<name>.animation.xdef.json`, its own, and a project's in its `data/`); `writes`
    // where they are written off the caller's thread (none: written at once).
    explicit DocumentSources(std::filesystem::path directory, meng::agent::documents::Writes* writes = nullptr);
    [[nodiscard]] std::map<std::string, std::string> texts() override;
    // One document's text by its file name, as `texts()` has it, reading that file alone (none: not one of them).
    [[nodiscard]] std::optional<std::string> text(std::string_view name) const { return folder_.text(name); }
    // Every document read and opened first; a problem in one refuses the edit, its place said, nothing written. A file
    // an earlier write could not keep is written first: failing still, the edit is refused with why.
    // Then each that differs written, each no longer among them removed: {"changed":[…],"removed":[…]}.
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason reason) override;
    // The glTF files the documents name, by the names they call them, and what a .gltf names beside it; each read and put
    // in the documents' directory (a name out of it, or hidden, refused).
    [[nodiscard]] std::map<std::string, std::string> files() override;
    // The same of these documents' texts (by any name): what a design beside these, made in code, names.
    [[nodiscard]] std::map<std::string, std::string> files_named(const std::map<std::string, std::string>& texts);
    [[nodiscard]] std::expected<std::string, std::string> file_bytes(std::string_view name) override;
    std::expected<void, std::string> bring_file(std::string_view name, std::string_view bytes) override;
    // What the documents do: each sampled at sixteen moments (a loop without end: its first ten seconds), hashed.
    [[nodiscard]] std::string state() override;
    // Three states merged as documents are made (the plan 2026-12-21's MK2): each document's JSON by mlibs.json's
    // three-way merge (objects and world nodes by id, the program's steps by place), applied as edits to ours' text so
    // its form is kept; a document one side added or removed (the other leaving it as it was) taken. A place changed
    // apart is a conflict at its node's address (`<doc>/objects/<id>`, `<doc>/world/<id>`, `<doc>/program/<i>/…`), its
    // pointer below the node as the property, and `document.set` by file and pointer to take theirs. Error: a merged
    // document that does not read or open.
    [[nodiscard]] std::optional<std::expected<meng::agent::Merged, std::string>> merge(const std::map<std::string, std::string>& base,
                                                                                    const std::map<std::string, std::string>& ours,
                                                                                    const std::map<std::string, std::string>& theirs) override;

    // Where the document of a file name is, or goes.
    [[nodiscard]] std::filesystem::path file(std::string_view name) const { return folder_.file(name); }

private:
    meng::agent::documents::Folder folder_;
    meng::agent::documents::FileHashes hashes_;
};

}  // namespace hanim::studio
