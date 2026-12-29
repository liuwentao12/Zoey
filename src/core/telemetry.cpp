#include "telemetry.h"

#include <cmath>
#include <fstream>
#include <sstream>

namespace zoey {
namespace fs = std::filesystem;

Telemetry sampleTelemetry(const fs::path &proc, const fs::path &thermal, const fs::path &disk)
{
    Telemetry result;
    std::ifstream mem(proc / "meminfo");
    long long total = -1, available = -1;
    std::string line;
    while (std::getline(mem, line)) {
        std::istringstream fields(line);
        std::string key, unit;
        long long value;
        if (!(fields >> key >> value >> unit) || unit != "kB")
            continue;
        if (key == "MemTotal:") total = value;
        if (key == "MemAvailable:") available = value;
    }
    if (total > 0 && available >= 0 && available <= total)
        result.memoryPercent = 100.0 * (total - available) / total;

    double load;
    if (std::ifstream(proc / "loadavg") >> load && std::isfinite(load) && load >= 0)
        result.load1 = load;

    std::error_code ec;
    const auto space = fs::space(disk, ec);
    if (!ec && space.capacity > 0 && space.free <= space.capacity) {
        const auto used = space.capacity - space.free;
        const double usable = double(used) + double(space.available);
        if (usable > 0) result.diskPercent = 100.0 * used / usable;
    }

    // The hottest readable thermal zone may be a GPU or SoC sensor, not a CPU.
    fs::directory_iterator it(thermal, ec);
    for (; !ec && it != fs::directory_iterator{}; it.increment(ec)) {
        const auto path = it->path();
        const auto name = path.filename().string();
        if (name.rfind("thermal_zone", 0) != 0) continue;
        long milli;
        if (!(std::ifstream(path / "temp") >> milli) || milli < -40000 || milli > 200000)
            continue;
        const double celsius = milli / 1000.0;
        if (!result.temperatureC || celsius > *result.temperatureC) {
            result.temperatureC = celsius;
            std::string type;
            std::ifstream(path / "type") >> type;
            result.zone = type.empty() ? name : type.substr(0, 32);
        }
    }
    return result;
}
} // namespace zoey
