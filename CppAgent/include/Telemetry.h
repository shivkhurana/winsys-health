#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct ThreadSample {
    std::uint32_t threadId{};
    double cpuPercent{};
};

struct ProcessSample {
    std::uint32_t processId{};
    std::string name;
    std::uint64_t workingSetBytes{};
    double cpuPercent{};
    std::vector<ThreadSample> threads;
    bool leakSuspected{};
};

struct TelemetryPayload {
    std::string agentId;
    std::int64_t timestampUnixMs{};
    double systemCpuPercent{};
    std::uint64_t totalMemoryBytes{};
    std::uint64_t availableMemoryBytes{};
    std::vector<ProcessSample> processes;
};

class SystemSampler {
public:
    SystemSampler();
    ~SystemSampler();
    SystemSampler(const SystemSampler&) = delete;
    SystemSampler& operator=(const SystemSampler&) = delete;
    TelemetryPayload Sample();

private:
    struct ProcessHistory {
        std::uint64_t previousWorkingSet{};
        std::uint64_t previousCpuTicks{};
        int risingSamples{};
    };

    struct ThreadHistory {
        std::uint64_t previousCpuTicks{};
    };

    void* systemCpuQuery_{};
    void* systemCpuCounter_{};
    std::unordered_map<std::uint32_t, ProcessHistory> history_;
    std::unordered_map<std::uint32_t, ThreadHistory> threadHistory_;
    std::chrono::steady_clock::time_point previousSampleTime_;
};

std::string SerializeJson(const TelemetryPayload& payload);
bool SendJsonHttp(const std::wstring& url, const std::string& json, std::string& error);
