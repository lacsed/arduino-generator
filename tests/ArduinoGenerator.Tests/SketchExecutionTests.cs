using System.Diagnostics;
using PFC_Final;

namespace ArduinoGenerator.Tests;

public class SketchExecutionTests : GeneratorTest
{
    [Theory]
    [InlineData(TargetBoard.ArduinoAvr, "avr", "__AVR__")]
    [InlineData(TargetBoard.Esp32, "esp32", "ESP32")]
    public async Task GeneratedSketchRunsWithBoardMocks(TargetBoard target, string board, string macro)
    {
        Options.Target = target;
        if (target == TargetBoard.Esp32)
        {
            Options.EnableEsp32FreeRtos = true;
            Options.EnableEsp32LightSleep = true;
            Options.EnableSerialTelemetry = true;
            Options.ControllablePriorityPolicy = PriorityPolicy.DeterministicPriority;
            Options.ControllablePriorityOrder = ["início-1"];
        }
        Generate();

        var mocks = Path.Combine(FindMocks(), board);
        var harness = Path.Combine(AppContext.BaseDirectory, "test_sketch.cpp");
        var binary = OutputPath("test_sketch");
        await Run("g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", $"-D{macro}",
            $"-I{mocks}", "-I.", "-x", "c++", "Factory.ino", "ScGeneratedModel.cpp",
            "UserHooks.cpp", "ScCore.cpp", "Automaton.cpp", "ScEsp32Runner.cpp", harness, "-o", binary);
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
