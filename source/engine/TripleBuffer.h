#pragma once

#include <atomic>
#include <cstdint>

namespace gs2
{
    // Lock-free "latest value" exchange between exactly one writer thread and
    // exactly one reader thread. The writer fills writeBuffer() and calls
    // publish(); the reader calls fetch() and then reads readBuffer(), which
    // stays stable until its next fetch(). Neither side ever blocks or allocates.
    template <typename T>
    class TripleBuffer
    {
    public:
        T& writeBuffer() noexcept { return buffers[back]; }

        void publish() noexcept
        {
            back = static_cast<uint8_t> (middle.exchange (static_cast<uint8_t> (back | kDirty), std::memory_order_acq_rel) & kIndexMask);
        }

        // Returns true if a new value was published since the last fetch
        bool fetch() noexcept
        {
            if ((middle.load (std::memory_order_acquire) & kDirty) == 0)
                return false;
            front = static_cast<uint8_t> (middle.exchange (front, std::memory_order_acq_rel) & kIndexMask);
            return true;
        }

        const T& readBuffer() const noexcept { return buffers[front]; }

        // Writer-side helper: publish a value, also seeding the other copies
        // (only call this before the reader starts).
        void reset (const T& value) noexcept
        {
            for (auto& b : buffers)
                b = value;
            middle.store (1, std::memory_order_release);
            back = 0;
            front = 2;
        }

    private:
        static constexpr uint8_t kDirty = 0x4;
        static constexpr uint8_t kIndexMask = 0x3;

        T buffers[3] {};
        std::atomic<uint8_t> middle { 1 };
        uint8_t back = 0;  // writer-owned
        uint8_t front = 2; // reader-owned
    };
} // namespace gs2
