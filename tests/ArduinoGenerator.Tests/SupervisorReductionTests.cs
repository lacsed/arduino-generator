using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public class SupervisorReductionTests : SketchTest
{
    [Theory]
    [InlineData(SupervisorReductionMode.UltraDesReduce)]
    [InlineData(SupervisorReductionMode.Auto)]
    public async Task TransferLineReducesOnlyAfterClosedLoopVerification(SupervisorReductionMode mode)
    {
        var (plants, supervisor) = TransferLine();
        var baseline = INOGenerator.Analyze(plants, [supervisor]);
        Options.SupervisorReduction = mode;
        var report = INOGenerator.Generate(plants, [supervisor], Options).Report;

        var entry = Assert.Single(report.SupervisorReductions);
        Assert.True(entry.Applied, entry.Note);
        Assert.StartsWith("ReduceSupervisor verified", entry.Note);
        Assert.Equal(6, entry.OriginalStates);
        Assert.Equal(2, entry.ReducedStates);
        var original = Assert.Single(baseline.Memory.Automata, m => m.IsSupervisor);
        var reduced = Assert.Single(report.Memory.Automata, m => m.IsSupervisor);
        Assert.Equal(entry.OriginalStates, original.States);
        Assert.Equal(entry.ReducedStates, reduced.States);
        Assert.True(entry.FlashBytesSaved >= 0);
        Assert.Equal(original.TotalFlashBytes - reduced.TotalFlashBytes, entry.FlashBytesSaved);
        Assert.True(report.IsValid);
        Assert.Equal(AnalysisStatus.Verified, report.Analysis.Controllability);
        Assert.Equal(6, report.Analysis.ExploredJointStates);
        await CheckTransferLine();
    }

    private Task CheckTransferLine() => RunSketch("host", "-std=c++17", "UserHooks.cpp",
        Path.Combine(AppContext.BaseDirectory, "test_transfer_line.cpp"));

    [Fact]
    public async Task NoneKeepsTheMonolithicSupervisor()
    {
        var (plants, supervisor) = TransferLine();
        Options.SupervisorReduction = SupervisorReductionMode.None;
        var report = INOGenerator.Generate(plants, [supervisor], Options).Report;

        Assert.Empty(report.SupervisorReductions);
        var machine = Assert.Single(report.Memory.Automata, m => m.IsSupervisor);
        Assert.Equal(supervisor.Name, machine.Name);
        Assert.Equal(6, machine.States);
        Assert.Equal(supervisor.Transitions.Count(), machine.Transitions);
        await CheckTransferLine();
    }

    [Theory]
    [InlineData(SupervisorReductionMode.UltraDesReduce)]
    [InlineData(SupervisorReductionMode.Auto)]
    public void MinimalSupervisorKeepsOriginalTablesAndReportsFallback(SupervisorReductionMode mode)
    {
        var idle = new State("idle", Marking.Marked);
        var tick = new Event("tick", Controllability.Controllable);
        var loop = new[] { new Transition(idle, tick, idle) };
        var plant = new Dfa(loop, idle, "Clock");
        var supervisor = new Dfa(loop, idle, "PassThrough");
        INOGenerator.Generate([plant], [supervisor], Options);
        var original = Read("ScGeneratedModel.cpp");

        Options.SupervisorReduction = mode;
        var report = INOGenerator.Generate([plant], [supervisor], Options).Report;
        var entry = Assert.Single(report.SupervisorReductions);
        Assert.False(entry.Applied, entry.Note);
        Assert.Equal(1, entry.OriginalStates);
        Assert.Equal(entry.OriginalStates, entry.ReducedStates);
        Assert.Equal(0, entry.FlashBytesSaved);
        Assert.Equal(original, Read("ScGeneratedModel.cpp"));
        Assert.Contains(report.Diagnostics, d => d.Code == "RED002" &&
            d.Severity is DiagnosticSeverity.Info or DiagnosticSeverity.Warning);
    }
}
