import std;
import hanim;
import mcpplibs.mtest;
using namespace hanim;
using namespace mcpplibs::mtest;
namespace geom=mlibs::geom;

namespace {
template<class T,class E>T take(std::expected<T,E> value) {
    expect(value.has_value());if(!value)std::abort();
    if constexpr(!std::is_void_v<T>)return std::move(*value);
}
}
static UTest cases{"hanim.object.path", [] {
    "path import owns precise controls and maps every segment to its source command"_test = [] {
        ImportedPath imported;
        {
            const std::array verbs{geom::PathVerb::move,geom::PathVerb::quad,geom::PathVerb::cubic,geom::PathVerb::close,
                geom::PathVerb::move,geom::PathVerb::line};
            const std::array points{geom::Point{1,2},geom::Point{3,4},geom::Point{5,6},geom::Point{7,8},
                geom::Point{9,10},geom::Point{11,12},geom::Point{13,14},geom::Point{15,16}};
            imported=take(import_path({verbs,points}));
        }
        expect(imported.contours.size()==2);
        const auto& first=imported.contours[0];const auto a=take(first.geometry.view());
        expect(a.start==Vec2{1,2} && a.closed && a.segments.size()==2);
        expect(a.segments[0].verb==ShapeVerb::quadratic && a.segments[0].control1==Vec2{3,4} && a.segments[0].end==Vec2{5,6});
        expect(a.segments[1].control2==Vec2{9,10} && a.segments[1].end==Vec2{11,12});
        expect(first.first_command==0 && first.end_command==4 && first.first_point==0 && first.point_count==6);
        expect(first.segment_commands==std::vector<std::size_t>{1,2});
        const auto& second=imported.contours[1];const auto b=take(second.geometry.view());
        expect(!b.closed && b.start==Vec2{13,14} && b.segments[0].end==Vec2{15,16});
        expect(second.first_command==4 && second.first_point==6 && second.point_count==2);
        expect(second.segment_commands==std::vector<std::size_t>{5});
    };
    "implicit contours and empty moved contours preserve the original geometry semantics"_test = [] {
        const std::array verbs{geom::PathVerb::move,geom::PathVerb::line,geom::PathVerb::close,
            geom::PathVerb::line,geom::PathVerb::move};
        const std::array points{geom::Point{2,3},geom::Point{5,6},geom::Point{8,9},geom::Point{10,11}};
        const auto imported=take(import_path({verbs,points}));expect(imported.contours.size()==3);
        const auto a=take(imported.contours[1].geometry.view());
        expect(a.start==Vec2{2,3} && !a.closed && a.segments[0].end==Vec2{8,9});
        expect(imported.contours[1].segment_commands==std::vector<std::size_t>{3});
        const auto empty=take(imported.contours[2].geometry.view());expect(empty.start==Vec2{10,11} && empty.segments.empty());
        expect(take(import_path({})).contours.empty());
    };
    "source validation and import budgets retain structured diagnostics"_test = [] {
        const std::array verbs{geom::PathVerb::move,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::close};
        const std::array points{geom::Point{0,0},geom::Point{3,0},geom::Point{0,3}};
        const auto capacity=import_path({verbs,points},{.max_segments=1});expect(!capacity && capacity.error().code==ObjectError::capacity);
        const auto invalid=import_path({verbs,std::span(points).first(2)});
        expect(!invalid && invalid.error().code==ObjectError::invalid_path && invalid.error().caused_by(geom::PathError::missing_points));
        expect(invalid.error().cause_of(geom::PathError::missing_points)->where=="verb 2, point 2");
        const auto limit=import_path({verbs,points},{.max_contours=0});expect(!limit && limit.error().code==ObjectError::invalid_limits);
    };
    "imported paths feed the public object and morph plan with identical process geometry"_test = [] {
        const std::array verbs{geom::PathVerb::move,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::close};
        const std::array a{geom::Point{0,0},geom::Point{12,0},geom::Point{0,12}};
        const std::array b{geom::Point{0,0},geom::Point{24,0},geom::Point{0,24}};
        const auto from=take(import_path({verbs,a})),to=take(import_path({verbs,b}));
        auto engine=take(Engine::make());
        auto source=take(engine.create_object({{{.id="shape",.contours={from.contours[0].geometry},.fill=Rgba{1,0,0,1}}}}));
        auto target=take(engine.create_object({{{.id="shape",.contours={to.contours[0].geometry},.fill=Rgba{1,0,0,1}}}}));
        auto playback=take(engine.play(anim::morph(source,target)));
        const auto direct=take(PreparedShapeMorph::prepare(take(from.contours[0].geometry.view()),take(to.contours[0].geometry.view())));
        std::vector<ShapeCubic> reference(direct.segment_count());
        for(int i=0;i<=60;++i) {
            take(engine.seek_progress(playback,i/60.));const auto pose=take(engine.frame(playback));
            take(direct.sample(i/60.,reference));expect(pose.geometry.cubics.size()==reference.size());
            for(std::size_t j=0;j<reference.size();++j) {
                const auto& actual=pose.geometry.cubics[j];const auto& expected=reference[j];
                expect(actual.start==expected.start && actual.control1==expected.control1 && actual.control2==expected.control2 && actual.end==expected.end);
            }
        }
        take(engine.release(playback));
    };
    "a contour morphed into the same contour (its part's properties alone moving) starts where it is, the ends equal"_test = [] {
        // A square: a quarter of the way round fits it as well as the start does, and the start is kept.
        const std::array verbs{geom::PathVerb::move,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::close};
        const std::array square{geom::Point{0,0},geom::Point{10,0},geom::Point{10,10},geom::Point{0,10}};
        const auto one=take(import_path({verbs,square})),other=take(import_path({verbs,square}));
        const auto same=take(PreparedShapeMorph::prepare(take(one.contours[0].geometry.view()),take(other.contours[0].geometry.view())));
        expect(same.target_start_fraction()==0 && !same.target_reversed());
        const auto from=same.from_cubics(),to=same.to_cubics();
        expect(from.size()==to.size());
        for(std::size_t i=0;i<from.size() && i<to.size();++i)
            expect(from[i].start==to[i].start && from[i].control1==to[i].control1 && from[i].control2==to[i].control2 && from[i].end==to[i].end) << i;
        // The same square begun at its opposite corner is another contour: its start is still searched for.
        const std::array turned{geom::Point{10,10},geom::Point{0,10},geom::Point{0,0},geom::Point{10,0}};
        const auto later=take(import_path({verbs,turned}));
        const auto searched=take(PreparedShapeMorph::prepare(take(one.contours[0].geometry.view()),take(later.contours[0].geometry.view())));
        expect(searched.target_start_fraction()!=0) << "the turned square's start is found again";
    };

    "paths become an object's parts, each keeping its id, place, fill and stroke"_test = [] {
        // A glyph's outline as mlibs.text gives it, in ems: a square with a hole, and a space.
        const std::array verbs{geom::PathVerb::move,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::close,
            geom::PathVerb::move,geom::PathVerb::line,geom::PathVerb::line,geom::PathVerb::close};
        const std::array points{geom::Point{0,0},geom::Point{1,0},geom::Point{1,1},geom::Point{0,1},
            geom::Point{.25f,.25f},geom::Point{.75f,.25f},geom::Point{.5f,.75f}};
        const std::array parts{
            PathPart{.id="glyph-0",.local={.tx=4,.sx=40,.sy=40},.path={verbs,points},.fill=Rgba{1,1,1,1},.stroke=PartStroke{{1,0,0,1},.05}},
            PathPart{.id="glyph-1",.local={.tx=44}},
        };
        const auto object=take(object_from_paths("word",parts));
        expect(object.parts.size()==3 && object.parts[0].id=="word" && object.parts[0].contours.empty());
        const auto& glyph=object.parts[1];
        expect(glyph.id=="glyph-0" && glyph.parent=="word" && glyph.local.sx==40 && glyph.contours.size()==2);
        expect(glyph.fill && glyph.stroke && glyph.stroke->width==.05 && glyph.stroke->color.r==1);
        expect(object.parts[2].contours.empty() && !object.parts[2].fill) << "a space is a part without contours";
        auto registry=take(ObjectRegistry::make());const auto made=take(registry.create(object));
        const auto snapshot=take(registry.capture(made));
        expect(snapshot.capability_version("hanim.stroke")==1) << "a stroked part declares the stroke capability";
        expect(take(snapshot.get(take(snapshot.find("glyph-0"))))->stroke->width==.05);
        auto outlined=object;outlined.parts[1].fill.reset();
        expect(registry.update(made,outlined).has_value()) << "a part may be drawn by its stroke alone";
        auto unseen=object;unseen.parts[1].stroke->width=-1;
        expect(!registry.update(made,unseen)) << "a negative stroke width is refused";
    };
}};
