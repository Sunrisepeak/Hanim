// hanim.studio:cloud — points of light in a document's world: on a solid, on a function's surface, along words, on a
// character as it moves; flowing from one form to the next. Where every point is at a moment is found from that moment
// alone, so a scrub, a rewind and a frame drawn first cost the same and give the same bits.
module hanim.studio:cloud;

import std;
import mlibs.math;
import mlibs.geom;
import hanim.document;
import hanim.math;
import mrender.particle;

namespace hanim::studio {

using namespace hanim::document;

// A character's corners where its pose has them at the moment drawn, in the world, and its triangles.
struct Body {
    std::vector<mlibs::math::Vec3> corners;
    std::vector<std::uint32_t>     indices;
};

// Which of a character's points are in the open: its triangles as the eye has them, the nearest kept. What stands inside
// another part of it (a joint in its socket) or behind it is not seen.
class Cover {
public:
    Cover(const Body& body, const mlibs::math::Mat4& seen);
    [[nodiscard]] bool hides(mlibs::math::Vec3 at) const noexcept;
    // How near a point is to the edge of the whole figure as the eye has it, 1 at it and 0 well inside: its outline, not
    // that of each of the parts it is made of.
    [[nodiscard]] float edge(mlibs::math::Vec3 at) const noexcept;

private:
    [[nodiscard]] std::optional<std::size_t> pixel(mlibs::math::Vec3 at, float& off) const noexcept;

    static constexpr int   side_ = 320;
    mlibs::math::Mat4      seen_;
    float                  left_ = 0, top_ = 0, scale_ = 0, slack_ = 0;
    std::vector<float>     near_, edge_;
};

// A glowing node that lights what is near it: its light where it is, nothing at its reach — (1 − (d / reach)²)², as
// mrender's lamps fall.
struct Lamp {
    mlibs::math::Vec3 at, colour;
    float             reach = 1;
};

// The eye the points are seen by, and what is between it and them.
struct Eye {
    mlibs::math::Vec3     at;
    mlibs::math::Mat4     seen;                     // the world to the camera, which looks down −z
    std::span<const Lamp> lamps;
    double                clear = 0, fade = 0;      // so far off, they begin to go into the air; so much farther they are down to a third
    double                sharp = 0, aperture = 0;  // where the lens is sharp, and how wide it is open
};

class Cloud {
    struct Set;

public:
    // What working the points out works in, kept from a call to the next: calls that run side by side have one each.
    struct Room;
    // A step that sends the points to a form.
    struct Flow {
        double   start = 0, duration = 1;
        Ease     ease;
        FormSpec form;
        double   swirl = 0, sweep = 0.4;
        // Thrown out and gone rather than sent to a form.
        struct Burst {
            std::string       node;  // from where this node is; empty: from `from`
            mlibs::math::Vec3 from;
            double            speed = 2.5, spread = 1.5, gravity = 2;
            std::optional<Rgba> color;
        };
        std::optional<Burst> burst = std::nullopt;
    };
    // Error: a surface or words that do not read; of a flow too, each sent in the order they begin.
    [[nodiscard]] static std::expected<Cloud, std::string> make(const CloudSpec& spec);
    [[nodiscard]] std::expected<void, std::string> send(Flow flow);

    // The points at `time` put into `into`, the cloud's node standing at `world`: each character's body, and where a node is,
    // by its name.
    struct Around {
        std::function<const Body*(std::string_view node)>                      body;
        std::function<std::optional<mlibs::math::Vec3>(std::string_view node)> place;
    };
    void points(double time, const mlibs::math::Mat4& world, mlibs::math::Vec3 tint, const Around& around, const Eye& eye, std::vector<mrender::particle::Particle>& into, Room& room) const;
    // The characters its forms are of.
    [[nodiscard]] const std::set<std::string>& bodies() const noexcept { return bodies_; }
    // The nodes whose places it asks for (`Around::place`).
    [[nodiscard]] const std::set<std::string>& places() const noexcept { return places_; }

private:
    struct Form {
        FormSpec                                               spec;
        std::optional<math::Field>                             height;  // a surface's
        std::vector<mlibs::math::Vec3>                         still;   // a form that does not move: each point's place
        std::vector<mlibs::math::Vec3>                         out;     // … and which way its surface faces there
        Body                                                   shell;   // its surface, where one part of it can stand before another
    };
    // Points as they are placed: where, which way the surface under each faces (none: 0, a point in the open), and whether
    // the form is closed about them (its far side is behind it).
    struct Set {
        std::vector<mlibs::math::Vec3> at, out;
        bool                           closed = false;
        const Body*                    body = nullptr;
        Body                           shell;  // the form's surface where it stands (none: nothing of it hides the rest)
    };

public:
    struct Room {
    private:
        friend class Cloud;
        Set                now, next;
        std::vector<float> shade, shade_next, lit, hot, young;
    };

private:
    static std::expected<Form, std::string> form_of(const FormSpec& spec, std::uint32_t count, std::uint64_t seed);
    void place(const Form& form, double time, const mlibs::math::Mat4& world, const Around& around, Set& out) const;
    // How bright each of a set's points is by its place on the form, from the eye.
    void shade(const Set& set, const Eye& eye, std::vector<float>& out) const;

    CloudSpec                                 spec_;
    Form                                      first_;
    std::vector<std::pair<Flow, Form>>        flows_;
    std::set<std::string>                     bodies_, places_;
};

}  // namespace hanim::studio
