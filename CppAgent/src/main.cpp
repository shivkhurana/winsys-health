#include "Telemetry.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

int wmain(int argc, wchar_t* argv[]) {
    std::wstring endpoint = L"http://127.0.0.1:5078/api/telemetry";
    int intervalMs = 1000;
    for (int index = 1; index < argc; ++index) {
        std::wstring argument = argv[index];
        if (argument == L"--endpoint" && index + 1 < argc) endpoint = argv[++index];
        else if (argument == L"--interval-ms" && index + 1 < argc) intervalMs = std::max(250, _wtoi(argv[++index]));
    }

    SystemSampler sampler;
    std::wcout << L"WinSysHealth agent started. Endpoint: " << endpoint << L"\n";
    while (true) {
        const auto payload = sampler.Sample();
        std::string error;
        if (!SendJsonHttp(endpoint, SerializeJson(payload), error)) std::cerr << error << '\n';
        std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
    }
}
