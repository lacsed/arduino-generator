using System.Text.RegularExpressions;
using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public class GeneratedModelTests : GeneratorTest
{
    private static Dfa SelfLoops(IEnumerable<string> names)
    {
        var state = new State("idle", Marking.Marked);
        var transitions = names.Select(name =>
            new Transition(state, new Event(name, Controllability.Controllable), state));
        return new Dfa(transitions, state, "Loops");
    }

    private static byte[] MaskBytes(string source, string name)
    {
        var initializer = Regex.Match(source, $@"\b{name}\[[^\]]+\] SC_PROGMEM = \{{([^}}]*)\}}");
        Assert.True(initializer.Success, $"Missing mask: {name}");
        var data = Regex.Replace(initializer.Groups[1].Value, @"//[^\n]*", "");
        return data.Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
            .Select(value => Convert.ToByte(value, 16)).ToArray();
    }

    [Fact]
    public void SharedAndLocalEventsHaveDistinctPlantAndSupervisorMasks()
    {
        Generate();
        var source = Read("ScGeneratedModel.cpp");
        var header = Read("ScGeneratedModel.h");
        Assert.Contains("#define SC_NUM_EVENTS 6U", Read("ScGeneratedConfig.h"));
        Assert.Contains("ScEngine scEngine(plants, 2,", source);
        Assert.Contains("supervisors, 2, controllableMask, uncontrollableMask", source);

        // Resolve the bits from the public IDs, independent of UltraDES event ordering.
        var ids = Regex.Matches(header, @"#define EVENT_(\w+) (\d+)")
            .ToDictionary(m => m.Groups[1].Value, m => int.Parse(m.Groups[2].Value));
        Assert.Equal(Enumerable.Range(0, 6), ids.Values.Order());
        byte Bit(string name) => (byte)(1 << ids[name]);
        var start = Bit("INICIO_1");
        var toggle = Bit("SWITCH");
        var shared = Bit("SHARED_EV");
        var sensor = Bit("SENSOR_B");
        var localA = Bit("01_START");
        var localB = Bit("01_START_2");

        void CheckMasks(string machine, int alphabet, int initial, int second)
        {
            Assert.Equal((byte)alphabet, Assert.Single(MaskBytes(source, machine + "_alphabetMask")));
            Assert.Equal(new[] { (byte)initial, (byte)second }, MaskBytes(source, machine + "_enabledByState"));
        }

        CheckMasks("plant_0", start | toggle | shared, start | toggle | shared, toggle);
        CheckMasks("plant_1", sensor | shared, sensor, shared);
        CheckMasks("supervisor_0", start | shared | toggle | localA, start | shared | toggle | localA, toggle);
        CheckMasks("supervisor_1", toggle | shared | sensor | localB, toggle | shared | sensor | localB, shared);
    }

    [Theory]
    [InlineData(1)]
    [InlineData(7)]
    [InlineData(8)]
    [InlineData(9)]
    [InlineData(16)]
    [InlineData(17)]
    [InlineData(32)]
    public void EventCountDeterminesMaskWidthAndUnusedBits(int count)
    {
        var machine = SelfLoops(Enumerable.Range(0, count).Select(i => $"event_{i}"));
        INOGenerator.ConvertDEStoINO([machine], [machine], Options);

        Assert.Contains($"#define SC_NUM_EVENTS {count}U", File.ReadLines(OutputPath("ScGeneratedConfig.h")));
        var source = Read("ScGeneratedModel.cpp");
        var expected = Enumerable.Repeat(byte.MaxValue, (count + 7) / 8).ToArray();
        if (count % 8 != 0) expected[^1] = (byte)((1 << (count % 8)) - 1);
        foreach (var machineId in new[] { "plant_0", "supervisor_0" })
        {
            Assert.Equal(expected, MaskBytes(source, machineId + "_alphabetMask"));
            Assert.Equal(expected, MaskBytes(source, machineId + "_enabledByState"));
        }
    }

    [Theory]
    [InlineData("início-1", "inicio_1")]
    [InlineData("01_start", "_01_start")]
    [InlineData("switch", "switch_")]
    [InlineData("a-1", "a_1")]
    [InlineData("a_1", "a_1")]
    public void SanitizesCppIdentifiers(string raw, string expected) =>
        Assert.Equal(expected, INOGenerator.SanitizeIdentifier(raw));

    [Fact]
    public void CollidingEventsGetUniqueIdsAndKeepOriginalLabels()
    {
        var plant = SelfLoops(["a-1", "a_1"]);
        INOGenerator.ConvertDEStoINO([plant], [], Options);

        var header = Read("ScGeneratedModel.h");
        var source = Read("ScGeneratedModel.cpp");
        Assert.Contains("#define EVENT_A_1 0", header);
        Assert.Contains("#define EVENT_A_1_2 1", header);
        Assert.Contains("case EVENT_A_1: return \"a-1\";", source);
        Assert.Contains("case EVENT_A_1_2: return \"a_1\";", source);
    }
}
