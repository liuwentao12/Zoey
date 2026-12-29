#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace zoey {
struct Telemetry {
    std::optional<double> temperatureC, memoryPercent, diskPercent, load1;
    std::string zone;
    bool available() const { return temperatureC || memoryPercent || diskPercent || load1; }
};

// Alternate roots allow deterministic testing without touching system files.
Telemetry sampleTelemetry(const std::filesystem::path &proc = "/proc",
                          const std::filesystem::path &thermal = "/sys/class/thermal",
                          const std::filesystem::path &disk = "/");
} // namespace zoey
