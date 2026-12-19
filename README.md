# UltraDES → Arduino / ESP32

[Português](#português) · [English](#english)

## Português

O gerador converte plantas e supervisores determinísticos do [UltraDES](https://github.com/lacsed/UltraDES) em um projeto Arduino. O exemplo de [Program.cs](Program.cs) sintetiza o supervisor de duas máquinas com um buffer de uma posição.

### Gerar e compilar

1. Abra `PFC_Final.sln` no Visual Studio 2019/2022 com o pacote de desenvolvimento do .NET Framework 4.8. Restaure os pacotes NuGet (UltraDES 2.2.3) e compile. Os fontes também são compatíveis com C# 7.3 no .NET 8; o projeto fornecido tem como alvo o .NET Framework 4.8.
2. Execute `PFC_Final.exe`. O primeiro argumento opcional é a pasta de saída (padrão: `GeneratedSketch` no diretório de trabalho). O gerador procura `ScCore.h` em `TemplatesDirectory` e depois em `templates/` junto ao executável, no diretório de trabalho e até seis níveis acima de ambos.
3. Adapte `UserHooks.cpp` aos sensores e atuadores. Na pasta gerada, use `pio run -e uno`, `pio run -e megaatmega2560` ou `pio run -e esp32dev`. Na IDE Arduino, use uma pasta chamada `main` para corresponder a `main.ino`.

A chamada de dois argumentos continua válida. Para personalizar a geração, use a sobrecarga com [GeneratorOptions](GeneratorOptions.cs):

```csharp
// PFC_Final, System.Collections.Generic; planta e supervisor são listas de AFDs.
var options = new GeneratorOptions
{
    OutputDirectory = "GeneratedSketch",
    Target = TargetBoard.Auto,
    DefaultTriggerMode = TriggerMode.Rising,
    DefaultDebounceMs = 20,
    EventQueueCapacity = 16,
    MaxTransitionsPerCycle = 1,
    ControllablePriorityPolicy = PriorityPolicy.DeterministicPriority,
    ControllablePriorityOrder = new List<string> { "a2", "a1" }
};
INOGenerator.ConvertDEStoINO(planta, supervisor, options);
```

### Código do usuário e regeneração

**Edite `UserHooks.h` e `UserHooks.cpp`.** Por padrão, cada arquivo existente é preservado. Compare o novo `UserHooks.h.template` ou `UserHooks.cpp.template` com o seu arquivo e incorpore as mudanças de assinatura antes de recompilar. Revise os índices dos autômatos e estados se mudar o modelo. `platformio.ini` também é preservado; `GeneratePlatformIoIni = false` desativa a cópia. `OverwriteUserFiles = true` substitui os hooks e, se habilitado, o INI. Os demais arquivos gerados são regravados.

- Configure pinos em `scUserSetup`. Depois, `scModelInit()` lê os níveis iniciais e reinicia o motor. Os hooks padrão não acionam o hardware.
- Retorne o nível bruto em `userRead_B1()`, por exemplo `return scHalReadDigital(2);`. Cada evento não controlável tem um canal com debounce. `Rising` e `Falling` detectam bordas; `LevelHigh` e `LevelLow` repetem o evento a cada leitura ativa.
- Em `scPollInputs`, solicite eventos controláveis com `engine.requestControllable(EVENT_A1);`. A solicitação permanece até a execução ou o cancelamento. Use `userOnEnter_plant_0` e `userOnExit_plant_0` para ações de estado; o motor chama `userOnLoop_*` das plantas a cada ciclo.

### Arquitetura e correções de TCS

`ScGeneratedConfig.h` dimensiona o motor. `ScGeneratedModel.h/.cpp` exportam `scEngine`, IDs `EVENT_*`, nomes e transições. Cada alfabeto e cada linha de eventos habilitados usa `max(1, ceil(N/8))` bytes, com o evento zero no bit menos significativo. As tabelas usam `SC_PROGMEM` para economizar RAM no AVR. `ScHal.h` separa o hardware de `ScCore`. Use `Auto` para detectar a plataforma na compilação ou selecione `ArduinoAvr` ou `Esp32` para uma placa compatível.

Na composição paralela, só entram eventos presentes em pelo menos uma planta. Todas as plantas que conhecem o evento devem habilitá-lo. Cada supervisor modular restringe apenas o próprio alfabeto. O motor processa ocorrências não controláveis em FIFO, verifica a possibilidade na planta sem veto do supervisor e depois escolhe solicitações controláveis permitidas. O padrão `RoundRobin` continua após o último evento executado. `DeterministicPriority` usa os nomes originais em ordem de preferência e depois IDs crescentes. Monitore `scEngine.queueOverflowCount()` para detectar perdas.

### ESP32, interrupções e telemetria

`EnableEsp32FreeRtos` ativa a tarefa do motor (núcleo `Esp32TaskCore = 1`; use 0 em chips de núcleo único). O ambiente `esp32dev` fornecido também define `SC_ENABLE_ESP32_FREERTOS`; remova essa opção do INI para usar apenas o `loop()` quando a opção C# estiver desligada. O watchdog é solicitado por padrão; `EnableEsp32LightSleep` permite sono leve quando ocioso. Na ISR do ESP32 com a tarefa ativa, use `scPushEventFromIsr(EVENT_B1)` de `ScEsp32Runner.h` e verifique o retorno. No AVR use `scEngine.enqueueUncontrollableFromIsr(EVENT_B1)`. Não conte o mesmo sinal por interrupção e leitura periódica.

A telemetria começa desativada. Consulte as [opções de transporte](#telemetry--telemetria). A serial inicia a 115200 baud; para outras redes, configure o cliente e um transporte de vida útil estática em `scUserSetup`. O gerador não cria conexões nem credenciais.

## English

[Program.cs](Program.cs) synthesizes a supervisor for two machines sharing a one-slot buffer. The generator turns lists of [UltraDES](https://github.com/lacsed/UltraDES) deterministic plants and supervisors into an Arduino project.

### Build and generate

1. Open `PFC_Final.sln` in Visual Studio 2019/2022 with the .NET Framework 4.8 Developer Pack, restore NuGet packages (UltraDES 2.2.3), and build. The sources also support C# 7.3 on .NET 8; the included project targets .NET Framework 4.8.
2. Run `PFC_Final.exe` with an optional output directory as its first argument. The default is `GeneratedSketch` under the working directory. The generator looks for `ScCore.h` in `TemplatesDirectory`, then in `templates/` beside the executable, under the working directory and up to six parents above each.
3. Wire up `UserHooks.cpp`. In the generated directory run `pio run -e uno`, `pio run -e megaatmega2560` or `pio run -e esp32dev`. For the Arduino IDE, generate into a folder named `main` to match `main.ino`.

`INOGenerator.ConvertDEStoINO(plants, supervisors)` uses the defaults. Pass [GeneratorOptions](GeneratorOptions.cs) as a third argument to customize generation, as in the [example above](#gerar-e-compilar).

### Hooks and regeneration

**Keep your code in `UserHooks.h` and `UserHooks.cpp`.** Each existing file is preserved independently. Merge new signatures from `UserHooks.h.template` and `UserHooks.cpp.template` before rebuilding. Check automaton and state indices after model changes. Existing `platformio.ini` is also preserved; `GeneratePlatformIoIni = false` skips it. `OverwriteUserFiles = true` replaces the hooks and, if enabled, the INI. Other generated sources are refreshed on every run.

- Set up pins in `scUserSetup`. Then `scModelInit()` samples initial levels and resets the engine. The default hooks do not drive hardware.
- Return a raw level from `userRead_B1()`, e.g. `return scHalReadDigital(2);`. Each uncontrollable event has its own debounce channel. `Rising` (default) and `Falling` trigger on edges; `LevelHigh` and `LevelLow` repeat on every active poll. The default debounce interval is 20 ms.
- In `scPollInputs`, call `engine.requestControllable(EVENT_A1);` when needed. A request stays pending until fired or cleared. Put state actions in `userOnEnter_plant_0` and `userOnExit_plant_0`. The engine calls plant `userOnLoop_*` hooks each cycle.

### Architecture and supervisory control (TCS)

`ScGeneratedConfig.h` sets the dimensions. `ScGeneratedModel.h/.cpp` expose `scEngine`, `EVENT_*` IDs, names and transitions. Each alphabet and enabled-state row takes `max(1, ceil(N/8))` bytes, with event zero in the least significant bit. `SC_PROGMEM` places these tables in AVR flash. `ScHal.h` isolates hardware from `ScCore`. Use `TargetBoard.Auto` for compile-time detection, or match `ArduinoAvr` or `Esp32` to the build target.

Parallel composition requires at least one plant to know the event and every participating plant to enable it. Each modular supervisor restricts only its own alphabet. The engine processes uncontrollable occurrences FIFO, checking plant feasibility without a supervisor veto, then selects permitted controllable requests. `RoundRobin` resumes after the last selected event. `DeterministicPriority` uses original, case-sensitive event names, then ascending IDs for unlisted events. Defaults: 16 queue slots and one transition per cycle. Check `scEngine.queueOverflowCount()` for losses.

### ESP32 and interrupts

`EnableEsp32FreeRtos` enables the engine task (`Esp32TaskCore = 1`; use 0 on single-core chips). The supplied `esp32dev` environment also defines `SC_ENABLE_ESP32_FREERTOS`. Remove that INI flag to use only `loop()` with the C# option off. `EnableEsp32Watchdog` defaults to true; `EnableEsp32LightSleep` opts into idle light sleep. With the ESP32 task running, include `ScEsp32Runner.h` and check the return of `scPushEventFromIsr(EVENT_B1)` in the ISR. On AVR use `scEngine.enqueueUncontrollableFromIsr(EVENT_B1)`. Avoid polling and interrupting on the same signal.

### Telemetry / Telemetria

All transports are off by default. Serial starts at 115200 baud. For other transports, configure the connection and a persistent adapter in `scUserSetup`. No credentials or network connections are generated.

| GeneratorOptions | C++ | Transport / Transporte |
| --- | --- | --- |
| `EnableSerialTelemetry` | `SC_ENABLE_TELEMETRY_SERIAL` | `ScSerialTransport` |
| `EnableMqttTelemetry` | `SC_ENABLE_TELEMETRY_MQTT` | `ScMqttTransport` |
| `EnableBleTelemetry` | `SC_ENABLE_TELEMETRY_BLE` | `ScBleTransport` |
| `EnableEspNowTelemetry` | `SC_ENABLE_TELEMETRY_ESPNOW` | `ScEspNowTransport` |

```cpp
// UserHooks.cpp: #include "ScTelemetry.h"
// scUserSetup: one active transport / um transporte ativo
ScTelemetry::begin(transport, scEventName);
```

## License / Licença

MIT.



