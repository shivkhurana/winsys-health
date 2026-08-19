using System.Collections.Concurrent;
using System.Text.Json;
using System.Text.Json.Serialization;
using WinSysHealth.Api.Models;

var builder = WebApplication.CreateBuilder(args);
builder.Services.AddSingleton<ConcurrentDictionary<string, TelemetryPayload>>();
builder.Services.AddControllers().AddJsonOptions(options =>
{
    options.JsonSerializerOptions.PropertyNamingPolicy = JsonNamingPolicy.CamelCase;
    options.JsonSerializerOptions.DictionaryKeyPolicy = JsonNamingPolicy.CamelCase;
    options.JsonSerializerOptions.NumberHandling = JsonNumberHandling.Strict;
});

var app = builder.Build();
app.MapGet("/health", () => Results.Ok(new { status = "ok", service = "WinSysHealth.Api" }));
app.MapControllers();
app.Run();
