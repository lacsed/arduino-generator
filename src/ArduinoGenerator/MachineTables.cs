using System;
using System.Collections.Generic;
using System.Linq;
using UltraDES;

namespace PFC_Final
{
    internal sealed class IntSequenceComparer : IEqualityComparer<int[]>
    {
        public static readonly IntSequenceComparer Instance = new();
        public bool Equals(int[] x, int[] y) => x.AsSpan().SequenceEqual(y);
        public int GetHashCode(int[] values)
        {
            var hash = new HashCode();
            foreach (int value in values) hash.Add(value);
            return hash.ToHashCode();
        }
    }

    // Lower each machine once, before emitting any source. The runtime selects
    // a single offset width based on the largest transition count in the model.
    internal sealed class MachineTables
    {
        public readonly DeterministicFiniteAutomaton Machine;
        public readonly string Id;
        public readonly int StateCount;
        public AbstractState[] States { get; private set; }
        public int InitialState { get; private set; }
        public int[] Offsets { get; private set; }
        public readonly List<int> Events = new List<int>();
        public readonly List<int> Targets = new List<int>();
        public int[] Alphabet { get; private set; }
        public TableCompressionMode Compression { get; private set; }
        public int[] RowIndex { get; private set; }
        public List<int> UniqueRows { get; private set; }

        public MachineTables(DeterministicFiniteAutomaton machine, string id)
        {
            Machine = machine ?? throw new ArgumentException($"Missing automaton: {id}.");
            Id = id;
            ulong size = machine.Size;
            if (size is 0 or > ushort.MaxValue)
                throw new ArgumentException($"{id} ('{machine.Name}') has {size} states; expected between 1 and 65535.");
            StateCount = (int)size;
        }

        public void Build(Dictionary<AbstractEvent, int> eventIds, TableCompressionMode mode, int maskWidth, int stateWidth)
        {
            Alphabet = Machine.Events.Select(e => eventIds[e]).ToArray();
            States = Machine.States.Take(StateCount + 1).ToArray();
            if (States.Length != StateCount)
                throw new InvalidOperationException($"{Id} ('{Machine.Name}') state enumeration disagrees with Size ({StateCount}).");
            var indices = States.Select((state, i) => (state, i)).ToDictionary(x => x.state, x => x.i);
            InitialState = indices[Machine.InitialState];

            var rows = new List<(int Event, int Target)>[StateCount];
            int count = 0;
            foreach (var transition in Machine.Transitions)
            {
                if (++count > ushort.MaxValue)
                    throw new ArgumentException($"{Id} ('{Machine.Name}') has too many transitions for ScTransitionOffset (maximum 65535).");
                int origin = indices[transition.Origin];
                var row = rows[origin] ??= new List<(int, int)>();
                row.Add((eventIds[transition.Trigger], indices[transition.Destination]));
            }

            Offsets = new int[StateCount + 1];
            Events.Capacity = Targets.Capacity = count;
            for (int i = 0; i < StateCount; i++)
            {
                var row = rows[i];
                if (row != null)
                {
                    row.Sort(); // Global event ID first, keeping each target paired with its event.
                    foreach (var (ev, target) in row)
                    {
                        Events.Add(ev);
                        Targets.Add(target);
                    }
                }
                Offsets[i + 1] = Events.Count;
            }
            SelectCompression(mode, maskWidth, stateWidth);
        }

        public bool TryAdvance(int state, int ev, out int target)
        {
            int start = Offsets[state];
            int index = Events.BinarySearch(start, Offsets[state + 1] - start, ev, null);
            target = index >= 0 ? Targets[index] : state;
            return index >= 0;
        }

        public void SelectCompression(TableCompressionMode mode, int maskWidth, int stateWidth)
        {
            UniqueRows = null;
            RowIndex = null;
            long denseBytes = (long)StateCount * maskWidth;
            if (mode == TableCompressionMode.Auto && (Events.Count <= 8 * StateCount || denseBytes > 32))
                mode = TableCompressionMode.CsrDerived;
            Compression = mode;
            if (mode is TableCompressionMode.CsrDerived or TableCompressionMode.None) return;

            // Sorted CSR event slices identify equal masks without allocating dense rows.
            var seen = new Dictionary<int[], int>(IntSequenceComparer.Instance);
            var unique = new List<int>();
            var indices = new int[StateCount];
            for (int state = 0; state < StateCount; state++)
            {
                int start = Offsets[state];
                var row = new int[Offsets[state + 1] - start];
                Events.CopyTo(start, row, 0, row.Length);
                if (!seen.TryGetValue(row, out int index))
                {
                    index = unique.Count;
                    seen.Add(row, index);
                    unique.Add(state);
                }
                indices[state] = index;
            }

            if (mode == TableCompressionMode.Auto && unique.Count * (long)maskWidth + StateCount * stateWidth >= denseBytes)
            {
                Compression = TableCompressionMode.None;
                return;
            }
            Compression = TableCompressionMode.DeduplicatedMasks;
            UniqueRows = unique;
            RowIndex = indices;
        }
    }
}
