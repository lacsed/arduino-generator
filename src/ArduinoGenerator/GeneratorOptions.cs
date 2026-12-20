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
        ArduinoGeneric
    }
    public enum TriggerMode { Rising, Falling, LevelHigh, LevelLow }
    public enum PriorityPolicy { RoundRobin, DeterministicPriority }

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
        public TriggerMode DefaultTriggerMode { get; set; } = TriggerMode.Rising;
        public ushort DefaultDebounceMs { get; set; } = 20;
        public byte MaxTransitionsPerCycle { get; set; } = 1;
        public ushort EventQueueCapacity { get; set; } = 16;
        public PriorityPolicy ControllablePriorityPolicy { get; set; } = PriorityPolicy.RoundRobin;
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
