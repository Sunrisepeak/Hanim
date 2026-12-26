// A document's frames drawn several at once and given in order (studio.cppm's `Frames`).
module hanim.studio;

import std;
import mcpplibs.os;
import mlibs.rhi;
import mrender.raster;

namespace hanim::studio {

struct Frames::Data {
    struct Kept {
        std::optional<std::size_t> index;
        mrender::raster::Surface   picture;
    };

    Data(Studio opened, Asked given) : stage(std::move(opened)), document(stage.document()), asked(std::move(given)) {
        // Nine cores in ten, as every long work here: who takes the frames, and the person, have the rest. A stage is
        // opened for two frames or more. On a device a stage makes an instant ready while another's is drawn: beyond a few
        // it is the device that is waited for.
        const std::size_t cores = mcpplibs::os::is_emscripten ? 0 : std::max<std::size_t>(1, std::thread::hardware_concurrency() * 9 / 10);
        const std::size_t threads = asked.times.size() < 2 ? 0 : std::min({cores, asked.device ? on_a_device : cores, (asked.times.size() + 1) / 2});
        kept.resize(std::max<std::size_t>(1, threads * 2));
        for (std::size_t thread = 0; thread < threads; ++thread)
            workers.emplace_back([this, thread](std::stop_token stop) {
                if (thread == 0) return draw(stage, stop);
                if (auto another = Studio::open(document)) draw(*another, stop);  // it opened once: a stage fewer if it does not again
            });
    }
    ~Data() {
        {
            // (Under the lock: a worker about to wait has either seen it or is told.)
            const std::scoped_lock lock(mutex);
            for (std::jthread& worker : workers) worker.request_stop();
        }
        changed.notify_all();
    }

    std::expected<void, Problems> draw_one(Studio& on, std::size_t index, mrender::raster::Surface& picture) {
        const int width = std::max(1, static_cast<int>(std::lround(document.width * asked.scale))), height = std::max(1, static_cast<int>(std::lround(document.height * asked.scale)));
        if (picture.width() != width || picture.height() != height) picture = mrender::raster::Surface(width, height);
        if (auto drawn = on.render(seconds(asked.times[index]), picture, {.scale = asked.scale, .device = asked.device}); !drawn) return drawn;
        return asked.then ? asked.then(on, index, picture) : std::expected<void, Problems>{};
    }
    void draw(Studio& on, std::stop_token stop) {
        while (true) {
            std::size_t index = 0;
            {
                std::unique_lock lock(mutex);
                // The frame given last stays as it is until the next is asked for.
                changed.wait(lock, [&] { return stop.stop_requested() || failure || (last && (next >= asked.times.size() || next < *last + ahead)); });
                if (stop.stop_requested() || failure || next >= asked.times.size()) return;
                index = next++;
            }
            Kept& slot = kept[index % kept.size()];
            auto done = draw_one(on, index, slot.picture);
            {
                const std::scoped_lock lock(mutex);
                if (done) slot.index = index;
                else if (!failure) failure = std::move(done.error());
            }
            changed.notify_all();
        }
    }

    static constexpr std::size_t on_a_device = 6;

    Studio                    stage;
    const Document            document;
    Asked                     asked;
    std::mutex                mutex;
    std::condition_variable   changed;
    std::vector<Kept>          kept;       // a frame at its index modulo their number
    std::optional<std::size_t> last;       // the frame last asked for
    std::size_t                next = 0;   // to draw
    std::size_t                ahead = 1;  // how many are drawn from that one on: it alone (a still), until another is asked for
    std::optional<Problems>   failure;
    std::vector<std::jthread> workers;              // last: ended before what they use
};

Frames::Frames(Studio stage, Asked asked) : data_(std::make_unique<Data>(std::move(stage), std::move(asked))) {}
Frames::~Frames() = default;

void Frames::begin(std::size_t index) {
    Data& data = *data_;
    {
        const std::scoped_lock lock(data.mutex);
        if (data.last || index >= data.asked.times.size()) return;
        data.next = index, data.last = index, data.ahead = data.kept.size();
    }
    data.changed.notify_all();
}

std::expected<const mrender::raster::Surface*, Problems> Frames::frame(std::size_t index) {
    Data& data = *data_;
    if (index >= data.asked.times.size()) return std::unexpected(Problems{{"", std::format("frame {} of {}", index, data.asked.times.size())}});
    Data::Kept& slot = data.kept[index % data.kept.size()];
    if (data.workers.empty()) {
        if (auto drawn = data.draw_one(data.stage, index, slot.picture); !drawn) return std::unexpected(std::move(drawn.error()));
        return &slot.picture;
    }
    std::unique_lock lock(data.mutex);
    if (!data.last) data.next = index;  // from any one on
    else if (index == *data.last) {}  // begun with it, or asked for again
    else if (index == *data.last + 1) data.ahead = data.kept.size();
    else return std::unexpected(Problems{{"", std::format("frames come in order (frame {} after {})", index, *data.last)}});
    data.last = index;  // the ones before may be drawn over
    data.changed.notify_all();
    data.changed.wait(lock, [&] { return slot.index == index || data.failure; });
    if (data.failure) return std::unexpected(*data.failure);
    return &slot.picture;
}

std::expected<void, Problems> Frames::all() {
    {
        const std::scoped_lock lock(data_->mutex);
        data_->ahead = data_->kept.size();
    }
    for (std::size_t index = data_->last ? *data_->last + 1 : 0; index < data_->asked.times.size(); ++index)
        if (auto drawn = frame(index); !drawn) return std::unexpected(std::move(drawn.error()));
    return {};
}

Studio& Frames::stage() noexcept { return data_->stage; }

}  // namespace hanim::studio
