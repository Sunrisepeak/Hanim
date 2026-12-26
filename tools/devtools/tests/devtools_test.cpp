// hanim-devtools: its command line is the repositories' common commands (mlibs.devtools); what this repository's CI
// runs — the lint, CI's lanes, govern, the surfaces and the pages — is among them.
import std;
import mcpplibs.mtest;
import mlibs.devtools.program;

using namespace mcpplibs::mtest;

static UTest cases{"sunrisepeak.hanim.devtools", [] {
    "the program's commands: the lint, CI's lanes, govern, the exported surfaces and the pages"_test = [] {
        const auto commands = mlibs::devtools::program::generic();
        for (const std::string_view name : {"lint", "ci", "govern", "api", "docs"})
            expect(std::ranges::any_of(commands, [&](const auto& command) { return command.app.name() == name; })) << name;
    };
}};
