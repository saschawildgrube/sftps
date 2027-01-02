#pragma once

// Attempts include the initial operation. Delays double up to the configured cap.
struct RetryPolicy
{
    long attempts;
    long delay;
    long maxDelay;
};

inline long RetryDelay(const RetryPolicy &policy, long retry)
{
    long delay = policy.delay;
    for (long i = 1; i < retry; ++i)
    {
        if (delay > policy.maxDelay - delay)
        {
            return policy.maxDelay;
        }
        delay *= 2;
    }
    return delay < policy.maxDelay ? delay : policy.maxDelay;
}

inline bool RetryWait(long seconds)
{
    extern bool g_interrupt;
    ULONGLONG deadline = GetTickCount64() + (ULONGLONG)seconds * 1000;
    while (GetTickCount64() < deadline)
    {
        if (g_interrupt)
        {
            return false;
        }
        Sleep(100);
    }
    return !g_interrupt;
}
