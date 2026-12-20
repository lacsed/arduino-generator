using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public class SafetyAndDynamicPolicyTests : SketchTest
{
    private static Dfa Robot()
    {
        var idle = new State("Idle", Marking.Marked);
        var moving = new State("Moving", Marking.Unmarked);
        var drive = new Event("drive", Controllability.Controllable);
        var turn = new Event("turn", Controllability.Controllable);
        var sensor = new Event("sensor", Controllability.Uncontrollable);
        return new Dfa(new[]
        {
            new Transition(idle, drive, moving),
            new Transition(idle, turn, idle),
            new Transition(idle, sensor, moving),
            new Transition(moving, sensor, idle)
        }, idle, "Robot");
    }

    public static TheoryData<TargetBoard, string, BootPolicy> SketchCases
    {
        get
        {
            var cases = new TheoryData<TargetBoard, string, BootPolicy>();
            foreach (var target in new[] { TargetBoard.Auto, TargetBoard.ArduinoAvr })
            foreach (var standard in new[] { "-std=c++11", "-std=c++17" })
            foreach (var boot in new[] { BootPolicy.FaultIfActive, BootPolicy.EmitIfActive })
                cases.Add(target, standard, boot);
            return cases;
        }
    }

    [Theory]
    [MemberData(nameof(SketchCases))]
    public async Task GeneratedRobotExecutesBootAndControlPolicies(TargetBoard target, string standard, BootPolicy boot)
    {
        Options.Target = target;
        Options.DefaultBootPolicy = boot;
        Options.ControllablePriorityPolicy = PriorityPolicy.DynamicPolicy;
        Options.ControllableRequestPolicy = ControllableRequestPolicy.SingleCycle;
        // Exercise both a 32-bit flash read and the no-timeout configuration on each platform.
        if (boot == BootPolicy.FaultIfActive)
            Options.StateTimeoutRules.Add(new StateTimeoutRule { PlantName = "Robot", StateName = "Moving", TimeoutMs = 70_000 });
        INOGenerator.Generate([Robot()], [], Options);

        var source = Read("ScGeneratedModel.cpp");
        Assert.Contains("ScEventId scUserChooseControllable(", Read("UserHooks.h"));
        Assert.Contains("ScEventId scUserChooseControllable(", Read("UserHooks.cpp"));
        Assert.Contains("scUserChooseControllable", source);
        if (boot == BootPolicy.FaultIfActive)
            Assert.Contains("ScStateTimeoutRule stateTimeoutRules[] SC_PROGMEM", source);
        else
            Assert.DoesNotContain("ScStateTimeoutRule", source);

        // The harness supplies the user's implementations of the generated UserHooks.h API.
        await RunSketch(target == TargetBoard.ArduinoAvr ? "avr" : "host", standard,
            target == TargetBoard.ArduinoAvr ? "-DEXPECT_PLATFORM=SC_PLATFORM_AVR" : "-DEXPECT_PLATFORM=SC_PLATFORM_HOST",
            boot == BootPolicy.FaultIfActive ? "-DTEST_BOOT_FAULT=1" : "-DTEST_BOOT_FAULT=0",
            $"-DEXPECT_TIMEOUT_MS={Options.StateTimeoutRules.SingleOrDefault()?.TimeoutMs ?? 0}UL",
            Path.Combine(AppContext.BaseDirectory, "test_safety.cpp"));
    }

    [Theory]
    [InlineData("UnknownRobot", "Moving", "plant 'UnknownRobot'")]
    [InlineData("Robot", "UnknownState", "state 'UnknownState'")]
    public void UnknownTimeoutTargetFailsBeforePublication(string plant, string state, string expected)
    {
        Options.StateTimeoutRules.Add(new StateTimeoutRule { PlantName = plant, StateName = state, TimeoutMs = 100 });
        var error = Assert.Throws<ArgumentException>(() => INOGenerator.Generate([Robot()], [], Options));
        Assert.Contains(expected, error.Message);
        Assert.False(Directory.Exists(Options.OutputDirectory));
    }
}
