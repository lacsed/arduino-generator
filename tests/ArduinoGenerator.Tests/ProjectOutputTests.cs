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
            "ScHal.h", "ScHalAvr.h", "ScHalEsp32.h", "ScEsp32Runner.h", "ScEsp32Runner.cpp",
            "ScTelemetry.h", "ScTransport.h"
        })
        {
            var output = new FileInfo(Path.Combine(Root, "GeneratedSketch", file));
            Assert.True(output.Exists && output.Length > 0, $"Missing or empty: {output.FullName}");
        }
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
    public void DefaultsSupportArduinoIdeAndAllPlatformIoBoards()
    {
        Generate();

        Assert.Contains("void setup()", Read("Factory.ino"));
        var ini = Read("platformio.ini").ReplaceLineEndings("\n");
        Assert.Contains("[platformio]\nsrc_dir = .\n", ini);
        foreach (var board in new[] { "uno", "megaatmega2560", "esp32dev" })
        {
            Assert.Contains($"[env:{board}]\n", ini);
            Assert.Contains($"board = {board}\n", ini);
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
