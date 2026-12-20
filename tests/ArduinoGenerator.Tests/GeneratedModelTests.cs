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
        Assert.Equal(sensor, Assert.Single(MaskBytes(source, "uncontrollableMaskBytes")));
        Assert.Equal((byte)(start | toggle | shared | localA | localB), Assert.Single(MaskBytes(source, "controllableMaskBytes")));
    }

    [Fact]
    public void CsrRowsUseGlobalEventOrderAndKeepMatchingTargetsAndEmptyRows()
    {
        var first = new Event("first", Controllability.Controllable);
        var second = new Event("second", Controllability.Controllable);
        var open = new State("open", Marking.Marked);
        var end = new State("end", Marking.Unmarked);
        var machine = new Dfa(new[]
        {
            new Transition(open, second, end),
            new Transition(open, first, open)
        }, open, "Reversed");
        INOGenerator.ConvertDEStoINO([SelfLoops(["first", "second"]), machine], [machine], Options);

        var source = Read("ScGeneratedModel.cpp");
        Assert.Contains("#define EVENT_FIRST 0", Read("ScGeneratedModel.h"));
        Assert.Contains("#define SC_MAX_TRANSITIONS 2U", Read("ScGeneratedConfig.h"));
        Assert.DoesNotContain("switch (state)", source);
        Assert.DoesNotContain("_transition(", source);
        foreach (var id in new[] { "plant_1", "supervisor_0" })
        {
            Assert.Contains($"static const ScTransitionOffset {id}_csrOffsets[3] SC_PROGMEM = {{ 0, 2, 2 }};", source);
            Assert.Contains($"static const ScEventId {id}_csrEvents[2] SC_PROGMEM = {{ 0, 1 }};", source);
            Assert.Contains($"static const ScStateId {id}_csrTargets[2] SC_PROGMEM = {{ 0, 1 }};", source);
            Assert.Contains($"nullptr, userOnEnter_{id}, userOnExit_{id}, userOnLoop_{id},", source);
            Assert.Contains($"{id}_csrOffsets, {id}_csrEvents, {id}_csrTargets", source);
        }
    }

    [Fact]
    public void EmptyAutomatonUsesDummyEntriesOutsideTheCsrRange()
    {
        INOGenerator.ConvertDEStoINO([SelfLoops([])], [], Options);

        var source = Read("ScGeneratedModel.cpp");
        Assert.Contains("#define SC_MAX_TRANSITIONS 0U", Read("ScGeneratedConfig.h"));
        Assert.Contains("plant_0_csrOffsets[2] SC_PROGMEM = { 0, 0 };", source);
        Assert.Contains("plant_0_csrEvents[1] SC_PROGMEM = { 0 };", source);
        Assert.Contains("plant_0_csrTargets[1] SC_PROGMEM = { 0 };", source);
        Assert.Equal(new byte[] { 0 }, MaskBytes(source, "controllableMaskBytes"));
        Assert.Equal(new byte[] { 0 }, MaskBytes(source, "uncontrollableMaskBytes"));
    }

    [Theory]
    [InlineData(1)]
    [InlineData(7)]
    [InlineData(8)]
    [InlineData(9)]
    [InlineData(16)]
    [InlineData(17)]
    [InlineData(32)]
    [InlineData(33)]
    [InlineData(255)]
    [InlineData(256)]
    public void EventCountDeterminesMaskWidthAndUnusedBits(int count)
    {
        var machine = SelfLoops(Enumerable.Range(0, count).Select(i => $"event_{i}"));
        INOGenerator.ConvertDEStoINO([machine], [machine], Options);

        Assert.Contains($"#define SC_NUM_EVENTS {count}U", File.ReadLines(OutputPath("ScGeneratedConfig.h")));
        Assert.Contains($"#define SC_MAX_TRANSITIONS {count}U", File.ReadLines(OutputPath("ScGeneratedConfig.h")));
        var source = Read("ScGeneratedModel.cpp");
        var expected = Enumerable.Repeat(byte.MaxValue, (count + 7) / 8).ToArray();
        if (count % 8 != 0) expected[^1] = (byte)((1 << (count % 8)) - 1);
        Assert.Equal(expected, MaskBytes(source, "controllableMaskBytes"));
        Assert.Equal(new byte[expected.Length], MaskBytes(source, "uncontrollableMaskBytes"));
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
