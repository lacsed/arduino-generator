using System.Collections.Generic;

namespace PFC_Final
{
    public enum DiagnosticSeverity { Info, Warning, Error }
    public enum AnalysisStatus { Verified, Violated, Inconclusive, Skipped }

    public sealed class GenerationDiagnostic
    {
        public DiagnosticSeverity Severity { get; set; }
        public string Code { get; set; }
        public string Message { get; set; }
        public List<string> CounterexampleTrace { get; set; } = new();
    }

    public sealed class AutomatonMemoryReport
    {
        public string Id { get; set; }
        public string Name { get; set; }
        public bool IsSupervisor { get; set; }
        public int States { get; set; }
        public int Transitions { get; set; }
        public long DenseMaskBytes { get; set; }
        public long SelectedMaskBytes { get; set; }
        public long CsrBytes { get; set; }
        public long TotalFlashBytes { get; set; }
        public TableCompressionMode SelectedCompression { get; set; }
    }

    public sealed class MemoryBudgetReport
    {
        public TargetBoard Target { get; set; }
        public string BoardName { get; set; }
        public long EstimatedFlashBytes { get; set; }
        public long FlashBudgetBytes { get; set; }
        public long NearProgmemBytes { get; set; }
        public long NearProgmemBudgetBytes { get; set; }
        public long EstimatedRamBytes { get; set; }
        public long RamBudgetBytes { get; set; }
        public long EstimatedPeakStackBytes { get; set; }
        public long StackBudgetBytes { get; set; }
        public long DenseFlashBytes { get; set; }
        public long FlashBytesSaved { get; set; }
        public List<AutomatonMemoryReport> Automata { get; set; } = new();
    }

    public sealed class TcsAnalysisSummary
    {
        public AnalysisStatus Controllability { get; set; } = AnalysisStatus.Skipped;
        public AnalysisStatus Nonblocking { get; set; } = AnalysisStatus.Skipped;
        public AnalysisStatus DeadlockFree { get; set; } = AnalysisStatus.Skipped;
        public AnalysisStatus UncontrollableCycleFree { get; set; } = AnalysisStatus.Skipped;
        public AnalysisStatus ModularConflictFree { get; set; } = AnalysisStatus.Skipped;
        public int ExploredJointStates { get; set; }
        public bool StateBoundReached { get; set; }
    }

    public sealed class SupervisorReductionEntry
    {
        public string SupervisorName { get; set; }
        public int OriginalStates { get; set; }
        public int ReducedStates { get; set; }
        public int OriginalTransitions { get; set; }
        public int ReducedTransitions { get; set; }
        public long FlashBytesSaved { get; set; }
        public bool Applied { get; set; }
        public string Note { get; set; }
    }

    public sealed class GenerationReport
    {
        public bool IsValid { get; set; }
        public int EventCount { get; set; }
        public int ControllableEventCount { get; set; }
        public int UncontrollableEventCount { get; set; }
        public int PlantCount { get; set; }
        public int SupervisorCount { get; set; }
        public TcsAnalysisSummary Analysis { get; set; } = new();
        public MemoryBudgetReport Memory { get; set; } = new();
        public List<SupervisorReductionEntry> SupervisorReductions { get; set; } = new();
        public List<GenerationDiagnostic> Diagnostics { get; set; } = new();
    }

    public sealed class GenerationResult
    {
        public GenerationReport Report { get; set; }
        public string OutputDirectory { get; set; }
        /// <summary>Absolute paths of files published by this generation.</summary>
        public List<string> WrittenFiles { get; set; } = new();
    }
}
