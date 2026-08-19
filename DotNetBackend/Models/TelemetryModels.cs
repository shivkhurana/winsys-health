namespace WinSysHealth.Api.Models;

public sealed record ThreadTelemetry(uint ThreadId, double CpuPercent);

public sealed record ProcessTelemetry(
    uint ProcessId,
    string Name,
    ulong WorkingSetBytes,
    double CpuPercent,
    bool LeakSuspected,
    IReadOnlyList<ThreadTelemetry> Threads);

public sealed record TelemetryPayload(
    string AgentId,
    long TimestampUnixMs,
    double SystemCpuPercent,
    ulong TotalMemoryBytes,
    ulong AvailableMemoryBytes,
    IReadOnlyList<ProcessTelemetry> Processes);
