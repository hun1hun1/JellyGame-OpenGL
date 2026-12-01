#pragma once

#include <filesystem>

int RunPlayScene(const std::filesystem::path& root, const std::filesystem::path& trace,
    const std::filesystem::path& capture, bool scaleCheckpoint, bool verify, bool wholeMap);
