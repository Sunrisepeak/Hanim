// hanim-player natively: the page's subject over lines, a request each on standard input, its records on standard
// output — the same answers a page gets. Its clock is the process's, from its start.
import std;
import hanim.player;

int main() {
    // The time each request comes at, as a page's request has it.
    struct Clocked final : meng::agent::Session {
        hanim::player::Players players;
        meng::agent::SubjectSession session{{&players}};
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        void request(std::string_view line, const meng::agent::Reply& reply) override {
            players.tick(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
            session.request(line, reply);
        }
    } clocked;
    const auto conversed = meng::agent::converse(clocked, std::cin, std::cout);
    return conversed && conversed->done ? 0 : 1;
}
