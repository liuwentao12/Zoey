#include "core/telemetry.h"
#include <chrono>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

int main()
{
    const auto dir = fs::temp_directory_path() /
        ("zoey-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) return 1;
    const auto missing = dir / "missing";
    const auto empty = zoey::sampleTelemetry(missing, missing, missing);
    fs::create_directory(dir / "thermal_zone0");
    fs::create_directory(dir / "thermal_zone1");
    std::ofstream(dir / "thermal_zone0/temp") << "50000";
    std::ofstream(dir / "thermal_zone1/temp") << "62500";
    std::ofstream(dir / "thermal_zone1/type") << "soc-thermal";
    std::ofstream(dir / "meminfo") << "MemAvailable: 25 kB\nMemTotal: 100 kB\n";
    std::ofstream(dir / "loadavg") << "0.00 1.00 2.00";
    const auto sample = zoey::sampleTelemetry(dir, dir, dir);
    std::ofstream(dir / "meminfo") << "MemTotal: 10 kB\nMemAvailable: 20 kB";
    std::ofstream(dir / "thermal_zone1/temp") << "invalid";
    std::ofstream(dir / "loadavg") << "-1";
    const auto partial = zoey::sampleTelemetry(dir, dir, missing);
    fs::remove_all(dir);
    if (empty.available() || sample.temperatureC != 62.5 || sample.zone != "soc-thermal"
        || sample.memoryPercent != 75.0 || sample.load1 != 0.0 || !sample.diskPercent
        || *sample.diskPercent < 0 || *sample.diskPercent > 100 || partial.memoryPercent
        || partial.temperatureC != 50.0 || partial.load1 || partial.diskPercent) {
        std::cerr << "Unexpected telemetry values\n";
        return 1;
    }
    return 0;
}
