using System;
using System.Collections.Generic;
using System.Linq;
using UltraDES;

namespace PFC_Final
{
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

        public MachineTables(DeterministicFiniteAutomaton machine, string id)
        {
            Machine = machine;
            Id = id;
            ulong size = machine.Size;
            if (size is 0 or > ushort.MaxValue)
                throw new ArgumentException($"{id} ('{machine.Name}') has {size} states; expected between 1 and 65535.");
            StateCount = (int)size;
        }

        public void Build(Dictionary<AbstractEvent, int> eventIds)
        {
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
        }
    }
}
