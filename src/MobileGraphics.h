#pragma once

#include <cstdint>

namespace StageTen {
struct GraphicsSettings {
    int scalePercent = 80;
    int frameLimit = 60;

    static constexpr GraphicsSettings FromValues(int scalePercent, int frameLimit)
    {
        return {scalePercent == 60 || scalePercent == 100 ? scalePercent : 80, frameLimit == 120 ? 120 : 60};
    }

    constexpr int Packed() const { return scalePercent * 1000 + frameLimit; }

    static constexpr GraphicsSettings FromPacked(int value)
    {
        return FromValues(value / 1000, value % 1000);
    }
};

class FrameLimiter {
public:
    std::uint64_t Remaining(std::uint64_t now) const
    {
        return deadline > now ? deadline - now : 0;
    }

    void BeginFrame(std::uint64_t now, GraphicsSettings settings)
    {
        const auto framesPerSecond = static_cast<std::uint64_t>(settings.frameLimit);
        deadline = now + (1'000'000'000 + framesPerSecond - 1) / framesPerSecond;
    }

    void Reset() { deadline = 0; }

private:
    std::uint64_t deadline = 0;
};
}
