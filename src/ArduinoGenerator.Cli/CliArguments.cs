using System.Text.Json;
using System.Text.Json.Serialization;
using PFC_Final;

internal sealed class CliArguments
{
    public const string Help = """
        ArduinoGenerator.Cli analyze  <inputs> [options]
        ArduinoGenerator.Cli generate <inputs> [options] [generation options]

        Inputs (choose one):
          --plant <file.json> [--supervisor <file.json>]   Repeat either for more UltraDES files
          --manifest <file.json>                           Paths relative to the manifest

        Options:
          --target <board>          auto (default), uno, mega, avr, esp8266, esp32, esp32s2,
                                    esp32s3, esp32c3, esp32c6, esp32h2, generic
          --compression <mode>      auto (default), none, dedup, csr
          --reduce <mode>           Supervisor reduction: none (default), ultrades, auto
          --report <format>         text (default) or json
          --strict                  Fail on warnings or violations as well as errors
          --max-analysis-states <n> Joint state limit (default 50000; 0 skips behavioral checks)
          --no-parallel             Build automaton tables sequentially
          -h, --help                Show this help

        Generation options:
          --dry-run                 Analyze only; write no files
          --out <dir>               Output folder (default GeneratedSketch)
          --sketch-name <name>      Sketch filename (defaults to the folder name)
          --overwrite-user-files    Replace existing UserHooks files and platformio.ini
          --no-label-comments       Omit state and automaton label comments
        """;

    public List<string> Plants { get; } = [];
    public List<string> Supervisors { get; } = [];
    public GeneratorOptions Options { get; } = new();
    public bool Generate { get; private set; }
    public bool Json { get; private set; }
    public bool Strict { get; private set; }

    public static CliArguments Parse(string[] args)
    {
        if (args.Length == 0 || args[0] is not ("analyze" or "generate"))
            throw new ArgumentException("Expected command 'analyze' or 'generate'.");

        bool generate = args[0] == "generate";
        var cli = new CliArguments { Generate = generate };
        var options = cli.Options;
        string? manifest = null, target = null, compression = null, reduce = null, output = null, sketch = null;
        for (int i = 1; i < args.Length; i++)
        {
            string flag = args[i];
            string Value()
            {
                if (++i >= args.Length || args[i].StartsWith("--") || string.IsNullOrWhiteSpace(args[i]))
                    throw new ArgumentException($"Expected a value after {flag}.");
                return args[i];
            }

            switch (flag)
            {
                case "--plant": cli.Plants.Add(Value()); break;
                case "--supervisor": cli.Supervisors.Add(Value()); break;
                case "--manifest":
                    if (manifest != null) throw new ArgumentException("Specify only one --manifest.");
                    manifest = Value();
                    break;
                case "--target": target = Value(); break;
                case "--compression": compression = Value(); break;
                case "--reduce": reduce = Value(); break;
                case "--report":
                    cli.Json = Value() switch
                    {
                        "json" => true,
                        "text" => false,
                        _ => throw new ArgumentException("Expected --report text or json.")
                    };
                    break;
                case "--strict": cli.Strict = true; break;
                case "--max-analysis-states":
                    if (!int.TryParse(Value(), out int limit) || limit < 0)
                        throw new ArgumentException("Expected a non-negative integer for --max-analysis-states.");
                    options.MaxAnalysisStates = limit;
                    break;
                case "--no-parallel": options.EnableParallelLowering = false; break;
                case "--dry-run" when generate: cli.Generate = false; break;
                case "--out" when generate: output = Value(); break;
                case "--sketch-name" when generate: sketch = Value(); break;
                case "--overwrite-user-files" when generate: options.OverwriteUserFiles = true; break;
                case "--no-label-comments" when generate: options.EmitLabelComments = false; break;
                default: throw new ArgumentException($"Unknown option for {args[0]}: {flag}");
            }
        }

        if (manifest != null)
        {
            if (cli.Plants.Count != 0 || cli.Supervisors.Count != 0)
                throw new ArgumentException("Use --manifest or --plant/--supervisor, not both.");
            var model = JsonSerializer.Deserialize<Manifest>(File.ReadAllText(manifest), new JsonSerializerOptions
            {
                PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
                UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow
            });
            if (model?.Plants == null || model.Supervisors == null)
                throw new ArgumentException("Manifest must contain 'plants' and 'supervisors' arrays.");

            string directory = Path.GetDirectoryName(Path.GetFullPath(manifest))!;
            string Resolve(string path) => !string.IsNullOrWhiteSpace(path)
                ? Path.GetFullPath(path, directory)
                : throw new ArgumentException("Manifest paths cannot be empty.");
            cli.Plants.AddRange(model.Plants.Select(Resolve));
            cli.Supervisors.AddRange(model.Supervisors.Select(Resolve));
            target ??= model.Target;
            compression ??= model.Compression;
            reduce ??= model.Reduce;
            sketch ??= model.SketchName;
            if (model.Out != null) output ??= Resolve(model.Out);
        }

        if (cli.Plants.Count == 0) throw new ArgumentException("Provide at least one --plant or a manifest with plants.");
        options.OutputDirectory = output ?? options.OutputDirectory;
        options.SketchName = sketch;
        options.Target = target?.ToLowerInvariant() switch
        {
            null or "auto" => TargetBoard.Auto,
            "uno" => TargetBoard.ArduinoUno,
            "mega" => TargetBoard.ArduinoMega2560,
            "avr" => TargetBoard.ArduinoAvr,
            "esp8266" => TargetBoard.Esp8266,
            "esp32" => TargetBoard.Esp32,
            "esp32s2" => TargetBoard.Esp32S2,
            "esp32s3" => TargetBoard.Esp32S3,
            "esp32c3" => TargetBoard.Esp32C3,
            "esp32c6" => TargetBoard.Esp32C6,
            "esp32h2" => TargetBoard.Esp32H2,
            "generic" => TargetBoard.ArduinoGeneric,
            _ => throw new ArgumentException($"Unknown target: {target}.")
        };
        options.TableCompression = compression?.ToLowerInvariant() switch
        {
            null or "auto" => TableCompressionMode.Auto,
            "none" => TableCompressionMode.None,
            "dedup" => TableCompressionMode.DeduplicatedMasks,
            "csr" => TableCompressionMode.CsrDerived,
            _ => throw new ArgumentException($"Unknown compression: {compression}. Expected auto, none, dedup or csr.")
        };
        options.SupervisorReduction = reduce?.ToLowerInvariant() switch
        {
            null or "none" => SupervisorReductionMode.None,
            "ultrades" => SupervisorReductionMode.UltraDesReduce,
            "auto" => SupervisorReductionMode.Auto,
            _ => throw new ArgumentException($"Unknown reduction: {reduce}. Expected none, ultrades or auto.")
        };
        return cli;
    }

    private sealed record Manifest(string[] Plants, string[] Supervisors, string? Target,
        string? Out, string? Compression, string? Reduce, string? SketchName);
}
