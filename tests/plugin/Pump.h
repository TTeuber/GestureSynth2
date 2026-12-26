#pragma once

#include <juce_events/juce_events.h>

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
#else
namespace juce::detail
{
bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages);
}
#endif

// Lets timers and messages run until something is true, or time is up.
template <typename Condition>
bool pumpUntil (int milliseconds, Condition&& done)
{
    const auto end = juce::Time::getMillisecondCounter() + juce::uint32 (milliseconds);
    while (! done())
    {
        if (juce::Time::getMillisecondCounter() > end)
            return false;
       #if JUCE_MAC
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.01, true);
       #else
        if (! juce::detail::dispatchNextMessageOnSystemQueue (true))
            juce::Thread::sleep (2);
       #endif
    }
    return true;
}
inline void pump (int milliseconds)
{
    pumpUntil (milliseconds, [] { return false; });
}
