using System.Collections.Generic;

namespace PFC_Final
{
    public enum TargetBoard
    {
        Auto = 0,
        ArduinoAvr = 1,
        Esp32 = 2,
        Esp8266 = 3,
        Esp32S2,
        Esp32S3,
        Esp32C3,
        Esp32C6,
        Esp32H2,
        ArduinoGeneric,
        ArduinoUno,
        ArduinoMega2560
    }
    public enum TableCompressionMode { Auto = 0, None = 1, DeduplicatedMasks = 2, CsrDerived = 3 }
    public enum TriggerMode { Rising, Falling, LevelHigh, LevelLow }
    public enum PriorityPolicy { RoundRobin = 0, DeterministicPriority = 1, DynamicPolicy = 2 }
    public enum SupervisorReductionMode { None = 0, UltraDesReduce = 1, Auto = 2 }
    public enum BootPolicy { IgnoreUntilReleased = 0, EmitIfActive = 1, FaultIfActive = 2 }
    public enum ControllableRequestPolicy { Latched = 0, SingleCycle = 1 }

    public sealed class StateTimeoutRule
    {
        public int PlantIndex { get; set; }
        public string PlantName { get; set; }
        public string StateName { get; set; }
        public uint TimeoutMs { get; set; }
    }

    public class GeneratorOptions
    {
        public string OutputDirectory { get; set; } = "GeneratedSketch";
        /// <summary>Optional sketch name, with or without .ino. Defaults to the output folder name.</summary>
        public string SketchName { get; set; }

        /// <summary>Optional directory to use instead of the embedded templates.</summary>
        public string TemplatesDirectory { get; set; }
        public string TemplateDirectory
        {
            get => TemplatesDirectory;
            set => TemplatesDirectory = value;
        }

        public TargetBoard Target { get; set; } = TargetBoard.Auto;
        // The legacy void API emitted dense tables before compression was configurable.
        internal TableCompressionMode? ExplicitCompression { get; private set; }
        /// <summary>Defaults to Auto in Analyze and Generate. Set explicitly to opt into
        /// compression with the legacy ConvertDEStoINO overloads.</summary>
        public TableCompressionMode TableCompression
        {
            get => ExplicitCompression ?? TableCompressionMode.Auto;
            set => ExplicitCompression = value;
        }
        /// <summary>Maximum reachable joint states to analyze. Zero skips behavioral checks.</summary>
        public int MaxAnalysisStates { get; set; } = 50_000;
        public SupervisorReductionMode SupervisorReduction { get; set; } = SupervisorReductionMode.None;
        public bool EmitLabelComments { get; set; } = true;
        public bool EnableParallelLowering { get; set; } = true;
        public TriggerMode DefaultTriggerMode { get; set; } = TriggerMode.Rising;
        public BootPolicy DefaultBootPolicy { get; set; } = BootPolicy.IgnoreUntilReleased;
        public List<StateTimeoutRule> StateTimeoutRules { get; set; } = new List<StateTimeoutRule>();
        public ushort DefaultDebounceMs { get; set; } = 20;
        public byte MaxTransitionsPerCycle { get; set; } = 1;
        public ushort EventQueueCapacity { get; set; } = 16;
        public PriorityPolicy ControllablePriorityPolicy { get; set; } = PriorityPolicy.RoundRobin;
        public ControllableRequestPolicy ControllableRequestPolicy { get; set; } = ControllableRequestPolicy.Latched;
        public List<string> ControllablePriorityOrder { get; set; } = new List<string>();
        /// <summary>Keep legacy supervisor-local events. Set false to reject events no plant can execute.</summary>
        public bool AllowSupervisorOnlyEvents { get; set; } = true;

        public bool OverwriteUserFiles { get; set; } = false;
        public bool GeneratePlatformIoIni { get; set; } = true;
        public bool EnableEsp32FreeRtos { get; set; } = false;
        public byte Esp32TaskCore { get; set; } = 1;
        public bool EnableEsp32Watchdog { get; set; } = true;
        public bool EnableEsp32LightSleep { get; set; } = false;
        public bool EnableSerialTelemetry { get; set; } = false;
        public bool EnableMqttTelemetry { get; set; } = false;
        public bool EnableBleTelemetry { get; set; } = false;
        public bool EnableEspNowTelemetry { get; set; } = false;
    }
}
