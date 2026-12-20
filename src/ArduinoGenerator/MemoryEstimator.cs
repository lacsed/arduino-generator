using System;
using System.Linq;
using System.Text;

namespace PFC_Final
{
    internal static class MemoryEstimator
    {
        public static MemoryBudgetReport Budget(TargetBoard target)
        {
            var budget = new MemoryBudgetReport { Target = target };
            (budget.BoardName, budget.FlashBudgetBytes, budget.NearProgmemBudgetBytes,
                budget.RamBudgetBytes, budget.StackBudgetBytes) = target switch
            {
                TargetBoard.ArduinoAvr or TargetBoard.ArduinoUno => ("Arduino Uno", 32768, 32768, 2048, 512),
                TargetBoard.ArduinoMega2560 => ("Arduino Mega 2560", 262144, 65536, 8192, 1024),
                TargetBoard.Esp8266 => ("ESP8266", 1048576, 65536, 81920, 4096),
                TargetBoard.Esp32 or TargetBoard.Esp32S2 or TargetBoard.Esp32S3 or TargetBoard.Esp32C3
                    or TargetBoard.Esp32C6 or TargetBoard.Esp32H2 => (target.ToString().ToUpperInvariant(), 1310720, 1310720, 327680, 8192),
                _ => (target.ToString(), 262144, 262144, 32768, 2048)
            };
            return budget;
        }

        public static (long Dense, long Selected, long Csr, long Total) TableBytes(
            MachineTables table, LoweredModel model, int offsetWidth)
        {
            long dense = (long)table.StateCount * model.MaskWidth;
            long selected = table.Compression switch
            {
                TableCompressionMode.CsrDerived => 0,
                TableCompressionMode.DeduplicatedMasks => (long)table.UniqueRows.Count * model.MaskWidth + table.StateCount * model.StateWidth,
                _ => dense
            };
            long csr = (table.StateCount + 1L) * offsetWidth + Math.Max(1, table.Events.Count) * (model.EventWidth + model.StateWidth);
            return (dense, selected, csr, model.MaskWidth + selected + csr);
        }

        // Count actual SC_PROGMEM payloads, including shared ID widths and empty CSR sentinels.
        // Other initialized data and working storage are ABI estimates, not linker measurements.
        public static void Estimate(LoweredModel model, MachineTables[] machines)
        {
            var report = model.Report;
            var options = model.Options;
            int maskWidth = model.MaskWidth;
            int stateWidth = model.StateWidth;
            var memory = report.Memory;
            bool avr = memory.Target is TargetBoard.ArduinoAvr or TargetBoard.ArduinoUno or TargetBoard.ArduinoMega2560;
            int eventWidth = model.EventWidth;
            int offsetWidth = model.MaxTransitions <= byte.MaxValue ? 1 : 2;
            memory.NearProgmemBytes = 2L * maskWidth + model.TimeoutRules.Length * (avr ? 5L + stateWidth : 8L);
            for (int i = 0; i < machines.Length; i++)
            {
                var table = machines[i];
                var (dense, selected, csr, total) = TableBytes(table, model, offsetWidth);
                memory.Automata.Add(new AutomatonMemoryReport
                {
                    Id = table.Id, Name = table.Machine.Name, IsSupervisor = i >= report.PlantCount,
                    States = table.StateCount, Transitions = table.Events.Count,
                    DenseMaskBytes = dense, SelectedMaskBytes = selected, CsrBytes = csr,
                    TotalFlashBytes = total, SelectedCompression = table.Compression
                });
                memory.NearProgmemBytes += total;
                memory.FlashBytesSaved += dense - selected;
            }

            int pointer = avr ? 2 : 4;
            long Align(long bytes) => avr ? bytes : (bytes + 3) & ~3L;
            long mask = Align(maskWidth);
            long config = Align(5 * pointer + 7);
            long descriptors = machines.Length * Align(10 * pointer + 2 * stateWidth);
            long labelBytes = model.Events.Sum(e => 1L + Encoding.UTF8.GetByteCount(e.ToString()));
            long constants = descriptors + config + model.Priorities.Length * eventWidth + labelBytes;
            memory.EstimatedFlashBytes = memory.NearProgmemBytes + constants;
            memory.DenseFlashBytes = memory.EstimatedFlashBytes + memory.FlashBytesSaved;

            long ring = (options.EventQueueCapacity + 1L) * eventWidth;
            long queue = Align(4 + 2 * (options.EventQueueCapacity < 256 ? 1 : 2) + ring);
            // Two pointers, two size_t counts, config, queue, six masks, counters, cursor and flags.
            long engine = Align(4 * pointer + config + queue + 6 * mask + 12 + eventWidth + 7);
            long automata = machines.Length * Align(pointer + 4 + 2 * stateWidth + 1);
            long inputs = report.UncontrollableEventCount * Align(14);
            memory.EstimatedRamBytes = engine + automata + inputs + 2 * mask + (avr ? constants : 0);
            // selectControllable's candidate mask and intersectEnabled's two scratch masks,
            // plus an allowance for scalar locals, saved registers and nested calls.
            memory.EstimatedPeakStackBytes = 3 * mask + 32 * pointer;

            Check("MEM001", "Flash", memory.EstimatedFlashBytes, memory.FlashBudgetBytes);
            Check("MEM002", "near-PROGMEM", memory.NearProgmemBytes, memory.NearProgmemBudgetBytes);
            Check("MEM003", "RAM", memory.EstimatedRamBytes, memory.RamBudgetBytes);
            Check("MEM004", "peak stack", memory.EstimatedPeakStackBytes, memory.StackBudgetBytes);

            void Check(string code, string resource, long bytes, long limit)
            {
                if (bytes * 100 <= limit * 85) return;
                report.Diagnostics.Add(new GenerationDiagnostic
                {
                    Severity = bytes > limit ? DiagnosticSeverity.Error : DiagnosticSeverity.Warning,
                    Code = code,
                    Message = $"{memory.BoardName} {resource}: {bytes} bytes {(bytes > limit ? "exceed" : "approach")} the {limit}-byte budget."
                });
            }
        }

        // Estimates can invalidate a report, but only hard capacity limits prevent generation.
        public static Exception CheckCapacity(LoweredModel model)
        {
            var report = model.Report;
            var options = model.Options;
            var memory = report.Memory;
            if (memory.Target is not (TargetBoard.ArduinoAvr or TargetBoard.ArduinoUno or TargetBoard.ArduinoMega2560)) return null;
            int eventWidth = model.EventWidth;
            long ring = (options.EventQueueCapacity + 1L) * eventWidth;
            long ringLimit = memory.RamBudgetBytes / 2;
            if (ring > ringLimit)
            {
                var error = new ArgumentOutOfRangeException(nameof(options.EventQueueCapacity),
                    $"AVR queue capacity cannot exceed {ringLimit / eventWidth - 1} with {eventWidth}-byte event IDs.");
                report.Diagnostics.Add(new GenerationDiagnostic { Severity = DiagnosticSeverity.Error, Code = "MODEL002", Message = error.Message });
                return error;
            }
            var large = memory.Automata.FirstOrDefault(a => a.SelectedMaskBytes > ushort.MaxValue);
            if (large != null)
            {
                string name = large.Id + (model.LegacyDense ? "_enabledByState" : "_enabled");
                return new InvalidOperationException($"AVR {name} needs {large.SelectedMaskBytes} bytes; the 16-bit limit is 65535 bytes.");
            }
            if (memory.NearProgmemBytes > 65536)
                return new InvalidOperationException($"AVR near-PROGMEM tables need {memory.NearProgmemBytes} bytes; the 16-bit limit is 65536 bytes.");
            return null;
        }
    }
}
