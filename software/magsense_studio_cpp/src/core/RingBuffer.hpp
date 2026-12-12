#pragma once

#include "core/MagFrame.hpp"

#include <cstddef>
#include <mutex>
#include <vector>

namespace magsense::core {

/// Thread-safe, fixed-capacity circular buffer storing synchronized 5-sensor MagFrames.
/// Separates high-rate acquisition (up to 1000+ Hz) from UI rendering (30-60 FPS) without
/// unbounded heap growth.
class MultiChannelRingBuffer {
public:
    explicit MultiChannelRingBuffer(std::size_t capacity = 2000)
        : m_capacity(capacity == 0 ? 1 : capacity)
        , m_buffer(m_capacity)
    {}

    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_writeIdx = 0;
        m_count = 0;
        m_totalPushed = 0;
        m_overwritten = 0;
    }

    void push(const MagFrame& frame) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_buffer[m_writeIdx] = frame;
        m_writeIdx = (m_writeIdx + 1) % m_capacity;
        if (m_count < m_capacity) {
            ++m_count;
        } else {
            ++m_overwritten;
        }
        ++m_totalPushed;
    }

    std::size_t capacity() const { return m_capacity; }

    std::size_t count() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_count;
    }

    uint64_t totalPushed() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_totalPushed;
    }

    uint64_t overwrittenCount() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_overwritten;
    }

    bool latest(MagFrame& outFrame) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_count == 0) {
            return false;
        }
        const std::size_t idx = (m_writeIdx + m_capacity - 1) % m_capacity;
        outFrame = m_buffer[idx];
        return true;
    }

    std::vector<MagFrame> getChronological(std::size_t maxSamples = 0) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_count == 0) {
            return {};
        }
        const std::size_t take = (maxSamples > 0 && maxSamples < m_count) ? maxSamples : m_count;
        std::vector<MagFrame> out;
        out.reserve(take);

        const std::size_t oldestIdx = (m_count < m_capacity) ? 0 : m_writeIdx;
        const std::size_t startOffset = m_count - take;
        for (std::size_t i = 0; i < take; ++i) {
            const std::size_t ringIdx = (oldestIdx + startOffset + i) % m_capacity;
            out.push_back(m_buffer[ringIdx]);
        }
        return out;
    }

private:
    const std::size_t m_capacity;
    mutable std::mutex m_mutex;
    std::vector<MagFrame> m_buffer;
    std::size_t m_writeIdx = 0;
    std::size_t m_count = 0;
    uint64_t m_totalPushed = 0;
    uint64_t m_overwritten = 0;
};

} // namespace magsense::core
