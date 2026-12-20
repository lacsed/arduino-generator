using PFC_Final;

namespace ArduinoGenerator.Tests;

// CurrentDirectory is process-wide, even when each test has its own temp folder.
[CollectionDefinition("Working directory", DisableParallelization = true)]
public class WorkingDirectoryCollection { }

[Collection("Working directory")]
public class ProjectOutputTests : GeneratorTest
{
    private void InEmptyWorkingDirectory(Action generate)
    {
        var previous = Environment.CurrentDirectory;
        try
        {
            Environment.CurrentDirectory = Root;
            Assert.Empty(Directory.EnumerateFileSystemEntries("."));
            generate();
        }
        finally
        {
            Environment.CurrentDirectory = previous;
        }
    }

    [Fact]
    public void LegacyOverloadCreatesCompleteProjectRelativeToWorkingDirectory()
    {
        var (plants, supervisors) = Interlocks();
        InEmptyWorkingDirectory(() => INOGenerator.ConvertDEStoINO(plants, supervisors));

        foreach (var file in new[]
        {
            "GeneratedSketch.ino", "platformio.ini", "ScGeneratedConfig.h", "ScGeneratedModel.h",
            "ScGeneratedModel.cpp", "UserHooks.h", "UserHooks.cpp", "ScConfig.h", "EventBitset.h",
            "EventQueue.h", "EdgeDetector.h", "Automaton.h", "Automaton.cpp", "ScCore.h", "ScCore.cpp",
            "ScPlatform.h", "ScHal.h", "ScHalAvr.h", "ScHalEsp8266.h", "ScHalEsp32.h",
            "ScHalArduinoGeneric.h", "ScEsp32Runner.h", "ScEsp32Runner.cpp",
            "ScTelemetry.h", "ScTransport.h"
        })
        {
            var output = new FileInfo(Path.Combine(Root, "GeneratedSketch", file));
            Assert.True(output.Exists && output.Length > 0, $"Missing or empty: {output.FullName}");
        }
    }

    [Fact]
    public void OriginalBoardValuesRemainCompatible()
    {
        Assert.Equal(TargetBoard.Auto, (TargetBoard)0);
        Assert.Equal(TargetBoard.ArduinoAvr, (TargetBoard)1);
        Assert.Equal(TargetBoard.Esp32, (TargetBoard)2);
    }

    [Theory]
    [InlineData(TargetBoard.Auto, null)]
    [InlineData(TargetBoard.ArduinoAvr, "SC_TARGET_AVR")]
    [InlineData(TargetBoard.Esp8266, "SC_TARGET_ESP8266")]
    [InlineData(TargetBoard.Esp32, "SC_TARGET_ESP32")]
    [InlineData(TargetBoard.Esp32S2, "SC_TARGET_ESP32_S2")]
    [InlineData(TargetBoard.Esp32S3, "SC_TARGET_ESP32_S3")]
    [InlineData(TargetBoard.Esp32C3, "SC_TARGET_ESP32_C3")]
    [InlineData(TargetBoard.Esp32C6, "SC_TARGET_ESP32_C6")]
    [InlineData(TargetBoard.Esp32H2, "SC_TARGET_ESP32_H2")]
    [InlineData(TargetBoard.ArduinoGeneric, "SC_TARGET_ARDUINO_GENERIC")]
    public void TargetSelectsOnlyItsOwnBoardMacro(TargetBoard board, string? macro)
    {
        Options.Target = board;
        Generate();

        var targets = File.ReadLines(OutputPath("ScGeneratedConfig.h"))
            .Where(line => line.StartsWith("#define SC_TARGET_"));
        if (macro == null) Assert.Empty(targets);
        else Assert.Equal($"#define {macro} 1", Assert.Single(targets));
    }

    [Fact]
    public void BlankTemplateDirectoryLoadsEmbeddedResourcesInEmptyWorkingDirectory()
    {
        Options.TemplateDirectory = " ";
        InEmptyWorkingDirectory(Generate);

        var assembly = typeof(INOGenerator).Assembly;
        foreach (var file in new[] { "ScCore.cpp", "ScConfig.h", "platformio.ini.template" })
        {
            using var stream = assembly.GetManifestResourceStream("ArduinoGenerator.Templates." + file);
            Assert.NotNull(stream);
            using var reader = new StreamReader(stream);
            Assert.Equal(reader.ReadToEnd(), Read(file.Replace(".template", "")));
        }
        Assert.Contains("scModelInit();", Read("Factory.ino"));
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public void ExplicitTemplateDirectoryIsRequiredAndOverridesEmbeddedResources(bool useAlias)
    {
        // Seed a standalone runtime without reading any files from the repository.
        var templates = Path.Combine(Root, "Overrides");
        var output = Options.OutputDirectory;
        Options.OutputDirectory = templates;
        Generate();
        Options.OutputDirectory = output;
        File.WriteAllText(Path.Combine(templates, "mainDefault.ino"), "// custom sketch");
        File.WriteAllText(Path.Combine(templates, "ScConfig.h"), "// custom config");
        File.WriteAllText(Path.Combine(templates, "platformio.ini.template"), "; custom ini");

        void SetDirectory(string path)
        {
            if (useAlias) Options.TemplateDirectory = path;
            else Options.TemplatesDirectory = path;
            Assert.Equal(path, Options.TemplateDirectory);
            Assert.Equal(path, Options.TemplatesDirectory);
        }

        SetDirectory(Path.Combine(Root, "Missing"));
        Assert.Throws<DirectoryNotFoundException>(Generate);
        SetDirectory(templates);
        Generate();
        Assert.Equal("// custom sketch", Read("Factory.ino"));
        Assert.Equal("// custom config", Read("ScConfig.h"));
        Assert.Equal("; custom ini", Read("platformio.ini"));
    }

    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public void RegenerationRespectsOverwriteUserFiles(bool overwrite)
    {
        Generate();
        var originals = new[] { "UserHooks.h", "UserHooks.cpp", "platformio.ini" }
            .ToDictionary(file => file, Read);
        const string edit = "\n// user edit\n";
        foreach (var file in originals.Keys)
            File.AppendAllText(OutputPath(file), edit);

        Options.OverwriteUserFiles = overwrite;
        Generate();

        foreach (var (file, original) in originals)
        {
            Assert.Equal(overwrite ? original : original + edit, Read(file));
            if (!overwrite && file != "platformio.ini")
                Assert.Equal(original, Read(file + ".template"));
        }
    }

    [Fact]
    public void FailedPublishRestoresExistingSketchAndUserEdits()
    {
        Generate();
        File.AppendAllText(OutputPath("Factory.ino"), "\n// existing sketch\n");
        File.AppendAllText(OutputPath("UserHooks.cpp"), "\n// user edit\n");
        var originals = Directory.GetFiles(Options.OutputDirectory).ToDictionary(path => path, File.ReadAllBytes);

        // A directory blocks the new file even when running as root. Publication
        // has already moved the old .ino to its backup when this fails.
        Options.SketchName = "Blocked";
        Options.OverwriteUserFiles = true;
        Options.Target = TargetBoard.ArduinoAvr;
        var obstacle = Directory.CreateDirectory(OutputPath("Blocked.ino"));
        Assert.ThrowsAny<IOException>(Generate);

        Assert.Equal(originals.Keys.Order(), Directory.GetFiles(Options.OutputDirectory).Order());
        foreach (var (path, bytes) in originals)
            Assert.Equal(bytes, File.ReadAllBytes(path));
        Assert.Equal(obstacle.FullName, Assert.Single(Directory.GetDirectories(Options.OutputDirectory)));
    }

    [Fact]
    public void RegenerationWithNewSketchNameRemovesOldIno()
    {
        Generate();
        var original = Read("Factory.ino");
        Options.SketchName = "Renamed";
        Generate();

        Assert.Equal(OutputPath("Renamed.ino"), Assert.Single(Directory.GetFiles(Options.OutputDirectory, "*.ino")));
        Assert.Equal(original, Read("Renamed.ino"));
    }

    [Fact]
    public void DefaultsSupportArduinoIdeAndAllPlatformIoBoards()
    {
        Generate();

        Assert.Contains("void setup()", Read("Factory.ino"));
        var ini = Read("platformio.ini").ReplaceLineEndings("\n");
        Assert.Contains("[platformio]\nsrc_dir = .\n", ini);
        foreach (var board in new[]
        {
            "uno", "megaatmega2560", "esp8266", "esp32dev", "esp32-s2-saola-1", "esp32-s3-devkitc-1",
            "esp32-c3-devkitm-1", "esp32-c6-devkitc-1", "esp32-h2-devkitm-1"
        })
        {
            Assert.Contains($"[env:{board}]\n", ini);
            Assert.Contains($"board = {(board == "esp8266" ? "d1_mini" : board)}\n", ini);
        }
    }

    [Theory]
    [InlineData(" ", "Fabrica_1.ino")]
    [InlineData("Máquina-2.INO", "Maquina_2.ino")]
    [InlineData("Custom", "Custom.ino")]
    public void ArduinoOnlyOutputUsesSanitizedSketchNameOrFolder(string name, string expected)
    {
        Options.OutputDirectory = Path.Combine(Root, "Fábrica 1") + Path.DirectorySeparatorChar;
        Options.SketchName = name;
        Options.GeneratePlatformIoIni = false;
        Generate();

        var sketch = Assert.Single(Directory.GetFiles(Options.OutputDirectory, "*.ino"));
        Assert.Equal(expected, Path.GetFileName(sketch));
        Assert.False(File.Exists(OutputPath("platformio.ini")));
    }
}
