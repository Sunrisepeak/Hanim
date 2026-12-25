// hanim.studio:lettering — words as outlines: what a document's `text` is made of, and the points a cloud takes along
// words. Set in Inter by mlibs.text through HarfBuzz; other scripts fall to the fonts the program carries.
module hanim.studio:lettering;

import std;
import mlibs.geom;
import hanim.document;

namespace hanim::studio {

// The text's pieces: whole, or one a letter or a word, each about its own middle (a line's middle is half its capitals' height).
[[nodiscard]] std::expected<std::vector<hanim::document::TextPiece>, std::string> lettering(const hanim::document::TextSpec& spec);

}  // namespace hanim::studio
