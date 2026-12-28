// hanim.skeleton.agent — a crowd of skeletal characters as a subject of the agent kernel (D-173, D-174): its state
// is every character's (its machine, its layers, where it stands); an agent reads the rig and the characters,
// sends one to a state or sets its parameters, layers a clip on part of it, asks where a joint is or what any clip
// is at any time, steps them, returns to a frame and asks what would be — the same requests, the same bits.
//
//     hanim::skeleton::agent::Scene scene(hanim::skeleton::cts::crowd(8));
//     meng::agent::SubjectSession session({&scene});
//     // → {"op":"skeleton.set","character":0,"parameter":"speed","value":3}   → {"op":"skeleton.step","steps":60}
//
// Time: a checkpoint (the crowd's image) every `every` steps and the inputs given since; a frame is reached again
// by restoring the checkpoint before it and giving the inputs again — the same bits, as the world contract says.
//
// Why a character is in its state is answered by observe: the last transition, when, and the conditions it
// asked. A record of every cause (who set the parameter that let it happen) comes with the kernels' record of
// causes (the plan's T1.11).
export module hanim.skeleton.agent;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mlibs.simulation;
import hanim.skeleton;
export import :catalog;

export namespace hanim::skeleton::agent {

class Scene final : public meng::agent::Carded<>, public meng::agent::Rewound {
    friend struct meng::agent::Rewound;

public:
    // Characters run by a machine, or finding their next pose among the moments of their clips.
    using Characters = std::variant<Crowd, CrowdOf<MatchingStage>>;
    explicit Scene(Characters crowd, meng::agent::StepLimits options = {});

    void step();
    [[nodiscard]] const Characters& characters() const noexcept { return history_.world(); }

    // ── the crowd as a subject ────────────────────────────────────────
    [[nodiscard]] std::uint64_t state_hash() const override { return std::visit([](const auto& crowd) { return crowd.state_hash(); }, history_.world()); }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // What an agent gives a character at a frame, before the step from it: given at once, and again when the frame
    // is played again.
    struct Input {
        enum class Kind : std::uint8_t { play, set, blend, go } kind = Kind::play;
        std::int64_t  frame = 0;
        std::uint32_t character = 0;
        std::string   name;  // play: the state; set: the parameter
        float         value = 0;  // play: the fade; set: the value
        bool          inertial = false;  // play: cut, the pose gone over by its own inertia
        std::size_t   layer = 0;
        Layer         blend;
        Vec3          velocity;  // go: metres a second, in the world, and which way to face
        std::optional<Vec3> facing;
    };

private:
    static std::expected<void, Error> give(Characters& crowd, const Input& input);
    [[nodiscard]] std::string observed(const Characters& crowd, std::optional<std::int64_t> budget) const;
    [[nodiscard]] std::string status() const;
    std::expected<void, Error> apply(Input input);

    // How the crowd is stepped and kept (mlibs.simulation's Rewind).
    struct Stepping {
        using World = Characters;
        using Input = Scene::Input;
        using Image = std::vector<std::uint8_t>;
        [[nodiscard]] std::int64_t frame(const World& world) const;
        [[nodiscard]] Image save(const World& world) const;
        bool restore(World& world, const Image& image) const;
        std::expected<void, std::string> advance(World& world, std::span<const Input> inputs);
    };

    meng::agent::StepLimits options_;
    mlibs::simulation::Rewind<Stepping> history_;
};

}  // namespace hanim::skeleton::agent
