// Who hanim is (D-208): read by the lint (the projects' order) and the rename command.
import { defineProject } from "mlibs/define";

export default defineProject({
    name: "hanim",
    display: "hanim",
    summary: "A composable, agent-native animation engine: one set of capabilities for UI animation, video and game animation.",
    packages: "hanim",
    programs: ["hanim", "hanim-timeline"],
    tier: "foundation",
    layer: 2,
    repository: "https://github.com/Sunrisepeak/hanim",
    dependsOn: ["mlibs", "magent", "mrender"],
    // What the lint keeps of its paths (design 2026-12-17 §5.1), each a path of this repository.
    lint: {
        // Its core and its timeline (tracks of clips, their file and edits) are of base, on hanim.core and mlibs alone;
        // the engine is of gfx (D-82).
        layers: { "modules/core": "base", "modules/timeline": "base", modules: "gfx", tools: "tools", tests: "app" },
        deterministic: ["modules/core", "modules/hanim"],
        closures: [
            // hanim by default is its engine: control and the stage as an agent's subject are features a consumer asks for
            { package: "sunrisepeak.hanim", never: ["omui", "meng.agent", "mlibs.json", "meng.agent.control", "mrender", "meng.matter", "meng.cellular"] },
            // skeletal animation by default is its channels, ACL and the player: glTF (mrender.asset) and the subject are features
            { package: "sunrisepeak.hanim.skeleton", never: ["omui", "mrender", "meng.agent", "mlibs.json", "meng.agent.control", "meng"] },
        ],
        agentSurface: ["modules", "tools"],
        scripts: [
            {
                pattern: "modules/core/tests/data/gen_math_reference.py",
                kind: "reference",
                why: "the reference values hanim.core's math is held to, computed independently of the code it checks",
            },
        ],
    },
});
