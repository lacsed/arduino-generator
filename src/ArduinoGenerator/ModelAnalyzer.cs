using System;
using System.Collections.Generic;
using System.Linq;
using UltraDES;

namespace PFC_Final
{
    internal sealed class ModelAnalyzer
    {
        private sealed class Node
        {
            public int[] States;
            public int Parent;
            public int IncomingEvent;
            public readonly List<int> Predecessors = new();
            public readonly List<(int Target, int Event)> Uncontrollable = new();
        }

        private readonly GenerationReport report;
        private readonly MachineTables[] machines;
        private readonly AbstractEvent[] events;
        private readonly List<int>[] participants;
        private readonly List<Node> nodes = new();
        private int deadlock = -1;
        private int veto = -1;
        private int vetoEvent;
        private int vetoSupervisor;

        private ModelAnalyzer(GenerationReport report, MachineTables[] machines, AbstractEvent[] events)
        {
            this.report = report;
            this.machines = machines;
            this.events = events;
            participants = new List<int>[events.Length];
            for (int i = 0; i < machines.Length; i++)
                foreach (int ev in machines[i].Alphabet)
                    (participants[ev] ??= new List<int>()).Add(i);
        }

        public static void Analyze(GenerationReport report, MachineTables[] machines, AbstractEvent[] events, int bound)
        {
            if (bound == 0) return; // Explicit memory-only dry run.
            var analyzer = new ModelAnalyzer(report, machines, events);
            analyzer.Explore(bound);
            analyzer.Summarize();
        }

        private void Explore(int bound)
        {
            var initial = machines.Select(m => m.InitialState).ToArray();
            var known = new Dictionary<int[], int>(IntSequenceComparer.Instance) { [initial] = 0 };
            nodes.Add(new Node { States = initial, Parent = -1 });
            var next = new int[machines.Length];
            // Even a small product can have billions of edges. Bound graph storage
            // and work as well as states, and never certify a truncated graph.
            int edgesLeft = 2_000_000;
            long workLeft = 100_000_000;
            for (int id = 0; id < nodes.Count; id++) // insertion order is the BFS queue
            {
                var current = nodes[id].States;
                bool enabled = false;
                for (int plant = 0; plant < report.PlantCount; plant++)
                {
                    var table = machines[plant];
                    int state = current[plant];
                    for (int j = table.Offsets[state]; j < table.Offsets[state + 1]; j++)
                    {
                        int ev = table.Events[j];
                        // Only the first participating plant proposes a shared event.
                        // Supervisor-only events therefore never enter the product.
                        if (participants[ev][0] != plant) continue;
                        workLeft -= machines.Length + participants[ev].Count;
                        if (workLeft < 0 || edgesLeft == 0)
                        {
                            report.Analysis.StateBoundReached = true;
                            report.Diagnostics.Add(new GenerationDiagnostic
                            {
                                Severity = DiagnosticSeverity.Warning, Code = "TCS006",
                                Message = "Joint graph work or edge limit reached; incomplete checks are inconclusive."
                            });
                            return;
                        }
                        if (!TryAdvance(id, ev, next)) continue;
                        enabled = true;
                        if (!known.TryGetValue(next, out int target))
                        {
                            if (nodes.Count >= bound)
                            {
                                report.Analysis.StateBoundReached = true;
                                continue;
                            }
                            target = nodes.Count;
                            known.Add(next, target);
                            nodes.Add(new Node { States = next, Parent = id, IncomingEvent = ev });
                            next = new int[machines.Length];
                        }
                        if (id != target) nodes[target].Predecessors.Add(id);
                        if (!events[ev].IsControllable) nodes[id].Uncontrollable.Add((target, ev));
                        edgesLeft--;
                    }
                }
                if (!enabled && deadlock == -1) deadlock = id;
            }
        }

        private bool TryAdvance(int id, int ev, int[] next)
        {
            int[] current = nodes[id].States;
            current.CopyTo(next, 0);
            foreach (int i in participants[ev])
            {
                var table = machines[i];
                int state = current[i];
                int start = table.Offsets[state];
                int index = table.Events.BinarySearch(start, table.Offsets[state + 1] - start, ev, null);
                if (index >= 0)
                    next[i] = table.Targets[index];
                else if (i < report.PlantCount || events[ev].IsControllable)
                    return false;
                else if (veto == -1)
                {
                    // Plant participants come first. A missing supervisor transition
                    // cannot prevent a physical input; that supervisor stays put.
                    veto = id;
                    vetoEvent = ev;
                    vetoSupervisor = i;
                }
            }
            return true;
        }

        private List<string> Trace(int id)
        {
            var trace = new List<string>();
            for (; nodes[id].Parent >= 0; id = nodes[id].Parent)
                trace.Add(events[nodes[id].IncomingEvent].ToString());
            trace.Reverse();
            return trace;
        }

        private int FindBlockingState()
        {
            var reachesMarked = new bool[nodes.Count];
            var queue = new Queue<int>();
            for (int id = 0; id < nodes.Count; id++)
            {
                var states = nodes[id].States;
                bool marked = true;
                for (int i = 0; i < machines.Length; i++)
                {
                    if (machines[i].States[states[i]].IsMarked) continue;
                    marked = false;
                    break;
                }
                if (!marked) continue;
                reachesMarked[id] = true;
                queue.Enqueue(id);
            }
            while (queue.TryDequeue(out int id))
            {
                foreach (int previous in nodes[id].Predecessors)
                {
                    if (reachesMarked[previous]) continue;
                    reachesMarked[previous] = true;
                    queue.Enqueue(previous);
                }
            }
            return Array.IndexOf(reachesMarked, false);
        }

        // Iterative Tarjan on the uncontrollable subgraph. An internal edge back
        // to an SCC root closes a concrete cycle along the DFS tree, even if
        // the shortest BFS path to that component included controllable events.
        private List<string> FindCycle()
        {
            var index = new int[nodes.Count];
            var low = new int[nodes.Count];
            var active = new bool[nodes.Count];
            var parent = new (int Id, int Event)[nodes.Count];
            var component = new Stack<int>();
            var dfs = new Stack<(int Id, int NextEdge)>();
            int sequence = 0;

            void Discover(int id)
            {
                index[id] = low[id] = ++sequence;
                active[id] = true;
                component.Push(id);
                dfs.Push((id, 0));
            }

            for (int root = 0; root < nodes.Count; root++)
            {
                if (index[root] != 0) continue;
                Discover(root);
                while (dfs.TryPop(out var frame))
                {
                    int id = frame.Id;
                    var edges = nodes[id].Uncontrollable;
                    if (frame.NextEdge < edges.Count)
                    {
                        dfs.Push((id, frame.NextEdge + 1));
                        var (target, ev) = edges[frame.NextEdge];
                        if (index[target] == 0)
                        {
                            parent[target] = (id, ev);
                            Discover(target);
                        }
                        else if (active[target]) low[id] = Math.Min(low[id], index[target]);
                        continue;
                    }
                    if (dfs.TryPeek(out var caller)) low[caller.Id] = Math.Min(low[caller.Id], low[id]);
                    if (low[id] != index[id]) continue;
                    int member;
                    do
                    {
                        member = component.Pop();
                        active[member] = false;
                        foreach (var (target, ev) in nodes[member].Uncontrollable)
                        {
                            if (target != id) continue;
                            var cycle = new Stack<string>();
                            cycle.Push(events[ev].ToString());
                            for (int v = member; v != id; v = parent[v].Id)
                                cycle.Push(events[parent[v].Event].ToString());
                            var trace = Trace(id);
                            trace.AddRange(cycle);
                            return trace;
                        }
                    } while (member != id);
                }
            }
            return null;
        }

        private void Summarize()
        {
            var summary = report.Analysis;
            summary.ExploredJointStates = nodes.Count;
            var clean = summary.StateBoundReached ? AnalysisStatus.Inconclusive : AnalysisStatus.Verified;
            summary.Controllability = summary.DeadlockFree = summary.Nonblocking = summary.UncontrollableCycleFree = clean;
            if (veto >= 0)
            {
                var trace = Trace(veto);
                trace.Add(events[vetoEvent].ToString());
                summary.Controllability = Violation("TCS001",
                    $"{machines[vetoSupervisor].Id} lacks a transition for plant-enabled uncontrollable event '{events[vetoEvent]}'.",
                    trace, DiagnosticSeverity.Error);
            }
            if (deadlock >= 0)
                summary.DeadlockFree = Violation("TCS002", "No plant event can execute in this reachable joint state.", Trace(deadlock));
            int blocking = summary.StateBoundReached ? -1 : FindBlockingState();
            if (blocking >= 0)
                summary.Nonblocking = Violation("TCS003", "No jointly marked state is reachable from this state.", Trace(blocking));
            var cycle = FindCycle();
            if (cycle != null)
                summary.UncontrollableCycleFree = Violation("TCS004", "A reachable cycle consists only of uncontrollable events.", cycle);
            if (report.SupervisorCount > 1)
            {
                int conflict = deadlock >= 0 ? deadlock : blocking;
                summary.ModularConflictFree = conflict < 0 ? clean : Violation("TCS005",
                    "The combined supervisors and plants have a deadlocked or blocking joint state.", Trace(conflict));
            }
        }

        private AnalysisStatus Violation(string code, string message, List<string> trace,
            DiagnosticSeverity severity = DiagnosticSeverity.Warning)
        {
            report.Diagnostics.Add(new GenerationDiagnostic
            {
                Code = code, Severity = severity, Message = message, CounterexampleTrace = trace
            });
            return AnalysisStatus.Violated;
        }
    }
}
