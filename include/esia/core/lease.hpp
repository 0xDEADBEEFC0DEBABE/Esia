// Esia - thread batches and leases: how drawing done on one thread keeps the atlas pages it used alive until the lists
// that use them have been rendered on another.
//
// A *batch* is what one thread draws between two batch starts. While a batch is open on a thread, every glyph atlas
// lookup made there pins the atlas generation it returns slots from (text::GlyphAtlas), so those pages are neither
// rewound nor destroyed. Where the batch ends, its pins are either released - the lists it drew have been rendered: the
// frame contract every single-thread program keeps (NewFrame, draw, Render, NewFrame) - or handed over as a *Lease*,
// which the thread that renders those lists releases afterwards.
//
// Nothing here has to be called by hand in the usual cases:
//   * a TextSystem's NewFrame on a thread is that thread's batch start (it ends the thread's previous batch, releasing
//     its pins: the previous frame was rendered);
//   * a DrawQueue begins, ends and hands over the batches of the threads drawing through it.
// BeginThreadBatch / EndThreadBatch are for programs that hand lists between threads themselves.
#pragma once
#include "esia/base/config.hpp"
#include <cstdint>
#include <vector>

namespace esia
{
    // Something that can be pinned (an atlas generation): Unpin is called once per pin, from any thread.
    class PinOwner
    {
    public:
        virtual void Unpin(void* item) = 0;

    protected:
        ~PinOwner() = default;
    };

    // The pins of an ended batch: move-only, released once (Release, or the destructor), from any thread.
    class ESIA_API Lease
    {
    public:
        Lease() = default;
        Lease(Lease&& o) noexcept : pins_(static_cast<std::vector<Pin>&&>(o.pins_)) { o.pins_.clear(); }
        Lease& operator=(Lease&& o) noexcept;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() { Release(); }

        void Release();
        bool Empty() const { return pins_.empty(); }
        std::size_t Count() const { return pins_.size(); }
        // Takes `other`'s pins too (a list drawn over two batches).
        void Merge(Lease&& other);

        struct Pin
        {
            PinOwner* owner = nullptr;
            void* item = nullptr;
        };

    private:
        friend struct ThreadBatchAccess;
        std::vector<Pin> pins_;
    };

    // Begins a batch on the calling thread. A batch already open there ends first and its pins are released.
    ESIA_API void BeginThreadBatch();
    // Ends the calling thread's batch: its pins as a lease (empty when no batch was open). Until the next
    // BeginThreadBatch, lookups on this thread pin nothing - as in a program that never begins batches.
    ESIA_API Lease EndThreadBatch();
    ESIA_API bool InThreadBatch();

    // For pinnable objects (text::GlyphAtlas): pins `item` of `owner` in the calling thread's batch, once per batch -
    // true when it was pinned now (the owner counts it), false when the batch holds it already or no batch is open.
    ESIA_API bool PinInThreadBatch(PinOwner* owner, void* item);
}
