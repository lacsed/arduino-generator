using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;
using UltraDES;

namespace PFC_Final
{
    // Shared, output-independent preparation for Analyze and Generate.
    internal sealed class LoweredModel
    {
        public readonly GeneratorOptions Options;
        public readonly bool LegacyDense;
        public readonly AbstractEvent[] Events;
        public readonly MachineTables[] PlantTables;
        public readonly MachineTables[] SupervisorTables;
        public readonly int[] Priorities;
        public readonly (uint TimeoutMs, int StateId, int PlantIndex)[] TimeoutRules;
        public readonly int MaskWidth;
        public readonly int MaxStates;
        public readonly int MaxTransitions;
        public int StateWidth => MaxStates <= byte.MaxValue ? 1 : 2;
        public int EventWidth => Events.Length <= byte.MaxValue ? 1 : 2;
        public GenerationReport Report { get; }

        private readonly Dictionary<AbstractEvent, int> eventIds = new();
        private readonly Exception capacityError;

        public LoweredModel(List<DeterministicFiniteAutomaton> plants,
            List<DeterministicFiniteAutomaton> supervisors, GeneratorOptions options, bool legacyDense)
        {
            if (plants == null) throw new ArgumentNullException("plantList");
            if (supervisors == null) throw new ArgumentNullException("supervisorList");
            if (options.EventQueueCapacity is 0 or ushort.MaxValue)
                throw new ArgumentOutOfRangeException(nameof(options.EventQueueCapacity), "Queue capacity must be between 1 and 65534.");
            if (options.Esp32TaskCore > 1) throw new ArgumentOutOfRangeException(nameof(options.Esp32TaskCore));
            if (options.MaxAnalysisStates < 0) throw new ArgumentOutOfRangeException(nameof(options.MaxAnalysisStates));
            if (!Enum.IsDefined(options.Target) || !Enum.IsDefined(options.TableCompression) ||
                !Enum.IsDefined(options.DefaultTriggerMode) || !Enum.IsDefined(options.ControllablePriorityPolicy) ||
                !Enum.IsDefined(options.DefaultBootPolicy) || !Enum.IsDefined(options.ControllableRequestPolicy) ||
                !Enum.IsDefined(options.SupervisorReduction))
                throw new ArgumentException("Invalid board, compression, reduction, trigger mode or policy.", nameof(options));

            Options = options;
            LegacyDense = legacyDense;
            var machines = new MachineTables[plants.Count + supervisors.Count];
            for (int i = 0; i < machines.Length; i++)
            {
                int j = i - plants.Count;
                machines[i] = j < 0 ? new MachineTables(plants[i], $"plant_{i}")
                                    : new MachineTables(supervisors[j], $"supervisor_{j}");
            }
            MaxStates = machines.Select(m => m.StateCount).DefaultIfEmpty(1).Max();
            var labels = new Dictionary<string, int>(StringComparer.Ordinal);
            Events = CollectEvents(machines, plants.Count, labels);
            MaskWidth = Math.Max(1, (Events.Length + 7) / 8);
            Priorities = ResolvePriorities(labels);
            BuildTables(machines);
            PlantTables = machines[..plants.Count];
            TimeoutRules = ResolveTimeoutRules(options.StateTimeoutRules);

            int inputs = Events.Count(e => !e.IsControllable);
            Report = new GenerationReport
            {
                PlantCount = plants.Count, SupervisorCount = supervisors.Count,
                EventCount = Events.Length, ControllableEventCount = Events.Length - inputs,
                UncontrollableEventCount = inputs, Memory = MemoryEstimator.Budget(options.Target)
            };
            long[] originalBytes = Array.Empty<long>();
            if (options.SupervisorReduction != SupervisorReductionMode.None)
            {
                int originalWidth = StateWidth;
                originalBytes = SupervisorReducer.Reduce(this, machines, eventIds);
                MaxStates = machines.Select(m => m.StateCount).DefaultIfEmpty(1).Max();
                if (originalWidth != StateWidth && !LegacyDense && options.TableCompression == TableCompressionMode.Auto)
                    foreach (var machine in machines)
                        machine.SelectCompression(options.TableCompression, MaskWidth, StateWidth);
            }
            SupervisorTables = machines[plants.Count..];
            MaxTransitions = machines.Select(m => m.Events.Count).DefaultIfEmpty().Max();
            MemoryEstimator.Estimate(this, machines);
            // The final supervisor may also have narrowed the shared state IDs and CSR offsets.
            for (int i = 0; i < originalBytes.Length; i++)
            {
                var entry = Report.SupervisorReductions[i];
                if (entry.Applied)
                    entry.FlashBytesSaved = originalBytes[i] - Report.Memory.Automata[plants.Count + i].TotalFlashBytes;
            }
            capacityError = MemoryEstimator.CheckCapacity(this);
            ModelAnalyzer.Analyze(Report, machines, Events, options.MaxAnalysisStates);
            Report.IsValid = !Report.Diagnostics.Any(d => d.Severity == DiagnosticSeverity.Error);
        }

        public void CheckCapacity()
        {
            if (capacityError != null) throw capacityError;
        }

        private AbstractEvent[] CollectEvents(MachineTables[] machines, int plantCount,
            Dictionary<string, int> labels)
        {
            var catalog = new List<AbstractEvent>();
            // Plants are first, so a new ID in the supervisor group is necessarily supervisor-only.
            for (int i = 0; i < machines.Length; i++)
            {
                foreach (var ev in machines[i].Machine.Events)
                {
                    string label = ev.ToString();
                    if (labels.TryGetValue(label, out int existing) && catalog[existing].IsControllable != ev.IsControllable)
                        throw new InvalidOperationException($"Event '{label}' has conflicting controllability: declared both controllable and uncontrollable.");
                    if (!eventIds.TryAdd(ev, catalog.Count)) continue;
                    if (i >= plantCount && !Options.AllowSupervisorOnlyEvents)
                        throw new InvalidOperationException($"Supervisor-only event '{label}' in {machines[i].Id} is absent from all plants. Set AllowSupervisorOnlyEvents to true to permit it.");
                    if (catalog.Count == ushort.MaxValue)
                        throw new ArgumentException("Too many events for ScEventId (maximum 65535).");
                    labels.TryAdd(label, catalog.Count);
                    catalog.Add(ev);
                }
            }
            return catalog.ToArray();
        }

        private int[] ResolvePriorities(Dictionary<string, int> labels)
        {
            if (Options.ControllablePriorityPolicy != PriorityPolicy.DeterministicPriority) return Array.Empty<int>();
            var priorities = new List<int>();
            foreach (string label in (Options.ControllablePriorityOrder ?? new List<string>()).Distinct(StringComparer.Ordinal))
            {
                if (label == null || !labels.TryGetValue(label, out int id) || !Events[id].IsControllable)
                    throw new ArgumentException("Unknown controllable event in priority order: " + label);
                priorities.Add(id);
            }
            return priorities.ToArray();
        }

        private (uint, int, int)[] ResolveTimeoutRules(List<StateTimeoutRule> rules)
        {
            if (rules == null || rules.Count == 0) return Array.Empty<(uint, int, int)>();
            if (rules.Count > ushort.MaxValue) throw new ArgumentException("Too many state timeout rules (maximum 65535).");

            static int Resolve(IEnumerable<string> names, string name, string kind)
            {
                int match = -1, index = 0;
                foreach (string label in names)
                {
                    if (name != null && label == name)
                    {
                        if (match >= 0) throw new ArgumentException($"Ambiguous timeout {kind} '{name}'.");
                        match = index;
                    }
                    index++;
                }
                return match >= 0 ? match : throw new ArgumentException($"Unknown timeout {kind} '{name}'.");
            }

            return rules.Select(rule =>
            {
                if (rule == null) throw new ArgumentException("Missing state timeout rule.");
                int plant = rule.PlantName == null ? rule.PlantIndex
                    : Resolve(PlantTables.Select(p => p.Machine.Name), rule.PlantName, "plant");
                if (plant < 0 || plant >= PlantTables.Length || plant > byte.MaxValue)
                    throw new ArgumentException($"Invalid timeout plant index {plant}.");
                int state = Resolve(PlantTables[plant].States.Select(s => s.ToString()), rule.StateName, "state");
                return (rule.TimeoutMs, state, plant);
            }).ToArray();
        }

        private void BuildTables(MachineTables[] machines)
        {
            // Catalog and slot order are fixed before any worker starts. Report
            // structural errors in input order, without wrapping in AggregateException.
            var mode = LegacyDense ? TableCompressionMode.None : Options.TableCompression;
            void Build(int i) => machines[i].Build(eventIds, mode, MaskWidth, StateWidth);
            if (!Options.EnableParallelLowering || machines.Length < 2)
            {
                for (int i = 0; i < machines.Length; i++) Build(i);
                return;
            }

            var errors = new Exception[machines.Length];
            Parallel.For(0, machines.Length, i =>
            {
                try { Build(i); }
                catch (Exception error) when (error is ArgumentException or InvalidOperationException or KeyNotFoundException)
                {
                    errors[i] = error;
                }
            });
            foreach (var error in errors)
                if (error != null) throw error;
        }
    }
}
