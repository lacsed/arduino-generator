using System;
using System.Collections.Generic;
using System.IO;
using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

if (args.Length != 1) throw new ArgumentException("Usage: GeneratorTests <output-directory>");
string output = Path.GetFullPath(args[0]);

var start = new Event("início-1", Controllability.Controllable);
var shared = new Event("shared_ev", Controllability.Controllable);
var toggle = new Event("switch", Controllability.Controllable);
var sensor = new Event("sensor_b", Controllability.Uncontrollable);

var idle = new State("01_start", Marking.Marked);
var busy = new State("em ação!", Marking.Unmarked);
var waiting = new State("switch", Marking.Marked);
var ready = new State("pronto-b", Marking.Unmarked);
var plants = new List<Dfa>
{
    new Dfa(new[] {
        new Transition(idle, toggle, busy),
        new Transition(idle, start, busy),
        new Transition(idle, shared, idle),
        new Transition(busy, toggle, idle)
    }, idle, "PlantA"),
    new Dfa(new[] {
        new Transition(waiting, sensor, ready),
        new Transition(ready, shared, waiting)
    }, waiting, "PlantB")
};

// These supervisor-only events collide after sanitization. Neither belongs to a plant.
var localA = new Event("01_start", Controllability.Controllable);
var localB = new Event("01-start", Controllability.Controllable);
var open = new State("liberado", Marking.Marked);
var locked = new State("bloqueado", Marking.Unmarked);
var supervisors = new List<Dfa>
{
    new Dfa(new[] {
        new Transition(open, start, open),
        new Transition(open, shared, locked),
        new Transition(open, toggle, open),
        new Transition(locked, toggle, open),
        new Transition(open, localA, open)
    }, open, "Start interlock"),
    new Dfa(new[] {
        new Transition(open, toggle, open),
        new Transition(open, shared, open),
        new Transition(open, sensor, locked),
        new Transition(locked, shared, open),
        new Transition(open, localB, open)
    }, open, "Sensor interlock")
};

Check(INOGenerator.SanitizeIdentifier("início-1") == "inicio_1", "Accents and punctuation");
Check(INOGenerator.SanitizeIdentifier("switch") == "switch_", "C++ keyword");
Check(INOGenerator.SanitizeIdentifier("01_start") == "_01_start", "Leading digit");

// The legacy overload resolves GeneratedSketch relative to the working directory.
string legacy = Directory.CreateDirectory(Path.Combine(output, "legacy")).FullName;
string previous = Environment.CurrentDirectory;
try
{
    Environment.CurrentDirectory = legacy;
    INOGenerator.ConvertDEStoINO(plants, supervisors);
}
finally
{
    Environment.CurrentDirectory = previous;
}
string sketch = Path.Combine(legacy, "GeneratedSketch");
foreach (string file in new[] {
    "main.ino", "platformio.ini", "ScGeneratedConfig.h", "ScGeneratedModel.h", "ScGeneratedModel.cpp",
    "UserHooks.h", "UserHooks.cpp", "ScConfig.h", "EventBitset.h", "EventQueue.h", "EdgeDetector.h",
    "Automaton.h", "Automaton.cpp", "ScCore.h", "ScCore.cpp", "ScHal.h", "ScHalAvr.h", "ScHalEsp32.h",
    "ScEsp32Runner.h", "ScEsp32Runner.cpp", "ScTelemetry.h", "ScTransport.h"
})
    CheckFile(Path.Combine(sketch, file));
Console.WriteLine($"Legacy: {sketch}");

string avr = Path.Combine(output, "avr");
var avrOptions = new GeneratorOptions
{
    OutputDirectory = avr,
    Target = TargetBoard.ArduinoAvr,
    OverwriteUserFiles = false,
    GeneratePlatformIoIni = true
};
INOGenerator.ConvertDEStoINO(plants, supervisors, avrOptions);
string[] hooks = { "UserHooks.h", "UserHooks.cpp" };
const string sentinel = "// Preserve this user edit.\n";
foreach (string hook in hooks)
    File.AppendAllText(Path.Combine(avr, hook), sentinel);

INOGenerator.ConvertDEStoINO(plants, supervisors, avrOptions);
foreach (string hook in hooks)
{
    string path = Path.Combine(avr, hook);
    CheckFile(path + ".template");
    Check(File.ReadAllText(path) == File.ReadAllText(path + ".template") + sentinel,
        $"Expected preserved edits and a clean template for {hook}");
}
CheckFile(Path.Combine(avr, "platformio.ini"));
Console.WriteLine($"AVR: {avr}");

string esp32 = Path.Combine(output, "esp32");
INOGenerator.ConvertDEStoINO(plants, supervisors, new GeneratorOptions
{
    OutputDirectory = esp32,
    Target = TargetBoard.Esp32,
    EnableEsp32FreeRtos = true,
    EnableEsp32LightSleep = true,
    EnableSerialTelemetry = true,
    ControllablePriorityPolicy = PriorityPolicy.DeterministicPriority,
    ControllablePriorityOrder = new List<string> { "início-1" }
});
Console.WriteLine($"ESP32: {esp32}");

static void CheckFile(string path)
{
    Check(File.Exists(path) && new FileInfo(path).Length > 0, $"Missing or empty: {path}");
}

static void Check(bool condition, string message)
{
    if (!condition) throw new InvalidOperationException(message);
}
