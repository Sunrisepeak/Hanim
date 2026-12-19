// hanim-devtools: hanim's tool (design 2026-12-17 §5.1, D-312) — the repositories' common commands for this
// repository: the lint, ci and its lanes, govern, api, docs, closure, llvm, consumer, gpu, lead, incremental, rename.
import std;
import mlibs.devtools.program;

int main(int argc, char** argv) {
    return mlibs::devtools::program::main(argc, argv, "hanim-devtools", "Hanim's tool: the repositories' common commands for this repository",
                                          mlibs::devtools::program::generic());
}
