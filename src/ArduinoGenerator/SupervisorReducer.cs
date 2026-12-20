using System;
using System.Collections.Generic;
using System.Linq;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace PFC_Final
{
    internal static class SupervisorReducer
    {
        // UltraDES 2.2.3 uses maxIt inside recursive merge checks on worker threads.
        // A long cycle can overflow their stacks before a 50k-state analysis limit.
        private const int MaxMergeIterations = 256;
        private const int MaxCompositionStates = 50_000;

        // Work on the same CSR rows and global event IDs that the sketch will use.
        public static long[] Reduce(LoweredModel model, MachineTables[] machines, Dictionary<AbstractEvent, int> eventIds)
        {
            int offsetWidth = machines.Any(m => m.Events.Count > byte.MaxValue) ? 2 : 1;
            var originalBytes = new long[model.Report.SupervisorCount];
            for (int i = model.PlantTables.Length; i < machines.Length; i++)
            {
                var original = machines[i];
                long bytes = MemoryEstimator.TableBytes(original, model, offsetWidth).Total;
                originalBytes[i - model.PlantTables.Length] = bytes;
                var entry = new SupervisorReductionEntry
                {
                    SupervisorName = original.Machine.Name,
                    OriginalStates = original.StateCount, OriginalTransitions = original.Events.Count
                };
                var selected = Select(model, original, eventIds, offsetWidth, bytes, entry);
                machines[i] = selected;
                entry.Applied = selected != original;
                entry.ReducedStates = selected.StateCount;
                entry.ReducedTransitions = selected.Events.Count;
                model.Report.SupervisorReductions.Add(entry);
                model.Report.Diagnostics.Add(new GenerationDiagnostic
                {
                    Severity = DiagnosticSeverity.Info, Code = entry.Applied ? "RED001" : "RED002",
                    Message = $"{original.Id} ('{entry.SupervisorName}'): {entry.Note}"
                });
            }
            return originalBytes;
        }

        private static MachineTables Select(LoweredModel model, MachineTables original,
            Dictionary<AbstractEvent, int> eventIds, int offsetWidth, long originalBytes, SupervisorReductionEntry entry)
        {
            int bound = model.Options.MaxAnalysisStates;
            if (bound == 0)
            {
                entry.Note = "Kept original: equivalence checking disabled (MaxAnalysisStates = 0).";
                return original;
            }
            var alphabet = original.Alphabet.ToHashSet();
            var plants = model.PlantTables.Where(p => p.Alphabet.Any(alphabet.Contains)).ToArray();
            if (plants.Length == 0)
            {
                entry.Note = "Kept original: no plant shares an event.";
                return original;
            }

            var selected = original;
            var reasons = new List<string>();
            long selectedBytes = originalBytes;
            var mode = model.LegacyDense ? TableCompressionMode.None : model.Options.TableCompression;

            void TryCandidate(string method, Func<Dfa> create)
            {
                try
                {
                    var candidate = new MachineTables(create(), original.Id);
                    candidate.Build(eventIds, mode, model.MaskWidth, model.StateWidth);
                    long bytes = MemoryEstimator.TableBytes(candidate, model, offsetWidth).Total;
                    if (candidate.StateCount >= original.StateCount && bytes >= originalBytes)
                    {
                        reasons.Add($"{method} was not smaller");
                        return;
                    }
                    if (selected != original && (bytes > selectedBytes ||
                        (bytes == selectedBytes && candidate.StateCount >= selected.StateCount))) return;

                    string failure = Verify(plants, original, candidate, model.Events, bound);
                    if (failure != null)
                    {
                        reasons.Add($"{method}: {failure}");
                        return;
                    }
                    selected = candidate;
                    selectedBytes = bytes;
                    entry.Note = $"{method} verified: {original.StateCount} -> {candidate.StateCount} states.";
                }
                catch (Exception error)
                {
                    // UltraDES reduction is experimental. A failed candidate must never replace the input.
                    reasons.Add($"{method} failed: {error.Message}");
                }
            }

            TryCandidate("ReduceSupervisor", () =>
            {
                // Limit eager composition independently of the reachable-state proof below.
                long product = 1;
                foreach (var plant in plants)
                {
                    product *= plant.StateCount;
                    if (plants.Length > 1 && product > MaxCompositionStates)
                        throw new InvalidOperationException("plant composition too large");
                }
                var relevant = plants.Length == 1 ? plants[0].Machine.Clone()
                    : Dfa.ParallelComposition(plants.Select(p => p.Machine.Clone()), true);
                return Dfa.ReduceSupervisor(relevant, original.Machine.Clone(), Math.Min(bound, MaxMergeIterations));
            });
            TryCandidate("Minimal", () => original.Machine.Clone().Minimal);
            if (selected == original) entry.Note = "Kept original: " + string.Join("; ", reasons) + ".";
            return selected;
        }

        // Compare both controllers on the same physical trace. Use the individual plant
        // tables, not UltraDES's composition, so even the Minimal fallback is checked.
        private static string Verify(MachineTables[] plants, MachineTables original,
            MachineTables candidate, AbstractEvent[] events, int bound)
        {
            var participants = new List<int>[events.Length];
            for (int i = 0; i < plants.Length; i++)
                foreach (int ev in plants[i].Alphabet)
                    (participants[ev] ??= new List<int>()).Add(i);
            var before = original.Alphabet.ToHashSet();
            var after = candidate.Alphabet.ToHashSet();
            if (after.Any(ev => participants[ev] == null && !before.Contains(ev)))
                return "candidate introduced an event outside the checked plant";

            var initial = plants.Select(p => p.InitialState).Append(original.InitialState).Append(candidate.InitialState).ToArray();
            var known = new HashSet<int[]>(IntSequenceComparer.Instance) { initial };
            var queue = new Queue<int[]>();
            queue.Enqueue(initial);
            var next = new int[initial.Length];
            long workLeft = 100_000_000;
            while (queue.TryDequeue(out var current))
            {
                for (int i = 0; i < plants.Length; i++)
                {
                    var plant = plants[i];
                    int state = current[i];
                    for (int j = plant.Offsets[state]; j < plant.Offsets[state + 1]; j++)
                    {
                        int ev = plant.Events[j];
                        if (participants[ev][0] != i) continue;
                        workLeft -= current.Length + participants[ev].Count;
                        if (workLeft < 0) return "equivalence check reached its work limit";
                        current.CopyTo(next, 0);
                        bool enabled = true;
                        foreach (int index in participants[ev])
                        {
                            if (plants[index].TryAdvance(current[index], ev, out next[index])) continue;
                            enabled = false;
                            break;
                        }
                        if (!enabled) continue;

                        // Outside a component's alphabet an event is an implicit self-loop.
                        bool wasAllowed = !before.Contains(ev) || original.TryAdvance(current[^2], ev, out next[^2]);
                        bool allowed = !after.Contains(ev) || candidate.TryAdvance(current[^1], ev, out next[^1]);
                        if (!events[ev].IsControllable && (!allowed || !wasAllowed))
                            return $"missing uncontrollable transition for '{events[ev]}'";
                        if (wasAllowed != allowed) return $"different control decision for '{events[ev]}'";
                        if (!allowed || !known.Add(next)) continue;
                        if (known.Count > bound) return $"equivalence check reached MaxAnalysisStates ({bound})";
                        queue.Enqueue(next);
                        next = new int[current.Length];
                    }
                }
            }
            return null;
        }
    }
}
