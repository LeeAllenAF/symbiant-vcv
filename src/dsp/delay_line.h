#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace vagary {

// Circular buffer read at any fractional delay. Allocate with prepare(), never while
// sound is made; everything else is real-time safe.
class DelayLine
{
public:
    void prepare(int maxDelaySamples)
    {
        const std::size_t needed = static_cast<std::size_t>(std::max(1, maxDelaySamples)) + 4;
        std::size_t size = 8;
        while (size < needed)
            size *= 2;
        buffer_.assign(size, 0.0f);
        mask_ = size - 1;
        write_ = 0;
    }

    void clear() noexcept { std::fill(buffer_.begin(), buffer_.end(), 0.0f); }

    void push(float x) noexcept
    {
        write_ = (write_ + 1) & mask_;
        buffer_[write_] = x;
    }

    // 1 = the sample before the newest. `delay` must be at least 1 and at most the
    // prepared maximum. Cubic interpolation, so moving delays stay clean.
    float read(float delay) const noexcept
    {
        const int whole = static_cast<int>(delay);
        const float t = delay - static_cast<float>(whole);
        const std::size_t from = static_cast<std::size_t>(whole);
        const float a = at(from - 1), b = at(from), c = at(from + 1), d = at(from + 2);
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * t + c2) * t + c1) * t + b;
    }

private:
    float at(std::size_t delay) const noexcept { return buffer_[(write_ - delay) & mask_]; }

    std::vector<float> buffer_ = std::vector<float>(8, 0.0f);
    std::size_t mask_ = 7;
    std::size_t write_ = 0;
};

} // namespace vagary
