using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public class AnalysisReportTests : GeneratorTest
{
    private GenerationReport AnalyzeCycle()
    {
        var start = new Event("start", Controllability.Controllable);
        var run = new Event("run", Controllability.Controllable);
        var done = new Event("done", Controllability.Uncontrollable);
        var idle = new State("idle", Marking.Marked);
        var ready = new State("ready", Marking.Unmarked);
        var busy = new State("busy", Marking.Unmarked);
        var plant = new Dfa(new[]
        {
            new Transition(idle, start, ready),
            new Transition(ready, run, busy),
            new Transition(busy, done, idle)
        }, idle, "Machine");

        Dfa Monitor(Event command) => new(new[]
        {
            new Transition(idle, command, busy),
            new Transition(busy, done, idle)
        }, idle, $"Monitor {command}");

        return INOGenerator.Analyze([plant], [Monitor(start), Monitor(run)], Options);
    }

    [Fact]
    public void CompletedCycleVerifiesAllChecksIncludingModularConflictFreedom()
    {
        var report = AnalyzeCycle();

        Assert.True(report.IsValid);
        Assert.DoesNotContain(report.Diagnostics, d => d.Severity == DiagnosticSeverity.Error);
        Assert.Equal(1, report.PlantCount);
        Assert.Equal(2, report.SupervisorCount);
        Assert.Equal(3, report.EventCount);
        Assert.Equal(2, report.ControllableEventCount);
        Assert.Equal(1, report.UncontrollableEventCount);
        var analysis = report.Analysis;
        Assert.Equal(3, analysis.ExploredJointStates);
        Assert.False(analysis.StateBoundReached);
        Assert.Equal(AnalysisStatus.Verified, analysis.Controllability);
        Assert.Equal(AnalysisStatus.Verified, analysis.Nonblocking);
        Assert.Equal(AnalysisStatus.Verified, analysis.DeadlockFree);
        Assert.Equal(AnalysisStatus.Verified, analysis.UncontrollableCycleFree);
        Assert.Equal(AnalysisStatus.Verified, analysis.ModularConflictFree);
    }

    [Fact]
    public void ParticipatingSupervisorCannotVetoAReachablePhysicalInput()
    {
        var start = new Event("start", Controllability.Controllable);
        var u = new Event("u", Controllability.Uncontrollable);
        var idle = new State("idle", Marking.Marked);
        var busy = new State("busy", Marking.Unmarked);
        var plant = new Dfa(new[]
        {
            new Transition(idle, start, busy),
            new Transition(busy, u, idle)
        }, idle, "Plant");
        // The supervisor participates in u but only accepts it before start.
        var supervisor = new Dfa(new[]
        {
            new Transition(idle, u, idle),
            new Transition(idle, start, busy)
        }, idle, "Interlock");

        var report = INOGenerator.Analyze([plant], [supervisor], Options);

        Assert.False(report.IsValid);
        Assert.Equal(AnalysisStatus.Violated, report.Analysis.Controllability);
        var error = Assert.Single(report.Diagnostics, d => d.Code == "TCS001");
        Assert.Equal(DiagnosticSeverity.Error, error.Severity);
        Assert.Equal(new[] { "start", "u" }, error.CounterexampleTrace);
    }

    [Theory]
    [InlineData(true, false)]
    [InlineData(false, true)]
    [InlineData(true, true)]
    public void DeadlockAndBlockingAreIndependentAndReportThePathToTheTrap(bool deadlock, bool blocking)
    {
        var idle = new State("idle", Marking.Marked);
        var trap = new State("trap", blocking ? Marking.Unmarked : Marking.Marked);
        var enter = new Event("enter", Controllability.Controllable);
        var transitions = new List<Transition> { new(idle, enter, trap) };
        if (!deadlock) transitions.Add(new Transition(trap, enter, trap));
        var plant = new Dfa(transitions, idle, "Trap");

        var report = INOGenerator.Analyze([plant], [], Options);

        Check(deadlock, report.Analysis.DeadlockFree, "TCS002");
        Check(blocking, report.Analysis.Nonblocking, "TCS003");

        void Check(bool violated, AnalysisStatus status, string code)
        {
            Assert.Equal(violated ? AnalysisStatus.Violated : AnalysisStatus.Verified, status);
            if (violated)
            {
                var diagnostic = Assert.Single(report.Diagnostics, d => d.Code == code);
                Assert.Equal(new[] { "enter" }, diagnostic.CounterexampleTrace);
            }
            else Assert.DoesNotContain(report.Diagnostics, d => d.Code == code);
        }
    }

    [Fact]
    public void UncontrollableCycleTraceIncludesAccessPathAndClosingEdge()
    {
        var idle = new State("idle", Marking.Marked);
        var low = new State("low", Marking.Marked);
        var high = new State("high", Marking.Unmarked);
        var plant = new Dfa(new[]
        {
            new Transition(idle, new Event("arm", Controllability.Controllable), low),
            new Transition(low, new Event("rise", Controllability.Uncontrollable), high),
            new Transition(high, new Event("fall", Controllability.Uncontrollable), low)
        }, idle, "Oscillator");

        var report = INOGenerator.Analyze([plant], [], Options);

        Assert.Equal(AnalysisStatus.Violated, report.Analysis.UncontrollableCycleFree);
        var cycle = Assert.Single(report.Diagnostics, d => d.Code == "TCS004");
        Assert.Equal(new[] { "arm", "rise", "fall" }, cycle.CounterexampleTrace);
    }

    [Fact]
    public void TruncatedCycleCannotCertifyAnyCheckOrInferBlocking()
    {
        Options.MaxAnalysisStates = 2;
        var report = AnalyzeCycle();

        var analysis = report.Analysis;
        Assert.True(analysis.StateBoundReached);
        Assert.Equal(2, analysis.ExploredJointStates);
        Assert.Equal(AnalysisStatus.Inconclusive, analysis.Controllability);
        Assert.Equal(AnalysisStatus.Inconclusive, analysis.Nonblocking);
        Assert.Equal(AnalysisStatus.Inconclusive, analysis.DeadlockFree);
        Assert.Equal(AnalysisStatus.Inconclusive, analysis.UncontrollableCycleFree);
        Assert.Equal(AnalysisStatus.Inconclusive, analysis.ModularConflictFree);
        Assert.DoesNotContain(report.Diagnostics, d => d.Code == "TCS003");
    }

    [Theory]
    [InlineData(TargetBoard.ArduinoUno, 32768, 2048, 32768)]
    [InlineData(TargetBoard.ArduinoMega2560, 262144, 8192, 65536)]
    [InlineData(TargetBoard.Esp8266, 1048576, 81920, 65536)]
    [InlineData(TargetBoard.Esp32, 1310720, 327680, 1310720)]
    public void MemoryOnlyDryRunExceedsOnlyUnoBudgets(TargetBoard target, long flash, long ram, long near)
    {
        // 384 events give 48-byte dense rows. The ring alone exceeds 32 KiB;
        // the command names also occupy AVR SRAM, between Uno and Mega capacities.
        var states = Enumerable.Range(0, 720).Select(i => new State($"s{i}", Marking.Marked)).ToArray();
        var next = new Event("next", Controllability.Controllable);
        var ring = new Dfa(states.Select((s, i) => new Transition(s, next, states[(i + 1) % states.Length])),
            states[0], "Ring");
        var commands = new Dfa(Enumerable.Range(0, 383).Select(i =>
            new Transition(states[0], new Event($"command_{i}", Controllability.Controllable), states[0])),
            states[0], "Commands");
        Options.Target = target;
        Options.MaxAnalysisStates = 0;
        Options.TableCompression = TableCompressionMode.None;
        Options.TemplatesDirectory = Path.Combine(Root, "MissingTemplates");

        var report = INOGenerator.Analyze([ring, commands], [], Options);

        Assert.Empty(Directory.EnumerateFileSystemEntries(Root));
        Assert.Equal(AnalysisStatus.Skipped, report.Analysis.Controllability);
        Assert.Equal(0, report.Analysis.ExploredJointStates);
        var memory = report.Memory;
        Assert.Equal(target, memory.Target);
        Assert.Equal(flash, memory.FlashBudgetBytes);
        Assert.Equal(ram, memory.RamBudgetBytes);
        Assert.Equal(near, memory.NearProgmemBudgetBytes);
        Assert.Equal(2, memory.Automata.Count);
        Assert.Equal(720 * 48, memory.Automata[0].SelectedMaskBytes);
        if (target == TargetBoard.ArduinoUno)
        {
            Assert.False(report.IsValid);
            Assert.True(memory.EstimatedFlashBytes > flash);
            Assert.True(memory.EstimatedRamBytes > ram);
            Assert.True(memory.NearProgmemBytes > near);
            foreach (string code in new[] { "MEM001", "MEM002", "MEM003" })
                Assert.Contains(report.Diagnostics, d => d.Code == code && d.Severity == DiagnosticSeverity.Error);
        }
        else
        {
            Assert.True(report.IsValid);
            Assert.InRange(memory.EstimatedFlashBytes, 1, flash);
            Assert.InRange(memory.EstimatedRamBytes, 1, ram);
            Assert.InRange(memory.NearProgmemBytes, 1, near);
            Assert.DoesNotContain(report.Diagnostics, d => d.Code.StartsWith("MEM"));
        }
    }
}
