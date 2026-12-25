// The module "hanim" scripts import, as the build carried it (build.mcpp).
module hanim.document;

import std;
import :typescript;

namespace hanim::document {

std::string_view typescript() noexcept { return std::ranges::find_if(typescript_files, [](const auto& file) { return file.first.ends_with(".js"); })->second; }

std::string_view typescript_types() noexcept { return std::ranges::find_if(typescript_files, [](const auto& file) { return file.first.ends_with(".d.ts"); })->second; }

}  // namespace hanim::document
