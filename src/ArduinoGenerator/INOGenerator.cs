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
            List<DeterministicFiniteAutomaton> supervisorList) =>
            ConvertDEStoINO(plantList, supervisorList, new GeneratorOptions());

        public static void ConvertDEStoINO(List<DeterministicFiniteAutomaton> plantList,
            List<DeterministicFiniteAutomaton> supervisorList, GeneratorOptions options)
        {
            ArgumentNullException.ThrowIfNull(options);
            Generate(plantList, supervisorList, options, legacyDense: options.ExplicitCompression == null);
        }

        /// <summary>Lower and check the model without reading templates or writing files.</summary>
        public static GenerationReport Analyze(List<DeterministicFiniteAutomaton> plantList,
            List<DeterministicFiniteAutomaton> supervisorList, GeneratorOptions options = null)
        {
            options ??= new GeneratorOptions();
            try
            {
                return new LoweredModel(plantList, supervisorList, options, false).Report;
            }
            catch (Exception ex) when (ex is ArgumentException or InvalidOperationException or KeyNotFoundException)
            {
                return new GenerationReport
                {
                    PlantCount = plantList?.Count ?? 0,
                    SupervisorCount = supervisorList?.Count ?? 0,
                    Memory = MemoryEstimator.Budget(options.Target),
                    Diagnostics = { new GenerationDiagnostic { Severity = DiagnosticSeverity.Error, Code = "MODEL001", Message = ex.Message } }
                };
            }
        }

        /// <summary>Publish a sketch and return its analysis. Behavioral violations and estimated
        /// budget overruns are reported; structural errors and hard capacity limits throw.</summary>
        public static GenerationResult Generate(List<DeterministicFiniteAutomaton> plantList,
            List<DeterministicFiniteAutomaton> supervisorList, GeneratorOptions options = null) =>
            Generate(plantList, supervisorList, options ?? new GeneratorOptions(), legacyDense: false);

        private static GenerationResult Generate(List<DeterministicFiniteAutomaton> plantList,
            List<DeterministicFiniteAutomaton> supervisorList, GeneratorOptions options, bool legacyDense)
        {
            var lowered = new LoweredModel(plantList, supervisorList, options, legacyDense);
            lowered.CheckCapacity();
            var templates = options.TemplatesDirectory;
            if (!string.IsNullOrWhiteSpace(templates) && !Directory.Exists(templates))
                throw new DirectoryNotFoundException($"Template directory not found: {templates}");

            var output = Path.TrimEndingDirectorySeparator(Path.GetFullPath(options.OutputDirectory));
            var sketchName = GetSketchName(output, options.SketchName);
            var ini = Path.Combine(output, "platformio.ini");
            bool writeIni = options.GeneratePlatformIoIni && (options.OverwriteUserFiles || !File.Exists(ini));
            using var project = new SketchOutput(output);
            using (var reader = new StreamReader(OpenTemplate("mainDefault.ino")))
                project.Write(sketchName + ".ino", RenderSketch(reader.ReadToEnd()));
            foreach (var file in RuntimeFiles)
                CopyTemplate(file, file);
            if (writeIni) CopyTemplate("platformio.ini.template", "platformio.ini");

            ModelWriter model;
            using (var source = new StreamWriter(project.Create("ScGeneratedModel.cpp")))
                model = new ModelWriter(lowered, source);
            project.Write("ScGeneratedConfig.h", model.Config.ToString());
            project.Write("ScGeneratedModel.h", model.Header.ToString());
            WriteHooks("UserHooks.h", model.HooksHeader);
            WriteHooks("UserHooks.cpp", model.HooksSource);
            project.Publish();
            return new GenerationResult { Report = lowered.Report, OutputDirectory = output, WrittenFiles = project.WrittenFiles };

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
                .Replace("    scEngine->reset();\n", "")
                .Replace("scUserSetup(*scEngine);", "scUserSetup(scEngine);\n    scModelInit();")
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
            private readonly StreamWriter source;
            private static readonly string[] HexBytes = Enumerable.Range(0, 256)
                .Select(b => "0x" + b.ToString("X2", CultureInfo.InvariantCulture)).ToArray();
            public readonly StringBuilder HooksHeader = new StringBuilder();
            public readonly StringBuilder HooksSource = new StringBuilder();

            private readonly GeneratorOptions options;
            private readonly AbstractEvent[] events;
            private readonly LoweredModel model;
            private readonly string[] names;

            public ModelWriter(LoweredModel model, StreamWriter source)
            {
                this.model = model;
                this.source = source;
                options = model.Options;
                events = model.Events;
                names = new string[events.Length];
                int numEvents = events.Length;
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

                source.WriteLine("#include \"ScGeneratedModel.h\"");
                source.WriteLine("#include \"ScHal.h\"");
                source.WriteLine("#include \"EdgeDetector.h\"");
                source.WriteLine("#include \"ScTelemetry.h\"");
                source.WriteLine("#include \"UserHooks.h\"");
                HooksHeader.AppendLine("#pragma once");
                HooksHeader.AppendLine("#include \"ScGeneratedModel.h\"");
                HooksSource.AppendLine("#include \"UserHooks.h\"");
                HooksSource.AppendLine("#include \"ScHal.h\"");
                Hook("void scUserSetup(ScEngine& engine)", "(void)engine; // Configure pins and transports here.");
                Hook("void scUserOnSafeOutputs(ScSafeReason reason)", "(void)reason; // Set all actuators to safe outputs here.");
                if (options.ControllablePriorityPolicy == PriorityPolicy.DynamicPolicy)
                    Hook("ScEventId scUserChooseControllable(const ScEventMask& candidates, const ScEngine& engine, uint32_t nowMs)",
                        "(void)engine; (void)nowMs;\n    size_t index;\n" +
                        "    return scMaskFindNextSetBit(candidates, 0, index) ? static_cast<ScEventId>(index) : SC_INVALID_EVENT;");
                Hook("void scPollInputs(ScEngine& engine, uint32_t nowMs)", "(void)engine; (void)nowMs; // Request controllable events here.");

                WriteGroup(model.PlantTables, "plant");
                WriteGroup(model.SupervisorTables, "supervisor");
                WriteEngine(model.PlantTables.Length, model.SupervisorTables.Length, model.Priorities);
                WriteInputs();
                WriteConfig();
            }

            private void WriteConfig()
            {
                Config.AppendLine("#pragma once");
                Config.AppendLine($"#define SC_NUM_EVENTS {events.Length}U");
                Config.AppendLine($"#define SC_MAX_STATES {model.MaxStates}U");
                Config.AppendLine($"#define SC_MAX_TRANSITIONS {model.MaxTransitions}U");
                Config.AppendLine($"#define SC_EVENT_QUEUE_CAPACITY {options.EventQueueCapacity}U");
                Config.AppendLine($"#define SC_MAX_TRANSITIONS_PER_CYCLE {options.MaxTransitionsPerCycle}U");
                Config.AppendLine($"#define SC_DEFAULT_DEBOUNCE_MS {options.DefaultDebounceMs}U");
                var target = options.Target switch
                {
                    TargetBoard.Auto => null,
                    TargetBoard.ArduinoAvr or TargetBoard.ArduinoUno or TargetBoard.ArduinoMega2560 => "SC_TARGET_AVR",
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

            private void WriteMask(string name, IEnumerable<int> enabled)
            {
                var bytes = new byte[model.MaskWidth];
                foreach (int i in enabled) bytes[i / 8] |= (byte)(1 << (i % 8));
                source.Write($"static const uint8_t {name}[SC_EVENT_BYTES] SC_PROGMEM = {{ ");
                WriteBytes(bytes);
                source.WriteLine(" };");
            }

            private void WriteBytes(byte[] bytes)
            {
                for (int i = 0; i < bytes.Length; i++)
                {
                    if (i > 0) source.Write(", ");
                    source.Write(HexBytes[bytes[i]]);
                }
            }

            private void WriteGroup(MachineTables[] machines, string role)
            {
                if (machines.Length == 0) return;
                foreach (var machine in machines) WriteMachine(machine, role == "plant");
                source.WriteLine($"static ScAutomaton {role}s[] = {{");
                foreach (var machine in machines)
                    source.WriteLine($"    ScAutomaton(&{machine.Id}_desc),");
                source.WriteLine("};");
            }

            private void WriteMachine(MachineTables table, bool isPlant)
            {
                string id = table.Id;
                source.WriteLine();
                WriteMask(id + "_alphabetMask", table.Alphabet);
                string enabled = "nullptr", rowIndex = "nullptr";
                if (table.Compression != TableCompressionMode.CsrDerived)
                {
                    enabled = id + (model.LegacyDense ? "_enabledByState" : "_enabled");
                    int count = table.UniqueRows?.Count ?? table.StateCount;
                    source.WriteLine($"static const uint8_t {enabled}[{(long)count * model.MaskWidth}UL] SC_PROGMEM = {{");
                    var bytes = new byte[model.MaskWidth];
                    for (int row = 0; row < count; row++)
                    {
                        int state = table.UniqueRows?[row] ?? row;
                        Array.Clear(bytes);
                        for (int j = table.Offsets[state]; j < table.Offsets[state + 1]; j++)
                        {
                            int ev = table.Events[j];
                            bytes[ev / 8] |= (byte)(1 << (ev % 8));
                        }
                        source.Write("    ");
                        WriteBytes(bytes);
                        source.WriteLine(",");
                    }
                    source.WriteLine("};");
                    if (table.RowIndex != null)
                    {
                        rowIndex = id + "_enabledRowIndex";
                        WriteTable("ScStateId", rowIndex, table.RowIndex);
                    }
                }
                if (options.EmitLabelComments)
                {
                    for (int i = 0; i < table.StateCount; i++)
                        source.WriteLine($"// {i}: \"{EscapeLabel(table.States[i].ToString())}\"");
                    HooksSource.AppendLine().AppendLine($"// {id}: \"{EscapeLabel(table.Machine.Name)}\"");
                }
                WriteTable("ScTransitionOffset", $"{id}_csrOffsets", table.Offsets);
                WriteTable("ScEventId", $"{id}_csrEvents", table.Events);
                WriteTable("ScStateId", $"{id}_csrTargets", table.Targets);
                string loop = isPlant ? $"userOnLoop_{id}" : "nullptr";
                source.WriteLine($"static const ScAutomatonDesc {id}_desc = {{");
                source.WriteLine($"    {table.StateCount}, {table.InitialState}, {id}_alphabetMask, {enabled},");
                source.WriteLine($"    nullptr, userOnEnter_{id}, userOnExit_{id}, {loop},");
                source.WriteLine($"    {id}_csrOffsets, {id}_csrEvents, {id}_csrTargets, {rowIndex}");
                source.WriteLine("};");
                Hook($"void userOnEnter_{id}(ScStateId state)", "(void)state;");
                Hook($"void userOnExit_{id}(ScStateId state)", "(void)state;");
                if (isPlant) Hook($"void userOnLoop_{id}(ScStateId state)", "(void)state;");
            }

            private void WriteTable(string type, string name, IReadOnlyList<int> entries)
            {
                source.Write($"static const {type} {name}[{Math.Max(1, entries.Count)}] SC_PROGMEM = {{ ");
                // Empty CSR arrays need one dummy element outside the offset range.
                if (entries.Count == 0) source.Write('0');
                for (int i = 0; i < entries.Count; i++)
                {
                    if (i > 0) source.Write(", ");
                    source.Write(entries[i]);
                }
                source.WriteLine(" };");
            }

            private void WriteEngine(int plantCount, int supervisorCount, int[] priorities)
            {
                source.WriteLine();
                WriteMask("controllableMaskBytes", Enumerable.Range(0, events.Length).Where(i => events[i].IsControllable));
                WriteMask("uncontrollableMaskBytes", Enumerable.Range(0, events.Length).Where(i => !events[i].IsControllable));
                source.WriteLine("static ScEventMask makeMaskFromProgmem(const uint8_t* p) {");
                source.WriteLine("    ScEventMask m;");
                source.WriteLine("    scMaskFromProgmem(m, p);");
                source.WriteLine("    return m;");
                source.WriteLine("}");
                source.WriteLine("static const ScEventMask controllableMask = makeMaskFromProgmem(controllableMaskBytes);");
                source.WriteLine("static const ScEventMask uncontrollableMask = makeMaskFromProgmem(uncontrollableMaskBytes);");
                if (priorities.Length > 0)
                {
                    source.Write("static const ScEventId controllablePriorityOrder[] = { ");
                    for (int i = 0; i < priorities.Length; i++)
                    {
                        if (i > 0) source.Write(", ");
                        source.Write("EVENT_");
                        source.Write(names[priorities[i]]);
                    }
                    source.WriteLine(" };");
                }
                if (model.TimeoutRules.Length > 0)
                {
                    source.WriteLine("static const ScStateTimeoutRule stateTimeoutRules[] SC_PROGMEM = {");
                    foreach (var rule in model.TimeoutRules)
                        source.WriteLine($"    {{ {rule.TimeoutMs}UL, {rule.StateId}, {rule.PlantIndex} }},");
                    source.WriteLine("};");
                }
                source.WriteLine("static const ScEngineConfig engineConfig = {");
                source.WriteLine($"    ScPriorityPolicy::{options.ControllablePriorityPolicy}, SC_MAX_TRANSITIONS_PER_CYCLE,");
                source.WriteLine($"    {(priorities.Length == 0 ? "nullptr" : "controllablePriorityOrder")}, {priorities.Length},");
                source.WriteLine("#if defined(SC_ENABLE_TELEMETRY) || defined(SC_ENABLE_TELEMETRY_SERIAL) || defined(SC_ENABLE_TELEMETRY_MQTT) || defined(SC_ENABLE_TELEMETRY_BLE) || defined(SC_ENABLE_TELEMETRY_ESPNOW)");
                source.WriteLine("    ScTelemetry::onEvent,");
                source.WriteLine("#else");
                source.WriteLine("    nullptr,");
                source.WriteLine("#endif");
                string choose = options.ControllablePriorityPolicy == PriorityPolicy.DynamicPolicy ? "scUserChooseControllable" : "nullptr";
                source.WriteLine($"    scUserOnSafeOutputs, {choose}, ScRequestPolicy::{options.ControllableRequestPolicy},");
                source.WriteLine($"    {(model.TimeoutRules.Length == 0 ? "nullptr" : "stateTimeoutRules")}, {model.TimeoutRules.Length}");
                source.WriteLine("};");
                source.WriteLine($"ScEngine scEngine({(plantCount == 0 ? "nullptr" : "plants")}, {plantCount},");
                source.WriteLine($"    {(supervisorCount == 0 ? "nullptr" : "supervisors")}, {supervisorCount}, controllableMask, uncontrollableMask, engineConfig);");
            }

            private void WriteInputs()
            {
                var inputs = names.Where((_, i) => !events[i].IsControllable).ToArray();
                string inactive = options.DefaultTriggerMode is TriggerMode.LevelLow or TriggerMode.Falling ? "true" : "false";
                string bootPolicy = options.DefaultBootPolicy switch
                {
                    BootPolicy.IgnoreUntilReleased => "SC_BOOT_IGNORE_UNTIL_RELEASED",
                    BootPolicy.EmitIfActive => "SC_BOOT_EMIT_IF_ACTIVE",
                    BootPolicy.FaultIfActive => "SC_BOOT_FAULT_IF_ACTIVE",
                    _ => throw new ArgumentOutOfRangeException(nameof(options.DefaultBootPolicy))
                };
                source.WriteLine();
                foreach (string name in inputs)
                {
                    source.WriteLine($"static ScInputChannel input_{name};");
                    Hook($"bool userRead_{name}()", $"return {inactive}; // Replace with a raw digital level.");
                }
                source.WriteLine("void scModelInit() {");
                foreach (string name in inputs)
                    source.WriteLine($"    scInputInit(input_{name}, ScTriggerMode::{options.DefaultTriggerMode}, SC_DEFAULT_DEBOUNCE_MS, userRead_{name}(), scHalMillis(), {bootPolicy});");
                source.WriteLine("    scEngine.reset(true, scHalMillis());");
                if (options.DefaultBootPolicy == BootPolicy.FaultIfActive && inputs.Length > 0)
                {
                    string fault = string.Join(" ||\n        ", inputs.Select(name => $"scInputHasBootFault(input_{name})"));
                    source.WriteLine($"    if ({fault}) scEngine.disarm(SC_SAFE_BOOT_UNSAFE);");
                }
                source.WriteLine("}");
                source.WriteLine("void scModelPollInputs(uint32_t nowMs) {");
                foreach (string name in inputs)
                {
                    source.WriteLine($"    if (scInputPollEdge(input_{name}, userRead_{name}(), nowMs) && scEngine.enqueueUncontrollable(EVENT_{name}))");
                    source.WriteLine($"        scInputAckEdge(input_{name});");
                }
                source.WriteLine("    scPollInputs(scEngine, nowMs);");
                source.WriteLine("}");
                source.WriteLine("const char* scEventName(ScEventId eventId) {");
                source.WriteLine("    switch (eventId) {");
                for (int i = 0; i < events.Length; i++)
                    source.WriteLine($"    case EVENT_{names[i]}: return \"{EscapeLabel(events[i].ToString())}\";");
                source.WriteLine("    default: return nullptr;");
                source.WriteLine("    }");
                source.WriteLine("}");
            }

            private static string EscapeLabel(string label)
            {
                // Telemetry uses one tab-separated line per event.
                return Regex.Replace(label ?? "", @"\p{Cc}", " ").Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("?", "\\?");
            }
        }
    }
}
