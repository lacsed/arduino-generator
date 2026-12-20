using PFC_Final;
using UltraDES;
using Dfa = UltraDES.DeterministicFiniteAutomaton;

namespace ArduinoGenerator.Tests;

public abstract class GeneratorTest : IDisposable
{
    private readonly DirectoryInfo temp = Directory.CreateTempSubdirectory("arduino-generator-");

    protected GeneratorTest()
    {
        Options = new GeneratorOptions { OutputDirectory = Path.Combine(temp.FullName, "Factory") };
    }

    protected string Root => temp.FullName;
    protected GeneratorOptions Options { get; }
    protected string OutputPath(string file) => Path.Combine(Options.OutputDirectory, file);
    protected string Read(string file) => File.ReadAllText(OutputPath(file));

    public void Dispose() => temp.Delete(recursive: true);

    protected void Generate()
    {
        var (plants, supervisors) = Interlocks();
        INOGenerator.ConvertDEStoINO(plants, supervisors, Options);
    }

    protected static (List<Dfa> Plants, Dfa Supervisor) TransferLine()
    {
        var start1 = new Event("start1", Controllability.Controllable);
        var start2 = new Event("start2", Controllability.Controllable);
        var finish1 = new Event("finish1", Controllability.Uncontrollable);
        var finish2 = new Event("finish2", Controllability.Uncontrollable);

        static Dfa Machine(string name, Event start, Event finish)
        {
            var idle = new State(name + " idle", Marking.Marked);
            var busy = new State(name + " busy", Marking.Unmarked);
            return new Dfa(new[] { new Transition(idle, start, busy), new Transition(busy, finish, idle) }, idle, name);
        }

        List<Dfa> plants = [Machine("M1", start1, finish1), Machine("M2", start2, finish2)];
        // Finishing M1 fills the only slot; starting M2 empties it.
        var buffer = Machine("Buffer", finish1, start2);
        return (plants, Dfa.MonolithicSupervisor(plants, new[] { buffer }, true));
    }

    // Also exercised by test_sketch.cpp: PlantB needs a sensor edge before the
    // shared event can fire, and each supervisor blocks a different action.
    protected static (List<Dfa> Plants, List<Dfa> Supervisors) Interlocks()
    {
        var start = new Event("início-1", Controllability.Controllable);
        var shared = new Event("shared_ev", Controllability.Controllable);
        var toggle = new Event("switch", Controllability.Controllable);
        var sensor = new Event("sensor_b", Controllability.Uncontrollable);

        var idle = new State("01_start", Marking.Marked);
        var busy = new State("em ação!", Marking.Unmarked);
        var waiting = new State("switch", Marking.Marked);
        var ready = new State("pronto-b", Marking.Unmarked);
        var plantA = new Dfa(new[]
        {
            new Transition(idle, toggle, busy),
            new Transition(idle, start, busy),
            new Transition(idle, shared, idle),
            new Transition(busy, toggle, idle)
        }, idle, "PlantA");
        var plantB = new Dfa(new[]
        {
            new Transition(waiting, sensor, ready),
            new Transition(ready, shared, waiting)
        }, waiting, "PlantB");

        // Intentionally supervisor-only: they collide after sanitization but must
        // keep separate IDs and never appear in the plant-enabled set. Strict
        // AllowSupervisorOnlyEvents=false is expected to reject this fixture.
        var localA = new Event("01_start", Controllability.Controllable);
        var localB = new Event("01-start", Controllability.Controllable);
        var open = new State("liberado", Marking.Marked);
        var locked = new State("bloqueado", Marking.Unmarked);
        var startInterlock = new Dfa(new[]
        {
            new Transition(open, start, open),
            new Transition(open, shared, locked),
            new Transition(open, toggle, open),
            new Transition(locked, toggle, open),
            new Transition(open, localA, open)
        }, open, "Start interlock");
        var sensorInterlock = new Dfa(new[]
        {
            new Transition(open, toggle, open),
            new Transition(open, shared, open),
            new Transition(open, sensor, locked),
            new Transition(locked, shared, open),
            new Transition(open, localB, open)
        }, open, "Sensor interlock");

        return ([plantA, plantB], [startInterlock, sensorInterlock]);
    }
}
