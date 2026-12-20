using System.Diagnostics;
using PFC_Final;
using UltraDES;

namespace ArduinoGenerator.Tests;

public class SketchExecutionTests : SketchTest
{
    [Theory]
    [InlineData(TargetBoard.Auto, "host")]
    [InlineData(TargetBoard.ArduinoAvr, "avr")]
    [InlineData(TargetBoard.Esp8266, "arduino")]
    [InlineData(TargetBoard.Esp32, "esp32")]
    [InlineData(TargetBoard.Esp32S2, "esp32")]
    [InlineData(TargetBoard.Esp32S3, "esp32")]
    [InlineData(TargetBoard.Esp32C3, "esp32")]
    [InlineData(TargetBoard.Esp32C6, "esp32")]
    [InlineData(TargetBoard.Esp32H2, "esp32")]
    [InlineData(TargetBoard.ArduinoGeneric, "arduino")]
    public Task GeneratedSketchRunsWithBoardMocks(TargetBoard target, string board) =>
        CompileAndRunSketch(target, board, "-std=c++17");

    [Fact]
    public Task GeneratedAvrSketchRunsWithCpp11() =>
        CompileAndRunSketch(TargetBoard.ArduinoAvr, "avr", "-std=c++11");

    private async Task CompileAndRunSketch(TargetBoard target, string board, string standard)
    {
        Options.Target = target;
        if (board == "esp32")
        {
            Options.EnableEsp32FreeRtos = true;
            Options.EnableEsp32LightSleep = true;
            Options.EnableSerialTelemetry = true;
            Options.ControllablePriorityPolicy = PriorityPolicy.DeterministicPriority;
            Options.ControllablePriorityOrder = ["início-1"];
        }
        var (plants, supervisors) = Interlocks();
        // A wide row requires binary search, 16-bit offsets and multiple mask words.
        var idle = new State("idle", Marking.Marked);
        var busy = new State("busy", Marking.Unmarked);
        var choices = Enumerable.Range(0, 256).Select(i =>
            new Transition(idle, new Event($"choice_{i}", Controllability.Controllable), busy));
        plants.Add(new DeterministicFiniteAutomaton(choices, idle, "Choices"));
        var sensor = new Event("wide_sensor", Controllability.Uncontrollable);
        plants.Add(new DeterministicFiniteAutomaton(new[] { new Transition(idle, sensor, busy) }, idle, "Sensor"));
        INOGenerator.ConvertDEStoINO(plants, supervisors, Options);

        await RunSketch(board, standard, "UserHooks.cpp", Path.Combine(AppContext.BaseDirectory, "test_sketch.cpp"));
    }
}

public abstract class SketchTest : GeneratorTest
{
    protected async Task RunSketch(string board, string standard, params string[] harness)
    {
        var mocks = FindMocks();
        var localMocks = Path.Combine(Directory.GetParent(mocks)!.Parent!.FullName, "ArduinoGenerator.Tests", "mocks");
        var flags = new List<string> { standard, "-Wall", "-Wextra", "-Werror", "-I." };
        if (board == "arduino")
        {
            flags.Add($"-I{localMocks}");
            flags.Add($"-I{mocks}");
        }
        else if (board != "host") flags.Add($"-I{Path.Combine(mocks, board)}");
        if (Options.Target is TargetBoard.Esp32C3 or TargetBoard.Esp32C6 or TargetBoard.Esp32H2)
            flags.AddRange(["-include", Path.Combine(localMocks, "RiscV.h")]);

        var binary = OutputPath("test_sketch");
        flags.AddRange(["-x", "c++", "Factory.ino", "ScGeneratedModel.cpp",
            "ScCore.cpp", "Automaton.cpp", "ScEsp32Runner.cpp", .. harness, "-o", binary]);
        await Run("g++", flags.ToArray());
        await Run(binary);
    }

    private static string FindMocks()
    {
        for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
        {
            var path = Path.Combine(dir.FullName, "tests", "cpp", "mocks");
            if (Directory.Exists(path)) return path;
        }
        throw new DirectoryNotFoundException($"Cannot find tests/cpp/mocks above {AppContext.BaseDirectory}");
    }

    private async Task Run(string program, params string[] arguments)
    {
        var start = new ProcessStartInfo(program)
        {
            WorkingDirectory = Options.OutputDirectory,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true
        };
        foreach (var argument in arguments) start.ArgumentList.Add(argument);

        using var process = Process.Start(start) ?? throw new InvalidOperationException($"Cannot start {program}");
        var stdout = process.StandardOutput.ReadToEndAsync();
        var stderr = process.StandardError.ReadToEndAsync();
        using var timeout = new CancellationTokenSource(TimeSpan.FromMinutes(1));
        try
        {
            await process.WaitForExitAsync(timeout.Token);
        }
        catch (OperationCanceledException)
        {
            process.Kill(entireProcessTree: true);
            await process.WaitForExitAsync();
            throw new TimeoutException($"{program} timed out.\n{await stdout}\n{await stderr}");
        }

        Assert.True(process.ExitCode == 0,
            $"{program} exited with {process.ExitCode}.\n{await stdout}\n{await stderr}");
    }
}
