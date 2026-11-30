// Esia - thread batches and leases (include/esia/core/lease.hpp).
#include "esia/core/lease.hpp"
#include <atomic>
#include <cstdio>

namespace esia
{
    namespace
    {
        // The calling thread's batch. Trivially destructible on purpose: nothing runs at thread exit, so a library
        // unloaded while threads live (a DLL loaded at run time) leaves no destructor behind. A thread that exits with
        // its batch open keeps what it pinned (memory, never a wrong glyph).
        constexpr int kMaxThreadPins = 64;
        struct ThreadBatch
        {
            bool open;
            int count;
            Lease::Pin pins[kMaxThreadPins];
        };
        thread_local ThreadBatch tBatch;

        void ReleasePins(const Lease::Pin* pins, std::size_t n)
        {
            for (std::size_t i = 0; i < n; ++i)
                if (pins[i].owner)
                    pins[i].owner->Unpin(pins[i].item);
        }
    }

    // Lease's private storage, for EndThreadBatch
    struct ThreadBatchAccess
    {
        static std::vector<Lease::Pin>& Pins(Lease& l) { return l.pins_; }
    };

    Lease& Lease::operator=(Lease&& o) noexcept
    {
        if (this != &o)
        {
            Release();
            pins_ = static_cast<std::vector<Pin>&&>(o.pins_);
            o.pins_.clear();
        }
        return *this;
    }

    void Lease::Release()
    {
        if (pins_.empty())
            return;
        std::vector<Pin> pins = static_cast<std::vector<Pin>&&>(pins_);
        pins_.clear();
        ReleasePins(pins.data(), pins.size());
    }

    void Lease::Merge(Lease&& other)
    {
        if (&other == this)
            return;
        pins_.insert(pins_.end(), other.pins_.begin(), other.pins_.end());
        other.pins_.clear();
    }

    void BeginThreadBatch()
    {
        ThreadBatch& b = tBatch;
        if (b.open && b.count > 0)
        {
            // the previous batch's lists were rendered (the frame contract): its pins go
            const int n = b.count;
            b.count = 0;
            ReleasePins(b.pins, (std::size_t)n);
        }
        b.open = true;
        b.count = 0;
    }

    Lease EndThreadBatch()
    {
        ThreadBatch& b = tBatch;
        Lease l;
        if (b.open && b.count > 0)
            ThreadBatchAccess::Pins(l).assign(b.pins, b.pins + b.count);
        b.open = false;
        b.count = 0;
        return l;
    }

    bool InThreadBatch() { return tBatch.open; }

    bool PinInThreadBatch(PinOwner* owner, void* item)
    {
        {
            ThreadBatch& b = tBatch;
            if (!b.open)
                return false;
            for (int i = 0; i < b.count; ++i)
                if (b.pins[i].owner == owner && b.pins[i].item == item)
                    return false;
            if (b.count == kMaxThreadPins)
            {
                // more atlas generations than any drawing touches: pinned without a record (held until exit)
                static std::atomic<bool> warned{false};
                if (!warned.exchange(true))
                    std::fprintf(stderr, "esia: a thread batch pinned more than %d atlas generations\n", kMaxThreadPins);
                return true;
            }
            b.pins[b.count++] = Lease::Pin{owner, item};
            return true;
        }
    }
}
