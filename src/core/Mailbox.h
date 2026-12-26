#pragma once

#include <array>
#include <atomic>

namespace gs
{
// Hands the latest value of a plain struct to the audio thread without locks or
// waiting on either side. One writer, one reader; the reader always sees a complete
// value, and may skip values it was too slow to collect.
template <typename T>
class Mailbox
{
public:
    void post (const T& value)
    {
        slots[size_t (writeSlot)] = value;
        const int previous = shared.exchange (writeSlot | kFresh, std::memory_order_acq_rel);
        writeSlot = previous & kIndex;
    }

    // Returns true if there was something new, now available from read().
    bool collect()
    {
        if ((shared.load (std::memory_order_relaxed) & kFresh) == 0)
            return false;
        const int previous = shared.exchange (readSlot, std::memory_order_acq_rel);
        readSlot = previous & kIndex;
        return true;
    }

    const T& read() const { return slots[size_t (readSlot)]; }

private:
    static constexpr int kIndex = 3, kFresh = 4;
    std::array<T, 3> slots {};
    std::atomic<int> shared { 1 };
    int writeSlot = 0, readSlot = 2;
};
} // namespace gs
