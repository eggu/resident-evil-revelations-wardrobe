// A costume's body shape put on the model the game shows, as the slider moves. The redirect says which body model it gave
// the game, where that came from and in which shape (shape_opened). When a costume's shape is another one, a worker
// shapes the model again from its own file, and the render thread puts the vertices into the loaded model
// (put_vertices): a shape changes nothing else (shape.h). The next load brings the shape in the archive itself.
// Nothing of the game is read while every shape is as shown.
#include <windows.h>
#include <atomic>
#include <exception>
#include <map>
#include <memory>
#include "shape.h"
#include "wardrobe.h"

namespace {
struct Shown {
    std::string path, file, costume; // the model's name in the game, the archive its vertices come from, whose shape it has
    figure::Figure shape;
    unsigned serial; // of the archive's opening
};
std::map<std::string, Shown> shown; // redirectLock: by lower-case path, the last opened of each
unsigned serials = 0;               // redirectLock
struct Job {
    struct Body {
        Shown to; // with the wanted shape
        figure::VertexBlock block;
        std::vector<uint8_t> vertices;
    };
    std::vector<Body> bodies;
    std::atomic<bool> done{false};
};
std::shared_ptr<Job> job; // render thread; one at a time, so a drag never piles up work
std::atomic<bool> changed{false};
DWORD lookAgainAt = 0; // render thread: a shape waits for its model to load; 0: none does
constexpr DWORD kLookAgain = 500;

// The archive's body model as its file has it. The last one stays: a drag shapes it many times (one worker at a time).
const std::vector<uint8_t> &body_of(const Shown &s) {
    static unsigned serial = 0;
    static std::vector<uint8_t> model;
    if (serial == s.serial)
        return model;
    serial = 0, model.clear();
    const std::vector<ArcEntry> entries = archive_table(s.file);
    const ArcEntry *body = arc_main_model(entries);
    std::vector<uint8_t> packed;
    if (body && read_part(s.file, body->offset, body->packed, packed) &&
        (body->packed == body->size ? (model = packed, true) : zlib_inflate(packed.data(), packed.size(), body->size, model)))
        serial = s.serial;
    else
        model.clear();
    return model;
}
DWORD WINAPI shape_thread(void *given) {
    std::unique_ptr<std::shared_ptr<Job>> own(static_cast<std::shared_ptr<Job> *>(given));
    for (Job::Body &b : (*own)->bodies)
        try {
            std::vector<uint8_t> model = body_of(b.to);
            if (model.empty() || !(b.to.shape.plain() || figure::shape(model, b.to.shape)))
                continue;
            b.block = figure::vertex_block(model);
            b.vertices.assign(model.begin() + b.block.at, model.begin() + b.block.at + b.block.bytes);
        } catch (const std::exception &) { // out of memory: said below
            b.vertices.clear();
        }
    (*own)->done = true;
    return 0;
}
void finish(const Job &made) {
    for (const Job::Body &b : made.bodies) {
        const std::string why = b.vertices.empty() ? "its model cannot be shaped" : put_vertices(b.to.path, b.block.vertices, b.block.indices, b.vertices);
        if (why == "not loaded") { // dropped meanwhile: looked for again
            changed = true;
            continue;
        }
        EnterCriticalSection(&redirectLock);
        auto it = shown.find(lower(b.to.path));
        const bool same = it != shown.end() && it->second.serial == b.to.serial; // else opened again meanwhile, in the shape of then
        if (same)
            it->second.shape = b.to.shape; // tried: one that does not go on is not tried every frame
        LeaveCriticalSection(&redirectLock);
        if (!same)
            changed = true;
        if (!why.empty()) {
            log_line(("Live: body shape " + b.to.costume + " not put on " + b.to.path + ": " + why).c_str());
            shape_not_live(b.to.costume);
        } else if (figure::Figure now = shape_of(b.to.costume); now == b.to.shape) // the end of a drag, not its steps
            log_line(("Live: body shape " + b.to.costume + " " + figure::format(now) + " on " + b.to.path).c_str());
    }
}
void start() {
    std::vector<Shown> other;
    EnterCriticalSection(&redirectLock);
    for (const auto &s : shown)
        if (figure::Figure now = shape_of(s.second.costume); !(now == s.second.shape))
            other.push_back(s.second), other.back().shape = now;
    LeaveCriticalSection(&redirectLock); // before the game is asked: its loader holds its own lock when it opens an archive
    auto next = std::make_shared<Job>();
    bool waits = false;
    for (const Shown &s : other) {
        const LiveModel live = live_model(s.path);
        if (live == LiveModel::Loaded)
            next->bodies.push_back({s, {}, {}});
        else if (live == LiveModel::Off)
            shape_not_live(s.costume);
        waits = waits || live == LiveModel::Missing;
    }
    lookAgainAt = waits ? (GetTickCount() + kLookAgain) | 1 : 0;
    if (next->bodies.empty())
        return;
    auto *given = new std::shared_ptr<Job>(next); // the thread's
    if (HANDLE thread = CreateThread(nullptr, 0, shape_thread, given, 0, nullptr))
        CloseHandle(thread), job = next;
    else
        delete given, lookAgainAt = (GetTickCount() + kLookAgain) | 1;
}
} // namespace

// The game opens an archive: its body model is `file`'s, in the shape `now` of `costume`, under the name `named`'s has.
void shape_opened(const std::string &named, const std::string &file, const std::string &costume, const figure::Figure &now) {
    if (!figure::shapeable(costume))
        return;
    char full[MAX_PATH];
    const DWORD n = GetFullPathNameA(file.c_str(), MAX_PATH, full, nullptr);
    const std::vector<ArcEntry> entries = archive_table(named);
    const ArcEntry *body = arc_main_model(entries);
    if (!body || !n || n >= MAX_PATH)
        return;
    EnterCriticalSection(&redirectLock);
    shown[lower(body->path)] = Shown{body->path, full, costume, now, ++serials};
    LeaveCriticalSection(&redirectLock);
    changed = true; // the slider may have moved since `now` was asked
}
void shape_changed() { changed = true; }
void shape_frame() {
    if (job) {
        if (!job->done)
            return;
        const std::shared_ptr<Job> made = job;
        job.reset();
        finish(*made);
    }
    if (changed.exchange(false) || (lookAgainAt && (int)(GetTickCount() - lookAgainAt) >= 0))
        start();
}
