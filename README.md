# WinSysHealth

WinSysHealth is a Windows system monitoring utility with a native C++ agent and an ASP.NET Core telemetry API.

## Structure

```text
WinSysHealth/
  CppAgent/
    CMakeLists.txt
    include/Telemetry.h
    src/Telemetry.cpp
    src/main.cpp
  DotNetBackend/
    WinSysHealth.Api.csproj
    Program.cs
    Controllers/TelemetryController.cs
    Models/TelemetryModels.cs
```

## Architecture

- **CppAgent** samples processes and threads using Toolhelp32, `GetProcessTimes`, `GetThreadTimes`, `GetProcessMemoryInfo`, and `GlobalMemoryStatusEx`. A PDH system CPU counter is also maintained for a low-cost aggregate CPU signal.
- **DotNetBackend** exposes `POST /api/telemetry`, stores the latest payload per agent in a `ConcurrentDictionary`, and exposes `GET /api/telemetry` and `GET /api/telemetry/{agentId}`.
- The default transport is HTTP on `127.0.0.1:5078`. This keeps the sample easy to inspect and can be replaced with named pipes when the API is hosted in the same Windows security boundary.
- Leak detection is heuristic: a process is flagged after five consecutive samples with a positive working-set slope and no meaningful release. It is a signal for investigation, not proof of a leak.

## Build and run

### API

From a Developer PowerShell or a machine with the .NET 8 SDK:

```powershell
cd DotNetBackend
dotnet run --urls http://127.0.0.1:5078
```

### Agent

Install Visual Studio 2022 with **Desktop development with C++** and CMake, then use a Developer PowerShell:

```powershell
cd CppAgent
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\winsyshealth-agent.exe --endpoint http://127.0.0.1:5078/api/telemetry --interval-ms 1000
```

The API can be checked at `http://127.0.0.1:5078/health`.

## Performance and security notes

The agent uses one sampling worker, reserves bounded history, and sends one compact batch per interval. Validate the measured overhead on the target fleet; the `<2%` target depends on process count, sampling interval, and transport latency. For production, bind the API to a protected interface, add authentication, use HTTPS or authenticated named pipes, and apply request-size/rate limits.
