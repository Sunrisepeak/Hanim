// hanim.player — hanim's animations played in a page (HX5): the subject `player` (its catalog: player.ops.xdef.ts), and
// each player's picture at the page's clock.
//
// It opens an animation (`animation@1`), a program over time, read as the studio reads it (hanim.document); a Lottie
// animation (hanim.lottie); a state machine (`machine@1`), whose states play either and whose inputs a page writes. A
// player is held or plays by the page's clock, which the page tells as it draws (`tick`); every moment is a function of
// the document, its inputs and the time.
//
//     hanim::player::Players players;
//     // {"op":"player.open","document":{…}} → {"player":1,"size":[480,320],"duration":2.4,…}
//     players.tick(now);
//     if (players.draw(1, scale, surface) == Drawn::changed) …      // its pixels, to put on a canvas
//
// Formulas, graphs and 3D worlds are the studio's extensions, which a page does not carry: a document that has one is
// refused where it asks, with what to do instead (hanim.document).
export module hanim.player;

import std;
export import meng.agent;
export import mrender.raster;
export import :catalog;

export namespace hanim::player {

enum class Drawn : std::uint8_t { none, same, changed };  // no such player; the picture drawn last holds; drawn

class Players final : public meng::agent::Subject {
public:
    Players();
    ~Players() override;
    Players(const Players&) = delete;
    Players& operator=(const Players&) = delete;

    // The page's clock, in seconds from any instant of its own; one before the last told is taken as the last.
    void tick(double now);
    // Whether a player plays at the clock: an animation at its end does not.
    [[nodiscard]] bool playing(std::uint32_t player) const;
    // A player's picture at the clock into `surface`, `scale` pixels a unit of its document (the surface resized to it).
    // `same`: nothing it shows has changed since it was last drawn at that scale, and `surface` is left as it is.
    // Error: why the moment cannot be drawn.
    [[nodiscard]] std::expected<Drawn, std::string> draw(std::uint32_t player, float scale, mrender::raster::Surface& surface);

    [[nodiscard]] std::string_view name() const noexcept override { return "player"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "hanim.player@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true, .time = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] std::string_view listing() const noexcept override { return player::listing; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override { return player::guide; }
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

private:
    struct Held;
    std::map<std::uint32_t, std::unique_ptr<Held>> players_;
    std::uint32_t next_ = 1;
    double now_ = 0;
};

}  // namespace hanim::player
