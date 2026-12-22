/**
 * \file JsonClock.h
 * \brief Единые монотонные часы модели и её представлений.
 */
#pragma once

#include <QtGlobal>
#include <chrono>

namespace spotty {

inline qint64 jsonMonotonicNow()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace spotty
