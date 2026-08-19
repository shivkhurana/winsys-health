#include "Telemetry.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <pdh.h>
#include <winhttp.h>

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
std::uint64_t FileTimeTicks(const FILETIME& time) {
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return value.QuadPart;
}

std::string EscapeJson(const std::string& value) {
    std::string result;
    result.reserve(value.size() + 8);
    for (const char character : value) {
        if (character == '\\' || character == '"') result.push_back('\\');
        if (character == '\n') { result += "\\n"; continue; }
        result.push_back(character);
    }
    return result;
}

std::uint64_t CpuTicks(HANDLE handle) {
    FILETIME creation{}, exitTime{}, kernel{}, user{};
    if (!GetProcessTimes(handle, &creation, &exitTime, &kernel, &user)) return 0;
    return FileTimeTicks(kernel) + FileTimeTicks(user);
}

double CpuPercent(std::uint64_t currentTicks, std::uint64_t& previousTicks, std::uint64_t elapsed100Ns) {
    const auto delta = currentTicks >= previousTicks ? currentTicks - previousTicks : 0;
    previousTicks = currentTicks;
    if (elapsed100Ns == 0) return 0.0;
    return std::min(100.0, (static_cast<double>(delta) / static_cast<double>(elapsed100Ns)) * 100.0);
}
}

SystemSampler::SystemSampler() : previousSampleTime_(std::chrono::steady_clock::now()) {
    PDH_HQUERY query{};
    PDH_HCOUNTER counter{};
    if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS &&
        PdhAddCounterW(query, L"\\Processor(_Total)\\% Processor Time", 0, &counter) == ERROR_SUCCESS &&
        PdhCollectQueryData(query) == ERROR_SUCCESS) {
        systemCpuQuery_ = query;
        systemCpuCounter_ = counter;
    } else if (query != nullptr) {
        PdhCloseQuery(query);
    }
}

SystemSampler::~SystemSampler() {
    if (systemCpuQuery_ != nullptr) PdhCloseQuery(static_cast<PDH_HQUERY>(systemCpuQuery_));
}

TelemetryPayload SystemSampler::Sample() {
    const auto now = std::chrono::steady_clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - previousSampleTime_).count();
    previousSampleTime_ = now;

    MEMORYSTATUSEX memory{ sizeof(memory) };
    GlobalMemoryStatusEx(&memory);
    TelemetryPayload payload;
    payload.agentId = "winsyshealth-agent";
    payload.timestampUnixMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    payload.totalMemoryBytes = memory.ullTotalPhys;
    payload.availableMemoryBytes = memory.ullAvailPhys;

    double systemCpu = 0.0;
    if (systemCpuQuery_ != nullptr) {
        auto query = static_cast<PDH_HQUERY>(systemCpuQuery_);
        auto counter = static_cast<PDH_HCOUNTER>(systemCpuCounter_);
        if (PdhCollectQueryData(query) == ERROR_SUCCESS) {
            PDH_FMT_COUNTERVALUE value{};
            if (PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, nullptr, &value) == ERROR_SUCCESS) {
                systemCpu = value.doubleValue;
            }
        }
    }
    // Process CPU is measured below. This aggregate remains conservative if the PDH query cannot be read.
    payload.systemCpuPercent = systemCpu;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return payload;
    PROCESSENTRY32W processEntry{ sizeof(processEntry) };
    if (Process32FirstW(snapshot, &processEntry)) {
        do {
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, processEntry.th32ProcessID);
            if (process == nullptr) continue;
            PROCESS_MEMORY_COUNTERS counters{};
            ProcessSample sample;
            sample.processId = processEntry.th32ProcessID;
            char name[MAX_PATH]{};
            WideCharToMultiByte(CP_UTF8, 0, processEntry.szExeFile, -1, name, MAX_PATH, nullptr, nullptr);
            sample.name = name;
            if (GetProcessMemoryInfo(process, &counters, sizeof(counters))) sample.workingSetBytes = counters.WorkingSetSize;
            auto& processHistory = history_[sample.processId];
            sample.cpuPercent = CpuPercent(CpuTicks(process), processHistory.previousCpuTicks,
                static_cast<std::uint64_t>(elapsed) * 10000);
            CloseHandle(process);

            if (sample.workingSetBytes > processHistory.previousWorkingSet + 1024 * 1024) ++processHistory.risingSamples;
            else if (sample.workingSetBytes + 1024 * 1024 < processHistory.previousWorkingSet) processHistory.risingSamples = 0;
            sample.leakSuspected = processHistory.risingSamples >= 5;
            processHistory.previousWorkingSet = sample.workingSetBytes;

            HANDLE threads = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            if (threads != INVALID_HANDLE_VALUE) {
                THREADENTRY32 threadEntry{ sizeof(threadEntry) };
                if (Thread32First(threads, &threadEntry)) do {
                    if (threadEntry.th32OwnerProcessID != sample.processId) continue;
                    HANDLE thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, threadEntry.th32ThreadID);
                    if (thread != nullptr) {
                        auto& threadHistory = threadHistory_[threadEntry.th32ThreadID];
                        sample.threads.push_back({ threadEntry.th32ThreadID,
                            CpuPercent(CpuTicks(thread), threadHistory.previousCpuTicks,
                                static_cast<std::uint64_t>(elapsed) * 10000) });
                        CloseHandle(thread);
                    }
                } while (Thread32Next(threads, &threadEntry));
                CloseHandle(threads);
            }
            payload.processes.push_back(std::move(sample));
        } while (Process32NextW(snapshot, &processEntry));
    }
    CloseHandle(snapshot);
    return payload;
}

std::string SerializeJson(const TelemetryPayload& payload) {
    std::ostringstream json;
    json << std::fixed << std::setprecision(2);
    json << "{\"agentId\":\"" << EscapeJson(payload.agentId) << "\",\"timestampUnixMs\":" << payload.timestampUnixMs
         << ",\"systemCpuPercent\":" << payload.systemCpuPercent << ",\"totalMemoryBytes\":" << payload.totalMemoryBytes
         << ",\"availableMemoryBytes\":" << payload.availableMemoryBytes << ",\"processes\":[";
    for (std::size_t index = 0; index < payload.processes.size(); ++index) {
        if (index) json << ',';
        const auto& process = payload.processes[index];
        json << "{\"processId\":" << process.processId << ",\"name\":\"" << EscapeJson(process.name)
             << "\",\"workingSetBytes\":" << process.workingSetBytes << ",\"cpuPercent\":" << process.cpuPercent
             << ",\"leakSuspected\":" << (process.leakSuspected ? "true" : "false") << ",\"threads\":[";
        for (std::size_t threadIndex = 0; threadIndex < process.threads.size(); ++threadIndex) {
            if (threadIndex) json << ',';
              json << "{\"threadId\":" << process.threads[threadIndex].threadId
                  << ",\"cpuPercent\":" << process.threads[threadIndex].cpuPercent << "}";
        }
        json << "]}";
    }
    json << "]}";
    return json.str();
}

bool SendJsonHttp(const std::wstring& url, const std::string& json, std::string& error) {
    URL_COMPONENTS parts{ sizeof(parts) };
    wchar_t host[256]{}, path[2048]{};
    parts.lpszHostName = host; parts.dwHostNameLength = ARRAYSIZE(host);
    parts.lpszUrlPath = path; parts.dwUrlPathLength = ARRAYSIZE(path);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) { error = "Invalid endpoint URL"; return false; }
    HINTERNET session = WinHttpOpen(L"WinSysHealthAgent/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host, parts.nPort, 0) : nullptr;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"POST", path, nullptr, nullptr, nullptr,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    const wchar_t headers[] = L"Content-Type: application/json\r\n";
    BOOL sent = request && WinHttpSendRequest(request, headers, -1L, (LPVOID)json.data(), static_cast<DWORD>(json.size()),
        static_cast<DWORD>(json.size()), 0) && WinHttpReceiveResponse(request, nullptr);
    if (!sent) error = "WinHTTP request failed: " + std::to_string(GetLastError());
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return sent == TRUE;
}
