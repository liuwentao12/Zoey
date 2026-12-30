#pragma once

#include "telemetry.h"
#include <array>
#include <cmath>
#include <vector>

namespace zoey {

enum class AnomalyMetric { Memory, Disk, Load };
struct AnomalyEvent {
    AnomalyMetric metric;
    bool raised;
    double value;
    double threshold;
};

// A deterministic evidence layer, not a diagnosis. Three consecutive valid
// samples cross a threshold; a separate recovery threshold avoids oscillation.
class AnomalyDetector {
public:
    explicit AnomalyDetector(int logicalCpus)
        : cpus(logicalCpus) {}

    std::vector<AnomalyEvent> observe(const Telemetry &sample) {
        std::vector<AnomalyEvent> events;
        evaluate(0,AnomalyMetric::Memory,percent(sample.memoryPercent),90,85,events);
        evaluate(1,AnomalyMetric::Disk,percent(sample.diskPercent),90,85,events);
        if (cpus>0)
            evaluate(2,AnomalyMetric::Load,sample.load1,cpus*1.5,cpus,events);
        return events;
    }
private:
    struct State { int run=0; bool active=false; };
    static std::optional<double> percent(std::optional<double> value) {
        return value && *value>=0 && *value<=100 ? value : std::nullopt;
    }
    void evaluate(size_t i,AnomalyMetric metric,std::optional<double> value,
                  double high,double low,std::vector<AnomalyEvent> &events) {
        auto &state=states[i];
        if (!value || !std::isfinite(*value) || *value<0) {
            state.run=0; // unknown is not a recovery
            return;
        }
        const bool crossing=state.active ? *value<=low : *value>=high;
        if (!crossing) { state.run=0; return; }
        if (++state.run<3) return;
        state.active=!state.active;
        state.run=0;
        events.push_back({metric,state.active,*value,state.active?high:low});
    }
    int cpus;
    std::array<State,3> states{};
};
}
