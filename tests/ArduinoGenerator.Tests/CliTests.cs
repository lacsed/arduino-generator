using System.Diagnostics;
using System.Text.Json;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public class CliTests : GeneratorTest
{
    private readonly string plant;
    private readonly string supervisor;

    public CliTests()
    {
        string inputs = Directory.CreateDirectory(Path.Combine(Root, "model files")).FullName;
        plant = Path.Combine(inputs, "plant.json");
        supervisor = Path.Combine(inputs, "supervisor.json");
        var idle = new State("idle", Marking.Marked);
        var busy = new State("busy", Marking.Unmarked);
        var start = new Event("start", Controllability.Controllable);
        var done = new Event("done", Controllability.Uncontrollable);
        var cycle = new[] { new Transition(idle, start, busy), new Transition(busy, done, idle) };
        Dfa.ToJsonFile(plant, new Dfa(cycle, idle, "Plant"));
        Dfa.ToJsonFile(supervisor, new Dfa(cycle, idle, "Supervisor"));
    }

    private async Task<(int ExitCode, string Output, string Error)> Run(params string[] args)
    {
        var testBin = new DirectoryInfo(AppContext.BaseDirectory);
        string configuration = testBin.Parent!.Name;
        string cli = Path.GetFullPath(Path.Combine(testBin.FullName, "../../../../../src/ArduinoGenerator.Cli/bin",
            configuration, testBin.Name, "ArduinoGenerator.Cli.dll"));
        Assert.True(File.Exists(cli), $"Build ArduinoGenerator.sln first. Missing: {cli}");
        string? host = Environment.GetEnvironmentVariable("DOTNET_HOST_PATH");
        host ??= Path.GetFileNameWithoutExtension(Environment.ProcessPath) == "dotnet" ? Environment.ProcessPath : "dotnet";
        var start = new ProcessStartInfo(host!)
        {
            WorkingDirectory = Root,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
            ArgumentList = { "exec", cli }
        };
        foreach (string arg in args) start.ArgumentList.Add(arg);
        using var process = Process.Start(start)!;
        var output = process.StandardOutput.ReadToEndAsync();
        var error = process.StandardError.ReadToEndAsync();
        await process.WaitForExitAsync();
        return (process.ExitCode, await output, await error);
    }

    [Fact]
    public async Task RepeatedInputsAndZeroStateLimitProduceMemoryOnlyReport()
    {
        var result = await Run("analyze", "--plant", plant, "--plant", plant,
            "--supervisor", supervisor, "--supervisor", supervisor, "--max-analysis-states", "0", "--report", "json");
        Assert.True(result.ExitCode == 0, result.Error);
        using var json = JsonDocument.Parse(result.Output);
        var report = json.RootElement;
        Assert.Equal(2, report.GetProperty("PlantCount").GetInt32());
        Assert.Equal(2, report.GetProperty("SupervisorCount").GetInt32());
        Assert.Equal(4, report.GetProperty("Memory").GetProperty("Automata").GetArrayLength());
        Assert.Equal("Skipped", report.GetProperty("Analysis").GetProperty("Controllability").GetString());
    }

    [Fact]
    public async Task AnalyzeReportsBehaviorAndMemoryAsJson()
    {
        var result = await Run("analyze", "--plant", plant, "--supervisor", supervisor, "--report", "json");
        Assert.True(result.ExitCode == 0, result.Error);
        using var json = JsonDocument.Parse(result.Output);
        var report = json.RootElement;
        Assert.True(report.GetProperty("IsValid").GetBoolean());
        Assert.Equal(1, report.GetProperty("PlantCount").GetInt32());
        Assert.Equal(1, report.GetProperty("SupervisorCount").GetInt32());
        var analysis = report.GetProperty("Analysis");
        Assert.Equal("Verified", analysis.GetProperty("Controllability").GetString());
        Assert.Equal(2, analysis.GetProperty("ExploredJointStates").GetInt32());
        var memory = report.GetProperty("Memory");
        Assert.True(memory.GetProperty("EstimatedFlashBytes").GetInt64() > 0);
        Assert.True(memory.GetProperty("EstimatedRamBytes").GetInt64() > 0);
        Assert.Equal(2, memory.GetProperty("Automata").GetArrayLength());
    }

    [Fact]
    public async Task DryRunSelectsUnoAndCsrWithoutCreatingFiles()
    {
        var result = await Run("generate", "--plant", plant, "--supervisor", supervisor, "--dry-run",
            "--target", "uno", "--compression", "csr", "--out", Options.OutputDirectory, "--report", "json");
        Assert.True(result.ExitCode == 0, result.Error);
        Assert.Equal(Path.GetDirectoryName(plant), Assert.Single(Directory.EnumerateFileSystemEntries(Root)));
        using var json = JsonDocument.Parse(result.Output);
        var memory = json.RootElement.GetProperty("Memory");
        Assert.Equal("ArduinoUno", memory.GetProperty("Target").GetString());
        Assert.All(memory.GetProperty("Automata").EnumerateArray(),
            machine => Assert.Equal("CsrDerived", machine.GetProperty("SelectedCompression").GetString()));
    }

    [Theory]
    [InlineData("analyze", "ultrades")]
    [InlineData("analyze", "auto")]
    [InlineData("generate", "ultrades")]
    [InlineData("generate", "auto")]
    public async Task ReductionReportsVerifiedTransferLineWithoutPublishing(string command, string mode)
    {
        var (plants, controller) = TransferLine();
        Dfa.ToJsonFile(plant, plants.ToArray());
        Dfa.ToJsonFile(supervisor, controller);
        string[] generation = command == "generate" ? ["--dry-run", "--out", Options.OutputDirectory] : [];
        var result = await Run([command, "--plant", plant, "--supervisor", supervisor,
            "--reduce", mode, "--report", "json", .. generation]);

        Assert.True(result.ExitCode == 0, result.Error);
        Assert.False(Directory.Exists(Options.OutputDirectory));
        using var json = JsonDocument.Parse(result.Output);
        var report = json.RootElement;
        Assert.True(report.GetProperty("IsValid").GetBoolean());
        var entry = Assert.Single(report.GetProperty("SupervisorReductions").EnumerateArray());
        Assert.True(entry.GetProperty("Applied").GetBoolean(), entry.GetProperty("Note").GetString());
        Assert.Equal(6, entry.GetProperty("OriginalStates").GetInt32());
        Assert.Equal(2, entry.GetProperty("ReducedStates").GetInt32());
        Assert.True(entry.GetProperty("FlashBytesSaved").GetInt64() >= 0);
    }

    [Fact]
    public async Task GenerateWritesEsp32SketchAndHonorsUserFilePolicy()
    {
        string[] args = ["generate", "--plant", plant, "--supervisor", supervisor, "--out", Options.OutputDirectory,
            "--target", "esp32", "--compression", "auto", "--no-parallel", "--no-label-comments"];
        var result = await Run(args);
        Assert.True(result.ExitCode == 0, result.Error);
        Assert.Contains("ESP32", result.Output);
        Assert.Contains("scModelInit();", Read("Factory.ino"));
        Assert.Contains("#define SC_TARGET_ESP32 1", Read("ScGeneratedConfig.h"));
        Assert.Contains("plant_0_csrOffsets", Read("ScGeneratedModel.cpp"));
        Assert.DoesNotContain("\"idle\"", Read("ScGeneratedModel.cpp"));
        Assert.True(File.Exists(OutputPath("platformio.ini")));
        File.WriteAllText(OutputPath("UserHooks.cpp"), "// custom");
        Assert.Equal(0, (await Run(args)).ExitCode);
        Assert.Equal("// custom", Read("UserHooks.cpp"));
        Assert.Equal(0, (await Run([.. args, "--overwrite-user-files"])).ExitCode);
        Assert.Contains("scUserSetup", Read("UserHooks.cpp"));
    }

    [Fact]
    public async Task ManifestResolvesInputsAndOutputRelativeToItsDirectory()
    {
        string manifest = Path.Combine(Path.GetDirectoryName(plant)!, "manifest.json");
        File.WriteAllText(manifest, """
            { "plants": ["plant.json"], "supervisors": ["supervisor.json"],
              "out": "Sketch", "target": "mega", "compression": "dedup", "sketchName": "Line" }
            """);
        var result = await Run("generate", "--manifest", manifest, "--report", "json");
        Assert.True(result.ExitCode == 0, result.Error);
        Assert.True(File.Exists(Path.Combine(Path.GetDirectoryName(manifest)!, "Sketch", "Line.ino")));
        using var json = JsonDocument.Parse(result.Output);
        var memory = json.RootElement.GetProperty("Memory");
        Assert.Equal("ArduinoMega2560", memory.GetProperty("Target").GetString());
        Assert.Equal("DeduplicatedMasks", memory.GetProperty("Automata")[0].GetProperty("SelectedCompression").GetString());
    }

    [Fact]
    public async Task StrictRejectsSupervisorThatDisablesUncontrollableEvent()
    {
        var idle = new State("idle", Marking.Marked);
        var busy = new State("busy", Marking.Unmarked);
        var start = new Event("start", Controllability.Controllable);
        var done = new Event("done", Controllability.Uncontrollable);
        Dfa.ToJsonFile(supervisor, new Dfa(new[]
        {
            new Transition(idle, start, busy), new Transition(idle, done, idle)
        }, idle, "Veto"));
        var result = await Run("analyze", "--plant", plant, "--supervisor", supervisor, "--strict", "--report", "json");
        Assert.Equal(1, result.ExitCode);
        using var json = JsonDocument.Parse(result.Output);
        Assert.Equal("Violated", json.RootElement.GetProperty("Analysis").GetProperty("Controllability").GetString());
        Assert.Contains(json.RootElement.GetProperty("Diagnostics").EnumerateArray(),
            d => d.GetProperty("Code").GetString() == "TCS001");
        var normal = await Run("analyze", "--plant", plant, "--supervisor", supervisor);
        Assert.Equal(1, normal.ExitCode);
        Assert.Contains("Error TCS001", normal.Output);
    }

    [Fact]
    public async Task WarningOnlyFailsInStrictModeAndPreventsPublication()
    {
        var idle = new State("idle", Marking.Marked);
        var tick = new Event("tick", Controllability.Uncontrollable);
        Dfa.ToJsonFile(plant, new Dfa(new[] { new Transition(idle, tick, idle) }, idle, "Cycle"));
        var normal = await Run("analyze", "--plant", plant);
        Assert.True(normal.ExitCode == 0, normal.Error);
        Assert.Contains("Warning TCS004", normal.Output);
        var strict = await Run("generate", "--plant", plant, "--strict", "--out", Options.OutputDirectory);
        Assert.Equal(1, strict.ExitCode);
        Assert.False(Directory.Exists(Options.OutputDirectory));
    }

    [Theory]
    [InlineData("--plant", "missing.json", "missing.json")]
    [InlineData("--report", "xml", "--report")]
    [InlineData("--max-analysis-states", "-1", "--max-analysis-states")]
    public async Task InvalidInputsReturnUsageErrors(string flag, string value, string expected)
    {
        var result = await Run("analyze", flag, value);
        Assert.Equal(2, result.ExitCode);
        Assert.Empty(result.Output);
        Assert.Contains(expected, result.Error);
    }
}
