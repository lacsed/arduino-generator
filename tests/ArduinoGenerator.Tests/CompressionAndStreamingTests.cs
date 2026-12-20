using System.Diagnostics;
using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public class CompressionAndStreamingTests : GeneratorTest
{
    private const string RingName = "Sensor ring";

    private static (List<Dfa> Plants, List<Dfa> Supervisors) RepetitiveModel()
    {
        var (plants, supervisors) = Interlocks();
        // Preserve the wide event IDs and 256-entry CSR row used by test_sketch.cpp.
        var idle = new State("idle", Marking.Marked);
        var choices = Enumerable.Range(0, 256)
            .Select(i => new Event($"choice_{i}", Controllability.Controllable)).ToArray();
        plants.Add(new Dfa(choices.Select(e => new Transition(idle, e, idle)), idle, "Choices"));

        // Only the ring gates choice_255: a sensor edge enables it, firing it
        // disables it again. Two distinct masks serve 32 different CSR targets.
        var sensor = new Event("wide_sensor", Controllability.Uncontrollable);
        var states = Enumerable.Range(0, 32).Select(i => new State($"phase {i}", Marking.Marked)).ToArray();
        var edges = states.Select((state, i) => new Transition(state,
            i % 2 == 0 ? sensor : choices[255], states[(i + 1) % states.Length]));
        plants.Add(new Dfa(edges, states[0], RingName));
        return (plants, supervisors);
    }

    [Theory]
    [InlineData(TableCompressionMode.DeduplicatedMasks)]
    [InlineData(TableCompressionMode.CsrDerived)]
    [InlineData(TableCompressionMode.Auto)]
    public void CompressionSavesFlashForTheRingAndTheWholeModel(TableCompressionMode mode)
    {
        var (plants, supervisors) = RepetitiveModel();
        Options.TableCompression = TableCompressionMode.None;
        var dense = INOGenerator.Analyze(plants, supervisors, Options).Memory;
        Options.TableCompression = mode;
        var compressed = INOGenerator.Analyze(plants, supervisors, Options).Memory;

        var original = Assert.Single(dense.Automata, a => a.Name == RingName);
        var selected = Assert.Single(compressed.Automata, a => a.Name == RingName);
        Assert.Equal(TableCompressionMode.None, original.SelectedCompression);
        Assert.Equal(32 * 33, original.SelectedMaskBytes); // 263 events, rounded up to bytes
        Assert.Equal(original.DenseMaskBytes, original.SelectedMaskBytes);
        Assert.Equal(0, dense.FlashBytesSaved);
        if (mode == TableCompressionMode.Auto)
            Assert.True(selected.SelectedCompression is TableCompressionMode.DeduplicatedMasks or TableCompressionMode.CsrDerived);
        else
            Assert.Equal(mode, selected.SelectedCompression);
        Assert.Equal(selected.SelectedCompression == TableCompressionMode.CsrDerived ? 0 : 2 * 33 + 32,
            selected.SelectedMaskBytes);
        Assert.Equal(original.CsrBytes, selected.CsrBytes);
        Assert.True(selected.SelectedMaskBytes < original.SelectedMaskBytes);
        Assert.True(selected.TotalFlashBytes < original.TotalFlashBytes);
        Assert.True(compressed.FlashBytesSaved > 0);
        Assert.Equal(dense.EstimatedFlashBytes, compressed.DenseFlashBytes);
        Assert.Equal(dense.EstimatedFlashBytes - compressed.EstimatedFlashBytes, compressed.FlashBytesSaved);
    }

    [Fact]
    public void GenerateReturnsTheAnalysisAndEveryPublishedFile()
    {
        var (plants, supervisors) = RepetitiveModel();
        var expected = INOGenerator.Analyze(plants, supervisors, Options);
        GenerationResult result = INOGenerator.Generate(plants, supervisors, Options);

        Assert.NotNull(result.Report);
        Assert.True(result.Report.IsValid);
        Assert.Equal(expected.Analysis.ExploredJointStates, result.Report.Analysis.ExploredJointStates);
        Assert.Equal(expected.Memory.EstimatedFlashBytes, result.Report.Memory.EstimatedFlashBytes);
        Assert.Equal(Options.OutputDirectory, result.OutputDirectory);
        Assert.NotEmpty(result.WrittenFiles);
        Assert.Contains(OutputPath("Factory.ino"), result.WrittenFiles);
        Assert.Contains(OutputPath("ScGeneratedModel.cpp"), result.WrittenFiles);
        Assert.Equal(Directory.GetFiles(result.OutputDirectory).Order(), result.WrittenFiles.Order());
        Assert.All(result.WrittenFiles, file => Assert.True(new FileInfo(file).Length > 0, file));
    }

    [Theory]
    [InlineData(TableCompressionMode.None)]
    [InlineData(TableCompressionMode.DeduplicatedMasks)]
    [InlineData(TableCompressionMode.CsrDerived)]
    [InlineData(TableCompressionMode.Auto)]
    public void ParallelAndSequentialLoweringPublishIdenticalBytes(TableCompressionMode mode)
    {
        var (plants, supervisors) = RepetitiveModel();
        Options.TableCompression = mode;
        Options.SketchName = "Factory";
        Options.EnableParallelLowering = false;
        var serial = INOGenerator.Generate(plants, supervisors, Options);
        Options.OutputDirectory = Path.Combine(Root, "Parallel");
        Options.EnableParallelLowering = true;
        var parallel = INOGenerator.Generate(plants, supervisors, Options);

        static string[] Files(string directory) => Directory.GetFiles(directory, "*", SearchOption.AllDirectories)
            .Select(path => Path.GetRelativePath(directory, path)).Order().ToArray();

        var files = Files(serial.OutputDirectory);
        Assert.Contains("ScGeneratedModel.cpp", files);
        Assert.Equal(files, Files(parallel.OutputDirectory));
        foreach (string file in files)
        {
            var expected = File.ReadAllBytes(Path.Combine(serial.OutputDirectory, file));
            var actual = File.ReadAllBytes(Path.Combine(parallel.OutputDirectory, file));
            Assert.True(expected.AsSpan().SequenceEqual(actual), $"Parallel lowering changed {file}");
        }
    }

    [Fact]
    public void SuppressingLabelsShrinksSourceWithoutChangingCodeOrTelemetryNames()
    {
        var (plants, supervisors) = RepetitiveModel();
        Options.EmitLabelComments = true;
        INOGenerator.Generate(plants, supervisors, Options);
        var model = Read("ScGeneratedModel.cpp");
        var hooks = Read("UserHooks.cpp");
        Assert.Contains("// 0: \"phase 0\"", model);
        Assert.Contains("// plant_3: \"Sensor ring\"", hooks);

        Options.OutputDirectory = Path.Combine(Root, "Compact");
        Options.EmitLabelComments = false;
        INOGenerator.Generate(plants, supervisors, Options);

        var compact = Read("ScGeneratedModel.cpp");
        Assert.DoesNotContain("//", compact);
        Assert.Contains("case EVENT_WIDE_SENSOR: return \"wide_sensor\";", compact);
        AssertOnlyLabelsRemoved(model, compact);
        AssertOnlyLabelsRemoved(hooks, Read("UserHooks.cpp"));

        static void AssertOnlyLabelsRemoved(string labeled, string plain)
        {
            Assert.True(plain.Length < labeled.Length);
            var expected = labeled.Split('\n').Where(line => !line.StartsWith("// ") || !line.Contains(": \""));
            Assert.Equal(expected.Where(line => !string.IsNullOrWhiteSpace(line)),
                plain.Split('\n').Where(line => !string.IsNullOrWhiteSpace(line)));
        }
    }

    public static TheoryData<TableCompressionMode, TargetBoard, string> SketchCases
    {
        get
        {
            var cases = new TheoryData<TableCompressionMode, TargetBoard, string>();
            foreach (var mode in Enum.GetValues<TableCompressionMode>())
            foreach (var board in new[] { TargetBoard.Auto, TargetBoard.ArduinoAvr })
            foreach (var standard in new[] { "-std=c++11", "-std=c++17" })
                cases.Add(mode, board, standard);
            return cases;
        }
    }

    [Theory]
    [MemberData(nameof(SketchCases))]
    public async Task EveryRepresentationExecutesTheSameSketchTrace(
        TableCompressionMode mode, TargetBoard board, string standard)
    {
        var (plants, supervisors) = RepetitiveModel();
        Options.TableCompression = mode;
        Options.Target = board;
        var result = INOGenerator.Generate(plants, supervisors, Options);

        var ring = Assert.Single(result.Report.Memory.Automata, a => a.Name == RingName);
        var source = Read("ScGeneratedModel.cpp");
        Assert.Equal(ring.SelectedCompression != TableCompressionMode.CsrDerived,
            source.Contains($"{ring.Id}_enabled["));
        Assert.Equal(ring.SelectedCompression == TableCompressionMode.DeduplicatedMasks,
            source.Contains($"{ring.Id}_enabledRowIndex["));

        // The same C++ assertions check the event masks, pending requests and
        // transition counts after each step, independently of the representation.
        var flags = new List<string> { standard, "-Wall", "-Wextra", "-Werror", "-I." };
        if (board == TargetBoard.ArduinoAvr) flags.Add($"-I{FindAvrMocks()}");
        var binary = OutputPath("test_sketch");
        flags.AddRange(["-x", "c++", "Factory.ino", "ScGeneratedModel.cpp", "UserHooks.cpp",
            "ScCore.cpp", "Automaton.cpp", "ScEsp32Runner.cpp",
            Path.Combine(AppContext.BaseDirectory, "test_sketch.cpp"), "-o", binary]);
        await Run("g++", flags);
        await Run(binary, []);
    }

    private static string FindAvrMocks()
    {
        for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
        {
            var path = Path.Combine(dir.FullName, "tests", "cpp", "mocks", "avr");
            if (Directory.Exists(path)) return path;
        }
        throw new DirectoryNotFoundException($"Cannot find AVR mocks above {AppContext.BaseDirectory}");
    }

    private async Task Run(string program, IEnumerable<string> arguments)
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
