// hanim.studio:sources (sources.cppm): animation documents as a design's sources.
module hanim.studio;

import std;
import mcpplibs.os;
import mlibs.hash;

namespace hanim::studio {

namespace {

constexpr std::string_view suffix = ".animation.xdef.json";
constexpr int moments = 16;

std::string utf8_name(const std::filesystem::path& path) {
    const std::u8string text = path.filename().u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::string joined(const std::vector<std::string>& names) {
    std::string out = "[";
    for (const std::string& name : names) out += std::format("{}\"{}\"", out.size() > 1 ? "," : "", name);
    return out + "]";
}

}  // namespace

std::filesystem::path directory_of(std::filesystem::path given) {
    std::filesystem::path out = given.lexically_normal();
    if (!out.has_filename() && out.has_relative_path()) out = out.parent_path();  // `proj/` is `proj`
    return out;
}

// ── the writer ──────────────────────────────────────────────────────────────────────────────────────────────────

struct DocumentWrites::State {
    mutable std::mutex mutex;
    std::condition_variable_any wake;
    std::condition_variable done;
    std::map<std::filesystem::path, std::optional<std::string>> pending;  // the latest text a file is to have
    std::deque<std::filesystem::path> order;                                // the files, in the order written
    std::map<std::filesystem::path, std::string> failed;                    // a file whose last write failed: why
    std::size_t writing = 0;
};

DocumentWrites::DocumentWrites() : state_(std::make_shared<State>()) {
    writer_ = std::jthread([state = state_](std::stop_token stop) {
        std::unique_lock lock(state->mutex);
        while (true) {
            state->wake.wait(lock, stop, [&] { return !state->order.empty(); });
            if (state->order.empty()) return;  // stopped, nothing left
            const std::filesystem::path file = std::move(state->order.front());
            state->order.pop_front();
            const auto found = state->pending.find(file);
            if (found == state->pending.end()) {  // written already, by an earlier turn
                state->done.notify_all();
                continue;
            }
            const std::optional<std::string> text = found->second;
            ++state->writing;
            lock.unlock();
            std::string why;
            if (text) {
                if (auto written = mcpplibs::os::fs::write_atomic(file, *text); !written) why = written.error().message();
            } else {
                std::error_code error;
                std::filesystem::remove(file, error);
                if (error) why = error.message();
            }
            const bool kept = why.empty();
            lock.lock();
            --state->writing;
            if (kept) state->failed.erase(file);
            else state->failed.insert_or_assign(file, std::move(why));
            // Taken off unless a newer text came meanwhile (its turn is queued); one not written stays for its readers.
            if (const auto now = state->pending.find(file); kept && now != state->pending.end() && now->second == text) state->pending.erase(now);
            state->done.notify_all();
        }
    });
}

DocumentWrites::~DocumentWrites() {
    flush();
    writer_.request_stop();
}

void DocumentWrites::write(const std::filesystem::path& file, std::optional<std::string> text) {
    {
        const std::scoped_lock lock(state_->mutex);
        state_->pending.insert_or_assign(file, std::move(text));
        state_->order.push_back(file);
    }
    state_->wake.notify_one();
}

std::optional<std::string> DocumentWrites::read(const std::filesystem::path& file) const {
    {
        const std::scoped_lock lock(state_->mutex);
        if (const auto found = state_->pending.find(file); found != state_->pending.end()) return found->second;
    }
    auto text = mcpplibs::os::fs::read(file);
    return text ? std::optional<std::string>(std::move(*text)) : std::nullopt;
}

std::map<std::filesystem::path, std::optional<std::string>> DocumentWrites::pending(const std::filesystem::path& directory) const {
    std::map<std::filesystem::path, std::optional<std::string>> out;
    const std::scoped_lock lock(state_->mutex);
    for (const auto& [file, text] : state_->pending)
        if (file.parent_path() == directory) out.emplace(file, text);
    return out;
}

void DocumentWrites::flush() {
    std::unique_lock lock(state_->mutex);
    // Done when nothing is queued, nothing is being written, and what stays pending is only what could not be written.
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
}

std::expected<void, std::string> DocumentWrites::settle(const std::filesystem::path& directory) {
    std::unique_lock lock(state_->mutex);
    bool again = false;
    for (const auto& [file, why] : state_->failed)
        if (file.parent_path() == directory) state_->order.push_back(file), again = true;
    if (!again) return {};
    state_->wake.notify_one();  // the writer, in order with whatever is queued before
    state_->done.wait(lock, [&] { return state_->order.empty() && state_->writing == 0; });
    for (const auto& [file, why] : state_->failed)
        if (file.parent_path() == directory)
            return std::unexpected(std::format("{} is not on disk yet ({}): readers have its latest text; it is written again with the next edit",
                                               mcpplibs::os::fs::utf8(file), why));
    return {};
}

// ── the sources ─────────────────────────────────────────────────────────────────────────────────────────────────

std::map<std::string, std::string> DocumentSources::texts() {
    std::map<std::string, std::string> out;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error)) {
        const std::string name = utf8_name(entry.path());
        if (!entry.is_regular_file() || !name.ends_with(suffix)) continue;
        if (auto text = mcpplibs::os::fs::read(entry.path())) out.emplace(name, std::move(*text));
    }
    // What is written and not on disk yet is what the documents are.
    if (writes_)
        for (auto& [file, text] : writes_->pending(directory_)) {
            const std::string name = utf8_name(file);
            if (!name.ends_with(suffix)) continue;
            if (text) out.insert_or_assign(name, std::move(*text));
            else out.erase(name);
        }
    return out;
}

std::optional<std::string> DocumentSources::text(std::string_view name) const {
    if (!name.ends_with(suffix) || name.contains('/') || name.contains('\\')) return std::nullopt;
    const auto file = directory_ / mcpplibs::os::fs::from_utf8(name);
    // What is written and not on disk yet is what the document is.
    if (writes_) {
        auto waiting = writes_->pending(directory_);
        if (const auto found = waiting.find(file); found != waiting.end()) return std::move(found->second);
    }
    // The name as the directory has it, on every file system (one that ignores case too): its entries' names
    // compared, no file but this one read.
    std::error_code error;
    bool there = false;
    for (const auto& entry : std::filesystem::directory_iterator(directory_, error))
        if (utf8_name(entry.path()) == name) {
            there = entry.is_regular_file();
            break;
        }
    if (!there) return std::nullopt;
    auto text = mcpplibs::os::fs::read(file);
    return text ? std::optional<std::string>(std::move(*text)) : std::nullopt;
}

std::expected<std::string, std::string> DocumentSources::apply(const std::map<std::string, std::string>& texts, Reason) {
    // Checked whole first: what is written is only ever a design that reads.
    for (const auto& [path, text] : texts) {
        if (!path.ends_with(suffix) || path.contains('/') || path.contains('\\'))
            return std::unexpected(std::format("{} is no animation document of this directory (<name>{})", path, suffix));
        auto document = read(text);
        if (!document) return std::unexpected(std::format("{}: {}", path, to_text(document.error())));
        if (auto opened = Studio::open(*document); !opened) return std::unexpected(std::format("{}: {}", path, to_text(opened.error())));
    }
    if (writes_)
        if (auto settled = writes_->settle(directory_); !settled) return std::unexpected(settled.error());
    const auto now = this->texts();
    std::vector<std::string> changed, removed;
    for (const auto& [path, text] : texts) {
        if (const auto there = now.find(path); there != now.end() && there->second == text) continue;
        const auto file = directory_ / mcpplibs::os::fs::from_utf8(path);
        if (writes_) writes_->write(file, text);  // in order with the edits before it
        else if (auto written = mcpplibs::os::fs::write_atomic(file, text); !written)
            return std::unexpected(std::format("{}: {}", path, written.error().message()));
        changed.push_back(path);
    }
    for (const auto& [path, text] : now) {
        if (texts.contains(path)) continue;
        const auto file = directory_ / mcpplibs::os::fs::from_utf8(path);
        if (writes_) writes_->write(file, std::nullopt);
        else {
            std::error_code error;
            std::filesystem::remove(file, error);
        }
        removed.push_back(path);
    }
    return std::format(R"({{"changed":{},"removed":{}}})", joined(changed), joined(removed));
}

std::string DocumentSources::state() {
    mlibs::hash::Fnv1a hash;
    for (const auto& [path, text] : texts()) {
        hash.str(path);
        auto document = read(text);
        auto studio = document ? Studio::open(*document) : std::unexpected(document.error());
        if (!studio) {
            hash.str("does not read");
            continue;
        }
        double length = studio->duration().count();
        if (!std::isfinite(length)) length = 10;
        hash.f64(length);
        for (int moment = 0; moment < moments; ++moment) {
            auto objects = studio->state(seconds(length * moment / (moments - 1)));
            if (!objects) continue;
            for (const ObjectState& object : *objects) {
                hash.str(object.id).byte(object.drawn ? 1 : 0).f64(object.position.x).f64(object.position.y).f64(object.scale.x).f64(object.scale.y);
                hash.f64(object.rotation).f64(object.opacity);
                if (object.fill) hash.f32(object.fill->r).f32(object.fill->g).f32(object.fill->b).f32(object.fill->a);
            }
        }
    }
    return std::format("{:016x}", hash.value());
}

}  // namespace hanim::studio
