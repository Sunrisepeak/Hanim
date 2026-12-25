// hanim.studio:format — the document's format told a part at a time: what a reader who has never seen one asks for as they
// need it (`document.format`), a line each until a part is named. Each part's examples are read by the reader itself in
// its test, and between them they name every shape and every step there is.
module hanim.studio:format;

import std;

namespace hanim::studio {

struct FormatPart {
    std::string_view name, line;  // "text": words, whole or a letter at a time
    std::string_view told;        // the part whole
    std::string_view example;     // a document's members it shows: read as it is in the test
};
[[nodiscard]] std::span<const FormatPart> format_parts() noexcept;

}  // namespace hanim::studio
