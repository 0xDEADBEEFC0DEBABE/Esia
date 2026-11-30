// Esia - DrawQueue (include/esia/render/draw_queue.hpp).
//
// Each drawing thread has three lists: `write` (being drawn), `ready` (published, not taken yet) and `read` (taken by
// the render thread, drawn every frame until a newer one is taken). Commit swaps write and ready; Compose swaps ready
// and read. A list's lease (the glyph pages its batch pinned) goes with it, and is let go by the Compose after the
// Render that drew it last - the render thread does Compose, Render, Compose ... in that order, so by then that Render
// has returned. A producer's small lock is taken twice a frame at most (its Commit, the render thread's Compose).
#include "esia/render/draw_queue.hpp"
#include "esia/core/lease.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <vector>

namespace esia
{
    namespace
    {
        double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
        std::atomic<std::uint64_t> gQueueSerial{1};
    }

    struct DrawQueue::Producer
    {
        std::uint64_t thread = 0;   // CurrentThreadToken
        std::uint32_t index = 0;    // first come, first drawn (among equal orders)
        int order = 0;              // (Impl::mutex)
        bool released = false;      // ReleaseThread: dropped at the next Compose (Impl::mutex)

        std::mutex mutex;           // the swaps
        DrawList lists[3];
        Lease leases[3];
        double published[3] = {0.0, 0.0, 0.0};
        int write = 0, ready = 1, read = 2;
        bool fresh = false;         // `ready` holds a batch the render thread has not taken

        // the render thread's
        bool shown = false;         // `read` holds a published batch

        // the drawing thread's
        bool open = false;          // a batch is being drawn into lists[write]
        bool ownsBatch = false;     // the queue began the thread's batch, and ends it where it publishes
        bool explicitCommits = false;
        double lastCall = 0.0, burstStart = 0.0;
        // the automatic mode's idea of the thread's rhythm: its last nine periods from one burst's start to the next's,
        // and their median (60 Hz until three are known) - a long tick (a hitch, a thread that slept long) or one split
        // by a stall does not move it
        double periods[9] = {};
        unsigned periodCount = 0;
        double period = 1.0 / 60.0;
        std::optional<Painter> painter;
    };

    struct DrawQueue::Impl
    {
        DrawQueueDesc desc;
        std::uint64_t serial = gQueueSerial.fetch_add(1, std::memory_order_relaxed);
        mutable std::mutex mutex;   // producers, frame, orders
        std::vector<std::unique_ptr<Producer>> producers;
        // before the first Compose (and without SetFrame): no bounds, one pixel per unit - what threads draw before the
        // render thread's first frame shows in it
        DrawQueueFrame frame{Rect(-1.0e6f, -1.0e6f, 1.0e6f, 1.0e6f), 1.0f, -1.0};
        bool frameSet = false;
        std::uint32_t nextIndex = 0;
        double lastSweep = 0.0;
        // Compose's scratch
        std::vector<Producer*> sorted;
        std::vector<const DrawList*> lists;
        std::vector<std::unique_ptr<Producer>> dropped;
    };

    namespace
    {
        struct CacheEntry
        {
            std::uint64_t serial;
            DrawQueue::Producer* producer;
        };
        thread_local CacheEntry tProducers[4] = {};   // trivially destructible: nothing runs at thread exit
        thread_local unsigned tNext = 0;

        DrawQueue::Producer* Cached(std::uint64_t serial)
        {
            for (CacheEntry& e : tProducers)
                if (e.serial == serial)
                    return e.producer;
            return nullptr;
        }

        void Forget(std::uint64_t serial)
        {
            for (CacheEntry& e : tProducers)
                if (e.serial == serial)
                    e = CacheEntry{0, nullptr};
        }
    }

    DrawQueue::DrawQueue(const DrawQueueDesc& desc) : impl_(std::make_unique<Impl>())
    {
        impl_->desc = desc;
        impl_->desc.env.text = desc.text;
    }

    DrawQueue::~DrawQueue()
    {
        Forget(impl_->serial);
        for (std::unique_ptr<Producer>& p : impl_->producers)
            for (Lease& l : p->leases)
                l.Release();
    }

    namespace
    {
        // the batch a burst starts after a pause - a quarter of the thread's period, 1 ms at least -: its last one is
        // complete
        double Pause(const DrawQueue::Producer& p) { return std::max(0.001, 0.25 * p.period); }

        // a batch open this long without a pause is published at the thread's next call: its rhythm changed (it is learnt
        // again), or it never pauses (it should commit)
        constexpr double kMaxBurst = 0.25;

        void Learn(DrawQueue::Producer& p, double period)
        {
            p.periods[p.periodCount++ % 9u] = period;
            const unsigned n = std::min(p.periodCount, 9u);
            if (n < 3)
                return;
            double sorted[9];
            std::copy(p.periods, p.periods + n, sorted);
            std::nth_element(sorted, sorted + n / 2, sorted + n);
            p.period = sorted[n / 2];
        }

        // Publishes the batch being drawn (the thread's mode stays: the automatic mode's hand-overs, the render thread's
        // own batch, Clear).
        void Publish(DrawQueue::Producer& p)
        {
            p.painter.reset();
            Lease lease = p.ownsBatch ? EndThreadBatch() : Lease{};
            p.ownsBatch = false;
            {
                std::lock_guard<std::mutex> lock(p.mutex);
                std::swap(p.write, p.ready);
                p.leases[p.ready] = std::move(lease);   // (that slot's lease was let go when its batch began)
                p.published[p.ready] = Now();
                p.fresh = true;
            }
            p.open = false;
        }
    }

    DrawQueue::Producer& DrawQueue::Me()
    {
        Impl& m = *impl_;
        if (Producer* p = Cached(m.serial))
            return *p;
        auto made = std::make_unique<Producer>();
        Producer* p = made.get();
        p->thread = CurrentThreadToken();
        {
            std::lock_guard<std::mutex> lock(m.mutex);
            p->index = m.nextIndex++;
            m.producers.push_back(std::move(made));
        }
        tProducers[tNext++ & 3u] = CacheEntry{m.serial, p};
        return *p;
    }

    // The calling thread's producer with a batch open. In the automatic mode a call after a pause publishes the batch
    // drawn before it first.
    DrawQueue::Producer& DrawQueue::Mine()
    {
        Impl& m = *impl_;
        Producer* p = &Me();
        double now = 0.0;
        if (!p->explicitCommits)
        {
            now = Now();
            if (p->open && p->lastCall > 0.0)
            {
                if (now - p->lastCall > Pause(*p))
                    Publish(*p);   // a new burst: the last one is complete
                else if (now - p->burstStart > kMaxBurst)
                {
                    Publish(*p);
                    p->periodCount = 0;
                    p->period = 1.0 / 60.0;
                    p->burstStart = 0.0;   // (no period from this one)
                }
            }
            p->lastCall = now;
        }
        if (!p->open)
        {
            DrawQueueFrame f;
            {
                std::lock_guard<std::mutex> lock(m.mutex);
                f = m.frame;
            }
            // the write list is free: Commit swapped it out of `ready` (never drawn), or Compose let it go - its pins go
            p->leases[p->write].Release();
            DrawList& list = p->lists[p->write];
            list.Reset(f.clip);
            // The thread's batch: begun here unless the thread keeps its own (the render thread, whose frame pins what
            // it draws until its next NewFrame, after the Render). The text system's NewFrame begins it with the
            // frame's density and clock.
            p->ownsBatch = !InThreadBatch();
            if (p->ownsBatch)
            {
                if (m.desc.text)
                    m.desc.text->NewFrame({f.pixelsPerUnit, f.time});
                else
                    BeginThreadBatch();
            }
            PainterEnv env = m.desc.env;
            env.pixelScale = f.pixelsPerUnit;
            p->painter.emplace(list, env);
            p->open = true;
            if (!p->explicitCommits)
            {
                if (p->burstStart > 0.0)
                    Learn(*p, std::clamp(now - p->burstStart, 0.001, 1.0));
                p->burstStart = now;
            }
        }
        return *p;
    }

    DrawList& DrawQueue::List() { return Mine().lists[Mine().write]; }

    Painter& DrawQueue::Paint() { return *Mine().painter; }

    void DrawQueue::Commit()
    {
        Producer& p = Me();
        p.explicitCommits = true;   // this thread's batches end only at its commits from now on
        if (p.open)
            Publish(p);
    }

    void DrawQueue::Done()
    {
        // (a long call - a glyph's first rasterization - is no pause)
        if (Producer* p = Cached(impl_->serial); p && !p->explicitCommits)
            p->lastCall = Now();
    }

    void DrawQueue::Discard()
    {
        Producer* p = Cached(impl_->serial);
        if (!p || !p->open)
            return;
        p->painter.reset();
        if (p->ownsBatch)
            EndThreadBatch().Release();   // never drawn
        p->ownsBatch = false;
        p->lists[p->write].Reset(Rect(0, 0, 0, 0));
        p->open = false;
    }

    void DrawQueue::Clear()
    {
        Producer& p = Mine();
        p.lists[p.write].Reset(p.lists[p.write].ClipRect());
        p.painter.emplace(p.lists[p.write], p.painter->Env());
        Publish(p);
    }

    void DrawQueue::SetOrder(int order)
    {
        Producer& p = Mine();
        std::lock_guard<std::mutex> lock(impl_->mutex);
        p.order = order;
    }

    void DrawQueue::ReleaseThread()
    {
        Producer* p = Cached(impl_->serial);
        if (!p)
            return;
        if (p->open)
            Discard();
        Forget(impl_->serial);
        std::lock_guard<std::mutex> lock(impl_->mutex);
        p->released = true;
    }

    void DrawQueue::SetFrame(const DrawQueueFrame& frame)
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->frame = frame;
        impl_->frameSet = true;
    }

    void DrawQueue::Compose(DrawData& dd, Place place)
    {
        Impl& m = *impl_;
        const double now = Now();
        // the render thread's own drawing: this frame
        if (Producer* mine = Cached(m.serial); mine && mine->open)
            Publish(*mine);
        {
            std::lock_guard<std::mutex> lock(m.mutex);
            if (!m.frameSet)
            {
                m.frame.clip = Rect(dd.displayPos, dd.displayPos + dd.displaySize);
                m.frame.pixelsPerUnit = dd.framebufferScale.x > 0.0f ? dd.framebufferScale.x : 1.0f;
                m.frame.time = dd.time;
            }
            // threads that ended (once a second), and released ones, go: what they drew was drawn last frame, whose
            // Render has returned
            const bool sweep = now - m.lastSweep >= 1.0;
            if (sweep)
                m.lastSweep = now;
            for (std::size_t i = 0; i < m.producers.size();)
            {
                Producer& p = *m.producers[i];
                if (p.released || (sweep && !ThreadAlive(p.thread)))
                {
                    m.dropped.push_back(std::move(m.producers[i]));
                    m.producers.erase(m.producers.begin() + (std::ptrdiff_t)i);
                }
                else
                    ++i;
            }
            m.sorted.clear();
            for (std::unique_ptr<Producer>& p : m.producers)
                m.sorted.push_back(p.get());
            std::stable_sort(m.sorted.begin(), m.sorted.end(),
                             [](const Producer* a, const Producer* b) { return a->order != b->order ? a->order < b->order : a->index < b->index; });
        }
        m.dropped.clear();   // their leases go with them
        m.lists.clear();
        for (Producer* p : m.sorted)
        {
            Lease letGo;
            {
                std::lock_guard<std::mutex> lock(p->mutex);
                if (p->fresh)
                {
                    std::swap(p->ready, p->read);
                    letGo = std::move(p->leases[p->ready]);   // the list drawn last frame
                    p->fresh = false;
                    p->shown = true;
                }
            }
            letGo.Release();
            const DrawList& list = p->lists[p->read];
            if (p->shown && !list.Empty() && (m.desc.maxAge <= 0.0 || now - p->published[p->read] <= m.desc.maxAge))
                m.lists.push_back(&list);
        }
        if (place == Place::Above)
            dd.lists.insert(dd.lists.end(), m.lists.begin(), m.lists.end());
        else
            dd.lists.insert(dd.lists.begin(), m.lists.begin(), m.lists.end());
    }

    int DrawQueue::Threads() const
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        int n = 0;
        for (const std::unique_ptr<Producer>& p : impl_->producers)
            n += p->shown ? 1 : 0;
        return n;
    }

    // ---- ImDrawList's helpers
    namespace
    {
        // ImDrawFlags_RoundCornersTopLeft .. BottomRight (1 << 4 .. 1 << 7), RoundCornersNone (1 << 8); none set: all
        void Radii(float rounding, int flags, float (&r)[4])
        {
            const int corners = flags & 0x1F0;
            const bool all = corners == 0;
            const bool none = (corners & 0x100) != 0;
            r[0] = !none && (all || (corners & 0x10)) ? rounding : 0.0f;   // top-left
            r[1] = !none && (all || (corners & 0x20)) ? rounding : 0.0f;   // top-right
            r[2] = !none && (all || (corners & 0x80)) ? rounding : 0.0f;   // bottom-right
            r[3] = !none && (all || (corners & 0x40)) ? rounding : 0.0f;   // bottom-left
        }
    }

    void DrawQueue::AddLine(Vec2 a, Vec2 b, std::uint32_t col, float thickness)
    {
        Paint().Line(a, b, thickness, Color::FromRgba8(col));
        Done();
    }

    void DrawQueue::AddRect(Vec2 min, Vec2 max, std::uint32_t col, float rounding, int flags, float thickness)
    {
        float r[4];
        Radii(rounding, flags, r);
        Paint().Rect(Rect(min, max), Style().Radius(r[0], r[1], r[2], r[3]).Stroke(thickness, Color::FromRgba8(col), 0.5f));
        Done();
    }

    void DrawQueue::AddRectFilled(Vec2 min, Vec2 max, std::uint32_t col, float rounding, int flags)
    {
        float r[4];
        Radii(rounding, flags, r);
        const Color c = Color::FromRgba8(col);
        if (r[0] == 0.0f && r[1] == 0.0f && r[2] == 0.0f && r[3] == 0.0f)
            Paint().FillRect(Rect(min, max), c);
        else if (r[0] == r[1] && r[1] == r[2] && r[2] == r[3])
            Paint().FillRound(Rect(min, max), r[0], c);
        else
            Paint().Rect(Rect(min, max), Style().Radius(r[0], r[1], r[2], r[3]).Fill(c));
        Done();
    }

    void DrawQueue::AddCircle(Vec2 center, float radius, std::uint32_t col, int segments, float thickness)
    {
        (void)segments;
        Paint().Ring(center, radius, thickness, Style().Fill(Color::FromRgba8(col)));
        Done();
    }

    void DrawQueue::AddCircleFilled(Vec2 center, float radius, std::uint32_t col, int segments)
    {
        (void)segments;
        Paint().Circle(center, radius, Style().Fill(Color::FromRgba8(col)));
        Done();
    }

    void DrawQueue::AddTriangle(Vec2 a, Vec2 b, Vec2 c, std::uint32_t col, float thickness)
    {
        const Vec2 pts[3] = {a, b, c};
        Paint().Polygon(pts, 3, Style().Stroke(thickness, Color::FromRgba8(col), 0.5f));
        Done();
    }

    void DrawQueue::AddTriangleFilled(Vec2 a, Vec2 b, Vec2 c, std::uint32_t col)
    {
        const Vec2 pts[3] = {a, b, c};
        Paint().Polygon(pts, 3, Style().Fill(Color::FromRgba8(col)));
        Done();
    }

    void DrawQueue::AddPolyline(const Vec2* points, int count, std::uint32_t col, int flags, float thickness)
    {
        if (!points || count < 2)
            return;
        if ((flags & 1) != 0)   // ImDrawFlags_Closed
            Paint().Polygon(points, count, Style().Stroke(thickness, Color::FromRgba8(col), 0.5f));
        else
            Paint().Polyline(points, count, thickness, Color::FromRgba8(col));
        Done();
    }

    void DrawQueue::AddText(Vec2 pos, std::uint32_t col, std::string_view text) { AddText(impl_->desc.font, pos, col, text); }

    void DrawQueue::AddText(text::FontRef font, Vec2 pos, std::uint32_t col, std::string_view text)
    {
        if (font.id == 0 || !impl_->desc.text)
            return;
        Paint().Text(pos, font, Color::FromRgba8(col), text);
        Done();
    }

    void DrawQueue::AddText(text::FontRef font, float size, Vec2 pos, std::uint32_t col, std::string_view text)
    {
        AddText(text::FontRef{font.id, size > 0.0f ? size : font.size}, pos, col, text);
    }
}
