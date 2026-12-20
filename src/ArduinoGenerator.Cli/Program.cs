using System.Text.Json;
using System.Text.Json.Serialization;
using PFC_Final;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

if (args.Contains("--help") || args.Contains("-h"))
{
    Console.WriteLine(CliArguments.Help);
    return 0;
}

try
{
    var cli = CliArguments.Parse(args);
    var plants = Load(cli.Plants);
    var supervisors = Load(cli.Supervisors);

    // Generate can publish even with diagnostic errors. Check the policy before writing.
    var report = INOGenerator.Analyze(plants, supervisors, cli.Options);
    bool failed = !report.IsValid || (cli.Strict && HasWarningOrViolation(report));
    GenerationResult? result = null;
    if (cli.Generate && !failed)
    {
        result = INOGenerator.Generate(plants, supervisors, cli.Options);
        report = result.Report;
    }

    if (cli.Json)
    {
        Console.WriteLine(JsonSerializer.Serialize(report, new JsonSerializerOptions
        {
            WriteIndented = true,
            Converters = { new JsonStringEnumConverter() }
        }));
    }
    else
    {
        PrintSummary(report);
        if (result != null)
            Console.WriteLine($"Wrote {result.WrittenFiles.Count} files to {result.OutputDirectory}");
        else if (failed && report.IsValid)
            Console.WriteLine("Strict mode rejected the model.");
    }
    return failed ? 1 : 0;
}
catch (Exception ex) when (ex is ArgumentException or IOException or UnauthorizedAccessException
                           or InvalidOperationException or JsonException or InvalidDataException)
{
    Console.Error.WriteLine($"Error: {ex.Message}");
    Console.Error.WriteLine("Use --help for usage.");
    return 2;
}

static List<Dfa> Load(IEnumerable<string> paths)
{
    var machines = new List<Dfa>();
    foreach (string path in paths)
    {
        if (!File.Exists(path)) throw new FileNotFoundException($"Model file not found: {path}");
        int before = machines.Count;
        try
        {
            // UltraDES exports a collection per file and parses it lazily.
            machines.AddRange(Dfa.FromJsonFile(path));
        }
        catch (Exception ex)
        {
            throw new InvalidDataException($"Cannot load UltraDES model '{path}': {ex.Message}", ex);
        }
        if (machines.Count == before) throw new InvalidDataException($"No automata in '{path}'.");
    }
    return machines;
}

static bool HasWarningOrViolation(GenerationReport report)
{
    var a = report.Analysis;
    return report.Diagnostics.Any(d => d.Severity == DiagnosticSeverity.Warning)
        || a.Controllability == AnalysisStatus.Violated || a.Nonblocking == AnalysisStatus.Violated
        || a.DeadlockFree == AnalysisStatus.Violated || a.UncontrollableCycleFree == AnalysisStatus.Violated
        || a.ModularConflictFree == AnalysisStatus.Violated;
}

static void PrintSummary(GenerationReport report)
{
    var a = report.Analysis;
    var m = report.Memory;
    Console.WriteLine($"Model: {(report.IsValid ? "valid" : "invalid")}. Plants: {report.PlantCount}, supervisors: {report.SupervisorCount}, " +
        $"events: {report.EventCount} ({report.ControllableEventCount} controllable, {report.UncontrollableEventCount} uncontrollable)");
    Console.WriteLine($"Analysis: {a.ExploredJointStates} joint states{(a.StateBoundReached ? " (limit reached)" : "")}");
    Console.WriteLine($"  Controllability: {a.Controllability}, nonblocking: {a.Nonblocking}, deadlock free: {a.DeadlockFree}");
    Console.WriteLine($"  Uncontrollable cycle free: {a.UncontrollableCycleFree}, modular conflict free: {a.ModularConflictFree}");
    if (report.SupervisorReductions.Count > 0)
    {
        Console.WriteLine("Supervisor reduction:");
        foreach (var entry in report.SupervisorReductions)
            Console.WriteLine($"  {entry.SupervisorName} ({(entry.Applied ? "applied" : "kept original")}): " +
                $"{entry.OriginalStates} -> {entry.ReducedStates} states, " +
                $"{entry.OriginalTransitions} -> {entry.ReducedTransitions} transitions, {entry.FlashBytesSaved} Flash bytes saved");
    }
    Console.WriteLine($"Memory ({m.BoardName}, estimated bytes / budget):");
    Console.WriteLine($"  Flash: {m.EstimatedFlashBytes}/{m.FlashBudgetBytes} ({m.FlashBytesSaved} saved), near-PROGMEM: {m.NearProgmemBytes}/{m.NearProgmemBudgetBytes}");
    Console.WriteLine($"  RAM: {m.EstimatedRamBytes}/{m.RamBudgetBytes}, peak stack: {m.EstimatedPeakStackBytes}/{m.StackBudgetBytes}");
    foreach (var machine in m.Automata)
        Console.WriteLine($"  {machine.Id} ({machine.Name}): {machine.SelectedCompression}, {machine.TotalFlashBytes} Flash bytes");
    foreach (var diagnostic in report.Diagnostics)
    {
        Console.WriteLine($"{diagnostic.Severity} {diagnostic.Code}: {diagnostic.Message}");
        if (diagnostic.CounterexampleTrace.Count > 0)
            Console.WriteLine($"  Trace: {string.Join(" -> ", diagnostic.CounterexampleTrace)}");
    }
}
