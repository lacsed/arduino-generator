using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using UltraDES;

namespace PFC_Final
{
    public class INOGenerator
    {
        private static readonly string[] RuntimeFiles =
        {
            "ScConfig.h", "ScPlatform.h", "EventBitset.h", "EventQueue.h", "EdgeDetector.h",
            "Automaton.h", "Automaton.cpp", "ScCore.h", "ScCore.cpp", "ScHal.h",
            "ScHalAvr.h", "ScHalEsp8266.h", "ScHalEsp32.h", "ScHalArduinoGeneric.h",
            "ScEsp32Runner.h", "ScEsp32Runner.cpp",
            "ScTelemetry.h", "ScTransport.h"
        };

        public static void ConvertDEStoINO(List<DeterministicFiniteAutomaton> plantList,
            List<DeterministicFiniteAutomaton> supervisorList)
        {
            ConvertDEStoINO(plantList, supervisorList, new GeneratorOptions());
        }

        public static void ConvertDEStoINO(List<DeterministicFiniteAutomaton> plantList,
            List<DeterministicFiniteAutomaton> supervisorList, GeneratorOptions options)
        {
            if (plantList == null) throw new ArgumentNullException(nameof(plantList));
            if (supervisorList == null) throw new ArgumentNullException(nameof(supervisorList));
            if (options == null) throw new ArgumentNullException(nameof(options));
            if (options.EventQueueCapacity is 0 or ushort.MaxValue)
                throw new ArgumentOutOfRangeException(nameof(options.EventQueueCapacity), "Queue capacity must be between 1 and 65534.");
            if (options.Esp32TaskCore > 1) throw new ArgumentOutOfRangeException(nameof(options.Esp32TaskCore));
            if (!Enum.IsDefined(typeof(TargetBoard), options.Target) ||
                !Enum.IsDefined(typeof(TriggerMode), options.DefaultTriggerMode) ||
                !Enum.IsDefined(typeof(PriorityPolicy), options.ControllablePriorityPolicy))
                throw new ArgumentException("Invalid board, trigger mode or priority policy.", nameof(options));

            var templates = options.TemplatesDirectory;
            if (!string.IsNullOrWhiteSpace(templates) && !Directory.Exists(templates))
                throw new DirectoryNotFoundException($"Template directory not found: {templates}");

            var output = Path.TrimEndingDirectorySeparator(Path.GetFullPath(options.OutputDirectory));
            var sketchName = GetSketchName(output, options.SketchName);
            var ini = Path.Combine(output, "platformio.ini");
            bool writeIni = options.GeneratePlatformIoIni && (options.OverwriteUserFiles || !File.Exists(ini));
            var model = new ModelWriter(plantList, supervisorList, options);
            using var project = new SketchOutput(output);
            using (var reader = new StreamReader(OpenTemplate("mainDefault.ino")))
                project.Write(sketchName + ".ino", RenderSketch(reader.ReadToEnd()));
            foreach (var file in RuntimeFiles)
                CopyTemplate(file, file);
            if (writeIni) CopyTemplate("platformio.ini.template", "platformio.ini");

            project.Write("ScGeneratedConfig.h", model.Config.ToString());
            project.Write("ScGeneratedModel.h", model.Header.ToString());
            project.Write("ScGeneratedModel.cpp", model.Source.ToString());
            WriteHooks("UserHooks.h", model.HooksHeader);
            WriteHooks("UserHooks.cpp", model.HooksSource);
            project.Publish();

            Stream OpenTemplate(string fileName)
            {
                if (!string.IsNullOrWhiteSpace(templates))
                    return File.OpenRead(Path.Combine(templates, fileName));

                return Assembly.GetExecutingAssembly().GetManifestResourceStream("ArduinoGenerator.Templates." + fileName)
                    ?? throw new FileNotFoundException($"Embedded template not found: {fileName}", fileName);
            }

            void CopyTemplate(string fileName, string destination)
            {
                using var source = OpenTemplate(fileName);
                using var target = project.Create(destination);
                source.CopyTo(target);
            }

            void WriteHooks(string file, StringBuilder content)
            {
                if (!options.OverwriteUserFiles && File.Exists(Path.Combine(output, file))) file += ".template";
                project.Write(file, content.ToString());
            }
        }

        private static string GetSketchName(string output, string sketchName)
        {
            string name = sketchName?.Trim();
            if (string.IsNullOrEmpty(name))
                name = Path.GetFileName(Path.TrimEndingDirectorySeparator(output));
            else if (name.EndsWith(".ino", StringComparison.OrdinalIgnoreCase))
                name = name[..^4];

            return SanitizeIdentifier(name, "GeneratedSketch");
        }

        private static readonly HashSet<string> Keywords = new HashSet<string>((
            "alignas alignof and and_eq asm atomic_cancel atomic_commit atomic_noexcept auto bitand bitor bool break " +
            "case catch char char8_t char16_t char32_t class compl concept const consteval constexpr constinit const_cast " +
            "continue co_await co_return co_yield decltype default delete do double dynamic_cast else enum explicit export " +
            "extern false float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr " +
            "operator or or_eq private protected public register reinterpret_cast requires return short signed sizeof " +
            "static static_assert static_cast struct switch template this thread_local throw true try typedef typeid " +
            "typename union unsigned using virtual void volatile wchar_t while xor xor_eq").Split(' '));

        private static string StripDiacritics(string value)
        {
            return Regex.Replace((value ?? "").Normalize(NormalizationForm.FormD), @"\p{Mn}", "");
        }

        public static string RemoveSpecialCharacters(string str)
        {
            return Regex.Replace(StripDiacritics(str), "[^a-zA-Z0-9]", "");
        }

        public static string SanitizeIdentifier(string raw, string fallbackPrefix = "id")
        {
            string name = StripDiacritics(raw);
            if (string.IsNullOrWhiteSpace(name)) name = StripDiacritics(fallbackPrefix);
            if (string.IsNullOrWhiteSpace(name)) name = "id";
            name = Regex.Replace(name, "[^a-zA-Z0-9_]", "_");
            if (char.IsDigit(name[0])) name = "_" + name;
            return Keywords.Contains(name) ? name + "_" : name;
        }

        // Bind the template's setup and runner to the single exported engine.
        private static string RenderSketch(string template)
        {
            string sketch = template.Replace("\r\n", "\n");
            // The model selects the telemetry callback in its own translation unit.
            int bindings = sketch.IndexOf("#if defined(SC_ENABLE_TELEMETRY)", StringComparison.Ordinal);
            int model = sketch.IndexOf("#include \"ScGeneratedModel.h\"", StringComparison.Ordinal);
            if (bindings >= 0 && model > bindings)
                sketch = sketch.Remove(bindings, model - bindings).Insert(bindings, "#include \"ScTelemetry.h\"\n");
            return sketch
                .Replace("static ScEngine* scEngine = nullptr;\n\n", "")
                .Replace("    scEngine = &scCreateEngine(SC_SKETCH_EVENT_CALLBACK);\n", "")
                .Replace("scUserSetup(*scEngine);", "scUserSetup(scEngine);")
                .Replace("scEngine->reset();", "scModelInit();")
                .Replace("scPollInputs(*scEngine, nowMs);", "scModelPollInputs(nowMs);")
                .Replace("scEngine->step(nowMs);", "scEngine.step(nowMs);")
                .Replace("ScTelemetry::begin(serialTransport);", "ScTelemetry::begin(serialTransport, scEventName);")
                .Replace("ScEsp32RunnerConfig cfg;", "ScEsp32RunnerConfig cfg;\n" +
                    "    cfg.coreId = SC_ESP32_TASK_CORE;\n" +
                    "    cfg.enableWatchdog = SC_ESP32_WATCHDOG;\n" +
                    "    cfg.idleSleepMs = SC_ESP32_LIGHT_SLEEP ? cfg.periodMs : 0;")
                .Replace("ScEsp32Runner::start(scEngine,", "ScEsp32Runner::start(&scEngine,");
        }

        private sealed class ModelWriter
        {
            public readonly StringBuilder Config = new StringBuilder();
            public readonly StringBuilder Header = new StringBuilder();
            public readonly StringBuilder Source = new StringBuilder();
            public readonly StringBuilder HooksHeader = new StringBuilder();
            public readonly StringBuilder HooksSource = new StringBuilder();

            private readonly GeneratorOptions options;
            private readonly AbstractEvent[] events;
            private readonly Dictionary<AbstractEvent, int> eventIds = new Dictionary<AbstractEvent, int>();
            private readonly string[] names;
            private readonly int sizeVector;
            private readonly int maxStates;
            private readonly int maxTransitions;

            public ModelWriter(List<DeterministicFiniteAutomaton> plants,
                List<DeterministicFiniteAutomaton> supervisors, GeneratorOptions options)
            {
                this.options = options;
                var plantTables = plants.Select((m, i) => new MachineTables(m, $"plant_{i}")).ToArray();
                var supervisorTables = supervisors.Select((m, i) => new MachineTables(m, $"supervisor_{i}")).ToArray();
                var machines = plantTables.Concat(supervisorTables).ToArray();
                maxStates = machines.Select(m => m.StateCount).DefaultIfEmpty(1).Max();
                var labels = new Dictionary<string, int>(StringComparer.Ordinal);
                events = CollectEvents(machines, plants.Count, labels);
                int numEvents = events.Length;
                sizeVector = numEvents == 0 ? 1 : (numEvents + 7) / 8;
                var priorities = ResolvePriorities(labels);
                maxTransitions = BuildTables(machines);

                names = new string[numEvents];
                var used = new HashSet<string>(StringComparer.Ordinal);
                var nextSuffix = new Dictionary<string, int>(StringComparer.Ordinal);
                Header.AppendLine("#pragma once");
                Header.AppendLine("#include \"ScCore.h\"");
                for (int i = 0; i < numEvents; i++)
                {
                    // The prefix already makes leading digits safe. Avoid reserved double underscores.
                    string stem = Regex.Replace(SanitizeIdentifier(events[i].ToString(), "event"), "_+", "_")
                        .Trim('_').ToUpperInvariant();
                    if (stem.Length == 0) stem = "EVENT";
                    string name = stem;
                    if (!used.Add(name))
                    {
                        int suffix = nextSuffix.GetValueOrDefault(stem, 2);
                        do { name = stem + "_" + suffix++; } while (!used.Add(name));
                        nextSuffix[stem] = suffix;
                    }
                    names[i] = name;
                    Header.AppendLine($"#define EVENT_{name} {i}");
                }
                Header.AppendLine("extern ScEngine scEngine;");
                Header.AppendLine("void scModelInit();");
                Header.AppendLine("void scModelPollInputs(uint32_t nowMs);");
                Header.AppendLine("const char* scEventName(ScEventId eventId);");

                Source.AppendLine("#include \"ScGeneratedModel.h\"");
                Source.AppendLine("#include \"EdgeDetector.h\"");
                Source.AppendLine("#include \"ScTelemetry.h\"");
                Source.AppendLine("#include \"UserHooks.h\"");
                HooksHeader.AppendLine("#pragma once");
                HooksHeader.AppendLine("#include \"ScGeneratedModel.h\"");
                HooksSource.AppendLine("#include \"UserHooks.h\"");
                HooksSource.AppendLine("#include \"ScHal.h\"");
                Hook("void scUserSetup(ScEngine& engine)", "(void)engine; // Configure pins and transports here.");
                Hook("void scUserOnSafeOutputs()", "// Set actuators to their safe states on a supervisor fault.");
                Hook("void scPollInputs(ScEngine& engine, uint32_t nowMs)", "(void)engine; (void)nowMs; // Request controllable events here.");

                WriteGroup(plantTables, "plant");
                WriteGroup(supervisorTables, "supervisor");
                WriteEngine(plants.Count, supervisors.Count, priorities);
                WriteInputs();
                WriteConfig();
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
                        if (i >= plantCount && !options.AllowSupervisorOnlyEvents)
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
                if (options.ControllablePriorityPolicy == PriorityPolicy.RoundRobin) return Array.Empty<int>();
                var priorities = new List<int>();
                foreach (string label in options.ControllablePriorityOrder.Distinct(StringComparer.Ordinal))
                {
                    if (label == null || !labels.TryGetValue(label, out int id) || !events[id].IsControllable)
                        throw new ArgumentException("Unknown controllable event in priority order: " + label);
                    priorities.Add(id);
                }
                return priorities.ToArray();
            }

            private int BuildTables(MachineTables[] machines)
            {
                bool avr = options.Target == TargetBoard.ArduinoAvr;
                int eventWidth = events.Length <= byte.MaxValue ? 1 : 2;
                int stateWidth = maxStates <= byte.MaxValue ? 1 : 2;
                // Reserve at most 1 KiB of a classic Uno's 2 KiB SRAM for the ring, including its spare slot.
                if (avr && (options.EventQueueCapacity + 1L) * eventWidth > 1024)
                    throw new ArgumentOutOfRangeException(nameof(options.EventQueueCapacity),
                        $"AVR queue capacity cannot exceed {1024 / eventWidth - 1} with {eventWidth}-byte event IDs.");

                checked
                {
                    long bytes = 2L * sizeVector; // Controllable and uncontrollable masks.
                    foreach (var machine in machines)
                    {
                        long maskBytes = (long)machine.StateCount * sizeVector;
                        if (avr && maskBytes > ushort.MaxValue)
                            throw new InvalidOperationException($"AVR {machine.Id}_enabledByState needs {maskBytes} bytes; the 16-bit limit is 65535 bytes.");
                        bytes += sizeVector + maskBytes; // Alphabet and enabled rows.
                    }
                    CheckFootprint(bytes);
                    int largest = 0;
                    long offsetCount = 0;
                    foreach (var machine in machines)
                    {
                        machine.Build(eventIds);
                        largest = Math.Max(largest, machine.Events.Count);
                        offsetCount += machine.StateCount + 1L;
                        // Empty CSR arrays still have one dummy event and target.
                        bytes += Math.Max(1L, machine.Events.Count) * (eventWidth + stateWidth);
                        CheckFootprint(bytes + offsetCount * (largest <= byte.MaxValue ? 1 : 2));
                    }
                    return largest;
                }

                void CheckFootprint(long bytes)
                {
                    if (avr && bytes > ushort.MaxValue)
                        throw new InvalidOperationException($"AVR near-PROGMEM tables need at least {bytes} bytes; the 16-bit limit is 65535 bytes.");
                }
            }

            private void WriteConfig()
            {
                Config.AppendLine("#pragma once");
                Config.AppendLine($"#define SC_NUM_EVENTS {events.Length}U");
                Config.AppendLine($"#define SC_MAX_STATES {maxStates}U");
                Config.AppendLine($"#define SC_MAX_TRANSITIONS {maxTransitions}U");
                Config.AppendLine($"#define SC_EVENT_QUEUE_CAPACITY {options.EventQueueCapacity}U");
                Config.AppendLine($"#define SC_MAX_TRANSITIONS_PER_CYCLE {options.MaxTransitionsPerCycle}U");
                Config.AppendLine($"#define SC_DEFAULT_DEBOUNCE_MS {options.DefaultDebounceMs}U");
                var target = options.Target switch
                {
                    TargetBoard.Auto => null,
                    TargetBoard.ArduinoAvr => "SC_TARGET_AVR",
                    TargetBoard.Esp8266 => "SC_TARGET_ESP8266",
                    TargetBoard.Esp32 => "SC_TARGET_ESP32",
                    TargetBoard.Esp32S2 => "SC_TARGET_ESP32_S2",
                    TargetBoard.Esp32S3 => "SC_TARGET_ESP32_S3",
                    TargetBoard.Esp32C3 => "SC_TARGET_ESP32_C3",
                    TargetBoard.Esp32C6 => "SC_TARGET_ESP32_C6",
                    TargetBoard.Esp32H2 => "SC_TARGET_ESP32_H2",
                    TargetBoard.ArduinoGeneric => "SC_TARGET_ARDUINO_GENERIC",
                    _ => throw new ArgumentOutOfRangeException(nameof(options.Target))
                };
                if (target != null) Config.AppendLine($"#define {target} 1");
                Config.AppendLine($"#define SC_ESP32_TASK_CORE {options.Esp32TaskCore}U");
                Config.AppendLine($"#define SC_ESP32_WATCHDOG {(options.EnableEsp32Watchdog ? 1 : 0)}");
                Config.AppendLine($"#define SC_ESP32_LIGHT_SLEEP {(options.EnableEsp32LightSleep ? 1 : 0)}");
                if (options.EnableEsp32FreeRtos) Config.AppendLine("#define SC_ENABLE_ESP32_FREERTOS 1");
                if (options.EnableSerialTelemetry) Config.AppendLine("#define SC_ENABLE_TELEMETRY_SERIAL 1");
                if (options.EnableMqttTelemetry) Config.AppendLine("#define SC_ENABLE_TELEMETRY_MQTT 1");
                if (options.EnableBleTelemetry) Config.AppendLine("#define SC_ENABLE_TELEMETRY_BLE 1");
                if (options.EnableEspNowTelemetry) Config.AppendLine("#define SC_ENABLE_TELEMETRY_ESPNOW 1");
            }

            private void Hook(string signature, string body)
            {
                HooksHeader.AppendLine(signature + ";");
                HooksSource.AppendLine().AppendLine(signature + " {").AppendLine("    " + body).AppendLine("}");
            }

            private string Mask(IEnumerable<AbstractEvent> enabled) => Mask(enabled.Select(e => eventIds[e]));

            private string Mask(IEnumerable<int> enabled)
            {
                var bytes = new byte[sizeVector];
                foreach (int i in enabled)
                    bytes[i / 8] |= (byte)(1 << (i % 8));
                return string.Join(", ", bytes.Select(b => "0x" + b.ToString("X2", CultureInfo.InvariantCulture)));
            }

            private void WriteGroup(MachineTables[] machines, string role)
            {
                if (machines.Length == 0) return;
                foreach (var machine in machines) WriteMachine(machine, role == "plant");
                Source.AppendLine($"static ScAutomaton {role}s[] = {{");
                foreach (var machine in machines)
                    Source.AppendLine($"    ScAutomaton(&{machine.Id}_desc),");
                Source.AppendLine("};");
            }

            private void WriteMachine(MachineTables table, bool isPlant)
            {
                string id = table.Id;
                long maskBytes = checked((long)table.StateCount * sizeVector);
                Source.AppendLine();
                Source.AppendLine($"static const uint8_t {id}_alphabetMask[SC_EVENT_BYTES] SC_PROGMEM = {{ {Mask(table.Machine.Events)} }};");
                Source.AppendLine($"static const uint8_t {id}_enabledByState[{maskBytes}UL] SC_PROGMEM = {{");
                for (int i = 0; i < table.StateCount; i++)
                {
                    int start = table.Offsets[i];
                    var row = table.Events.Skip(start).Take(table.Offsets[i + 1] - start);
                    Source.AppendLine($"    {Mask(row)}, // {i}: \"{EscapeLabel(table.States[i].ToString())}\"");
                }
                Source.AppendLine("};");
                WriteCsrTable("ScTransitionOffset", $"{id}_csrOffsets", table.Offsets);
                WriteCsrTable("ScEventId", $"{id}_csrEvents", table.Events);
                WriteCsrTable("ScStateId", $"{id}_csrTargets", table.Targets);
                string loop = isPlant ? $"userOnLoop_{id}" : "nullptr";
                Source.AppendLine($"static const ScAutomatonDesc {id}_desc = {{");
                Source.AppendLine($"    {table.StateCount}, {table.InitialState}, {id}_alphabetMask, {id}_enabledByState,");
                Source.AppendLine($"    nullptr, userOnEnter_{id}, userOnExit_{id}, {loop},");
                Source.AppendLine($"    {id}_csrOffsets, {id}_csrEvents, {id}_csrTargets");
                Source.AppendLine("};");
                HooksSource.AppendLine().AppendLine($"// {id}: \"{EscapeLabel(table.Machine.Name)}\"");
                Hook($"void userOnEnter_{id}(ScStateId state)", "(void)state;");
                Hook($"void userOnExit_{id}(ScStateId state)", "(void)state;");
                if (isPlant) Hook($"void userOnLoop_{id}(ScStateId state)", "(void)state;");
            }

            private void WriteCsrTable(string type, string name, IReadOnlyList<int> entries)
            {
                // C++ arrays need at least one element even when all rows are empty.
                var values = entries.Count == 0 ? "0" : string.Join(", ", entries);
                Source.AppendLine($"static const {type} {name}[{Math.Max(1, entries.Count)}] SC_PROGMEM = {{ {values} }};");
            }

            private void WriteEngine(int plantCount, int supervisorCount, int[] priorities)
            {
                Source.AppendLine();
                Source.AppendLine("static const uint8_t controllableMaskBytes[SC_EVENT_BYTES] SC_PROGMEM = { " + Mask(events.Where(e => e.IsControllable)) + " };");
                Source.AppendLine("static const uint8_t uncontrollableMaskBytes[SC_EVENT_BYTES] SC_PROGMEM = { " + Mask(events.Where(e => !e.IsControllable)) + " };");
                Source.AppendLine("static ScEventMask makeMaskFromProgmem(const uint8_t* p) {");
                Source.AppendLine("    ScEventMask m;");
                Source.AppendLine("    scMaskFromProgmem(m, p);");
                Source.AppendLine("    return m;");
                Source.AppendLine("}");
                Source.AppendLine("static const ScEventMask controllableMask = makeMaskFromProgmem(controllableMaskBytes);");
                Source.AppendLine("static const ScEventMask uncontrollableMask = makeMaskFromProgmem(uncontrollableMaskBytes);");
                if (priorities.Length > 0)
                    Source.AppendLine("static const ScEventId controllablePriorityOrder[] = { " +
                        string.Join(", ", priorities.Select(i => "EVENT_" + names[i])) + " };");
                Source.AppendLine("static const ScEngineConfig engineConfig = {");
                Source.AppendLine($"    ScPriorityPolicy::{options.ControllablePriorityPolicy}, SC_MAX_TRANSITIONS_PER_CYCLE,");
                Source.AppendLine($"    {(priorities.Length == 0 ? "nullptr" : "controllablePriorityOrder")}, {priorities.Length},");
                Source.AppendLine("#if defined(SC_ENABLE_TELEMETRY) || defined(SC_ENABLE_TELEMETRY_SERIAL) || defined(SC_ENABLE_TELEMETRY_MQTT) || defined(SC_ENABLE_TELEMETRY_BLE) || defined(SC_ENABLE_TELEMETRY_ESPNOW)");
                Source.AppendLine("    ScTelemetry::onEvent,");
                Source.AppendLine("#else");
                Source.AppendLine("    nullptr,");
                Source.AppendLine("#endif");
                Source.AppendLine("    scUserOnSafeOutputs");
                Source.AppendLine("};");
                Source.AppendLine($"ScEngine scEngine({(plantCount == 0 ? "nullptr" : "plants")}, {plantCount},");
                Source.AppendLine($"    {(supervisorCount == 0 ? "nullptr" : "supervisors")}, {supervisorCount}, controllableMask, uncontrollableMask, engineConfig);");
            }

            private void WriteInputs()
            {
                var inputs = events.Where(e => !e.IsControllable).Select(e => names[eventIds[e]]).ToArray();
                string inactive = options.DefaultTriggerMode == TriggerMode.LevelLow ? "true" : "false";
                Source.AppendLine();
                foreach (string name in inputs)
                {
                    Source.AppendLine($"static ScInputChannel input_{name};");
                    Hook($"bool userRead_{name}()", $"return {inactive}; // Replace with a raw digital level.");
                }
                Source.AppendLine("void scModelInit() {");
                foreach (string name in inputs)
                    Source.AppendLine($"    scInputInit(input_{name}, ScTriggerMode::{options.DefaultTriggerMode}, SC_DEFAULT_DEBOUNCE_MS, userRead_{name}());");
                Source.AppendLine("    scEngine.reset();");
                Source.AppendLine("}");
                Source.AppendLine("void scModelPollInputs(uint32_t nowMs) {");
                foreach (string name in inputs)
                {
                    Source.AppendLine($"    if (scInputPollEdge(input_{name}, userRead_{name}(), nowMs) && scEngine.enqueueUncontrollable(EVENT_{name}))");
                    Source.AppendLine($"        scInputAckEdge(input_{name});");
                }
                Source.AppendLine("    scPollInputs(scEngine, nowMs);");
                Source.AppendLine("}");
                Source.AppendLine("const char* scEventName(ScEventId eventId) {");
                Source.AppendLine("    switch (eventId) {");
                for (int i = 0; i < events.Length; i++)
                    Source.AppendLine($"    case EVENT_{names[i]}: return \"{EscapeLabel(events[i].ToString())}\";");
                Source.AppendLine("    default: return nullptr;");
                Source.AppendLine("    }");
                Source.AppendLine("}");
            }

            private static string EscapeLabel(string label)
            {
                // Telemetry uses one tab-separated line per event.
                return Regex.Replace(label ?? "", @"\p{Cc}", " ").Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("?", "\\?");
            }
        }
    }
}
