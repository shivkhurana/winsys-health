using System.Collections.Concurrent;
using Microsoft.AspNetCore.Mvc;
using WinSysHealth.Api.Models;

namespace WinSysHealth.Api.Controllers;

[ApiController]
[Route("api/telemetry")]
public sealed class TelemetryController : ControllerBase
{
    private readonly ConcurrentDictionary<string, TelemetryPayload> telemetryStore;

    public TelemetryController(ConcurrentDictionary<string, TelemetryPayload> telemetryStore)
    {
        this.telemetryStore = telemetryStore;
    }

    [HttpPost]
    [ProducesResponseType(StatusCodes.Status202Accepted)]
    public IActionResult Ingest([FromBody] TelemetryPayload payload)
    {
        if (string.IsNullOrWhiteSpace(payload.AgentId)) return BadRequest("agentId is required.");
        telemetryStore[payload.AgentId] = payload;
        return Accepted(new { payload.AgentId, receivedAtUtc = DateTimeOffset.UtcNow });
    }

    [HttpGet]
    public ActionResult<IReadOnlyDictionary<string, TelemetryPayload>> GetAll() => Ok(telemetryStore);

    [HttpGet("{agentId}")]
    public ActionResult<TelemetryPayload> GetAgent(string agentId) =>
        telemetryStore.TryGetValue(agentId, out var payload) ? Ok(payload) : NotFound();
}
