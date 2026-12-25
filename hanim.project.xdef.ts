// Who hanim is (D-208): read by the lint (the projects' order) and the rename command.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "hanim",
    display: "hanim",
    summary: "A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.",
    packages: "hanim",
    programs: ["hanim"],
    tier: "foundation",
    layer: 2,
    repository: "https://github.com/Sunrisepeak/hanim",
    dependsOn: ["mlibs", "magent", "mrender"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        // The layout of a repository (D-327): the core at the root (the core, the engine, the timeline: gfx, on mlibs
        // alone), the modules below it (the bridge to mrender, the device kernels, skeletons: gfx), the hanim command
        // in apps/ (D-82). The mathematical pictures (modules/math) read the text layer's formula layouts: content, as
        // mrender's text is (design 2026-12-20 §25.2).
        layers: { ".": "gfx", modules: "gfx", "modules/math": "content", apps: "tools", tools: "tools", tests: "app" },
        deterministic: ["."],
        closures: [
            // hanim by default is its core and engine: the timeline and the stage as an agent's subject are features a
            // consumer asks for; the bridge to mrender is modules/visual
            { package: "sunrisepeak.hanim", never: ["omui", "meng.agent", "mlibs.json", "mlibs.xdef", "meng.agent.control", "mrender", "meng.matter", "meng.cellular"] },
            // skeletal animation by default is its channels, ACL and the player: glTF (mrender.asset) and the subject are features
            { package: "sunrisepeak.hanim.skeleton", never: ["omui", "mrender", "meng.agent", "mlibs.json", "meng.agent.control", "meng"] },
        ],
        // Every package says how an agent reaches what it holds (D-174): the core, its modules, the command, the tool.
        agentSurface: ["."],
        scripts: [
            { pattern: "modules/document/typescript/*.js", kind: "script-module", why: "the module \"hanim\": what an animation made in code imports" },
            { pattern: "apps/player/js/*.js", kind: "platform-glue", why: "the page's player: what a page imports, its canvas and its frames, in the browser's own language" },
            { pattern: "apps/player/src/catalog/*.js", kind: "platform-glue", why: "its operations as methods, generated from the catalog by ops-gen" },
            {
                pattern: "tests/core/data/gen_math_reference.py",
                kind: "reference",
                why: "the reference values hanim.core's math is held to, computed independently of the code it checks",
            },
        ],
    },
});
