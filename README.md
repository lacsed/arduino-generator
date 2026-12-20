# UltraDES → Arduino, ESP8266 e ESP32

O ArduinoGenerator converte plantas e supervisores determinísticos do [UltraDES](https://github.com/lacsed/UltraDES) em um projeto C++ para AVR, ESP8266, ESP32 ou outras placas com o framework Arduino. A mesma pasta gerada funciona na **Arduino IDE** e no **PlatformIO**.

## Gerar o primeiro projeto

Instale o [SDK do .NET 8](https://dotnet.microsoft.com/download/dotnet/8.0) e execute na raiz do repositório:

```bash
dotnet run --project samples/ArduinoGenerator.Sample -- MinhaFabrica
```

O [exemplo](samples/ArduinoGenerator.Sample/Program.cs) sintetiza um supervisor para duas máquinas que compartilham um buffer de uma posição. O argumento após `--` define a pasta de saída. Sem ele, o exemplo usa `GeneratedSketch`.

Antes de gravar o firmware, configure os pinos, sensores e atuadores em `MinhaFabrica/UserHooks.cpp`. Os hooks padrão não acionam o hardware.

### Arduino IDE

1. Instale o pacote da placa no Gerenciador de Placas: **Arduino AVR Boards** para Uno ou Mega 2560, **esp8266** para ESP8266, **esp32** da Espressif para a família ESP32 ou o pacote do fabricante para outras placas. O ESP32-C6 e o ESP32-H2 exigem Arduino-ESP32 3.x.
2. Abra `MinhaFabrica/MinhaFabrica.ino` diretamente. A IDE exige o padrão `<Folder>/<Folder>.ino`. Use um nome de pasta simples, sem espaços ou acentos, e mantenha `SketchName` igual ao nome da pasta ou deixe a opção em branco.
3. Selecione a placa e a porta. Clique em **Verificar** para compilar e em **Carregar** para gravar.

### Plataformas e ambientes do PlatformIO

Com `TargetBoard.Auto` (padrão), o gerador não define nenhuma macro `SC_TARGET_*`. [ScPlatform.h](templates/ScPlatform.h) reconhece a placa pelas definições do compilador, do SDK ou do ambiente do PlatformIO. Sem uma placa reconhecida, usa a camada Arduino genérica se `ARDUINO` estiver definido; caso contrário, usa a simulação no computador (`SC_PLATFORM_HOST`).

Para fixar o alvo, use `Target = TargetBoard.Esp32C3`, por exemplo. A macro correspondente vai para `ScGeneratedConfig.h`. Escolha uma placa compatível na IDE ou no PlatformIO: a opção C# não troca o compilador nem seleciona o ambiente de compilação.

| Plataforma | `TargetBoard` | Macro gerada | Ambiente do PlatformIO (`-e`) |
| --- | --- | --- | --- |
| Arduino AVR | `ArduinoAvr` | `SC_TARGET_AVR` | `uno`, `megaatmega2560` |
| ESP8266 (D1 mini) | `Esp8266` | `SC_TARGET_ESP8266` | `esp8266` |
| ESP32 clássico | `Esp32` | `SC_TARGET_ESP32` | `esp32dev` |
| ESP32-S2 | `Esp32S2` | `SC_TARGET_ESP32_S2` | `esp32-s2-saola-1` |
| ESP32-S3 | `Esp32S3` | `SC_TARGET_ESP32_S3` | `esp32-s3-devkitc-1` |
| ESP32-C3 | `Esp32C3` | `SC_TARGET_ESP32_C3` | `esp32-c3-devkitm-1` |
| ESP32-C6 | `Esp32C6` | `SC_TARGET_ESP32_C6` | `esp32-c6-devkitc-1` |
| ESP32-H2 | `Esp32H2` | `SC_TARGET_ESP32_H2` | `esp32-h2-devkitm-1` |
| Arduino genérico | `ArduinoGeneric` | `SC_TARGET_ARDUINO_GENERIC` | Crie um ambiente para a sua placa. |

O [platformio.ini gerado](templates/platformio.ini.template) usa C++17 e `src_dir = .`, sem subpasta `src/`. O ambiente `esp32dev` usa a macro equivalente `SC_TARGET_ESP32_CLASSIC`. Os ambientes C6 e H2 usam a distribuição **pioarduino** para obter o Arduino-ESP32 3.x. Para uma placa genérica, adicione uma seção `[env:minha_placa]` com `platform` e `board` do fabricante; ela herda `framework = arduino` e as opções de C++17 de `[env]`.

Com o PlatformIO Core instalado, execute o comando da sua placa:

```bash
cd MinhaFabrica
pio run -e uno                # Arduino Uno
pio run -e esp8266            # D1 mini
pio run -e esp32-c3-devkitm-1 # ESP32-C3
```

Para gravar, acrescente `-t upload` ao comando escolhido, por exemplo, `pio run -e uno -t upload`.

## Linha de comando (ArduinoGenerator.Cli)

Use a CLI para analisar ou gerar um projeto a partir de arquivos JSON do UltraDES. Para exportar os autômatos em C#, use `DeterministicFiniteAutomaton.ToJsonFile("planta.json", planta)` e `DeterministicFiniteAutomaton.ToJsonFile("supervisor.json", supervisor)`. Cada arquivo pode conter vários autômatos. Repita `--plant` ou `--supervisor` para carregar mais arquivos, na ordem informada. É preciso fornecer pelo menos uma planta.

Na raiz do repositório, compile a solução e execute a DLL:

```bash
dotnet build ArduinoGenerator.sln --configuration Release
cli=src/ArduinoGenerator.Cli/bin/Release/net8.0/ArduinoGenerator.Cli.dll
dotnet "$cli" --help
dotnet "$cli" analyze --plant planta.json --supervisor supervisor.json --reduce auto --report json
dotnet "$cli" generate --plant planta.json --supervisor supervisor.json --dry-run --target uno --compression csr
dotnet "$cli" generate --plant planta.json --supervisor supervisor.json --out MinhaFabrica --target esp32 --compression auto
```

`analyze` e `generate --dry-run` executam apenas `INOGenerator.Analyze`, sem criar a pasta de saída. `generate` verifica o relatório antes de gravar. O formato padrão é `--report text`; com `--report json`, a saída padrão contém somente o `GenerationReport`, com os nomes das propriedades C# e os valores das enumerações em texto.

- `--target`: `auto` (padrão), `uno`, `mega`, `avr`, `esp8266`, `esp32`, `esp32s2`, `esp32s3`, `esp32c3`, `esp32c6`, `esp32h2` ou `generic`. Use `uno` ou `mega` para estimar a memória da placa específica; `avr` usa o orçamento do Uno.
- `--compression`: `auto` (padrão), `none`, `dedup` ou `csr`. `--no-parallel` desativa a construção paralela das tabelas.
- `--reduce <none|ultrades|auto>`: desativa a redução (padrão `none`) ou tenta reduzir cada supervisor. O relatório em texto mostra os estados, as transições e a economia estimada de Flash; no JSON, consulte `SupervisorReductions`.
- `--max-analysis-states <n>`: limita a exploração a 50.000 estados conjuntos por padrão. Use `0` para avaliar a estrutura e a memória sem verificar o comportamento.
- Somente em `generate`: `--out <pasta>` (padrão `GeneratedSketch`), `--sketch-name <nome>` (padrão: nome da pasta), `--no-label-comments` e `--overwrite-user-files`. Esta última opção substitui os hooks do usuário e o `platformio.ini`.

O código de saída é `0` para sucesso, inclusive com avisos, `1` para erros no relatório e `2` para falhas de argumentos, leitura ou gravação. Com `--strict`, qualquer aviso ou violação também retorna `1` e impede a geração. O veto de um evento não controlável (`TCS001`) já é erro sem `--strict`.

### Manifesto JSON

Como alternativa a `--plant` e `--supervisor`, salve um `manifest.json`:

```json
{
  "plants": ["planta.json"],
  "supervisors": ["supervisor.json"],
  "target": "esp32",
  "out": "MinhaFabrica",
  "compression": "auto",
  "reduce": "auto",
  "sketchName": "MinhaFabrica"
}
```

```bash
dotnet "$cli" analyze --manifest manifest.json --strict
dotnet "$cli" generate --manifest manifest.json
```

Só as listas `plants` e `supervisors` são obrigatórias. Use `"supervisors": []` se não houver supervisor. Caminhos relativos no manifesto, inclusive `out`, partem da pasta do manifesto. As opções explícitas da CLI prevalecem sobre o manifesto; caminhos passados na linha de comando partem do diretório de trabalho.

## Estrutura da solução

A solução usa projetos no formato SDK do .NET 8 (`net8.0`).

| Caminho | Conteúdo |
| --- | --- |
| [ArduinoGenerator.sln](ArduinoGenerator.sln) | Solução para compilar os projetos .NET e executar os testes incluídos nela. |
| [src/ArduinoGenerator/](src/ArduinoGenerator/) | Biblioteca pronta para empacotamento NuGet como `UltraDES.ArduinoGenerator`, com os templates C++ incorporados ao assembly. |
| [src/ArduinoGenerator.Cli/](src/ArduinoGenerator.Cli/) | Executável .NET 8 para analisar modelos UltraDES e gerar sketches a partir de JSON. |
| [samples/ArduinoGenerator.Sample/](samples/ArduinoGenerator.Sample/) | Aplicação de console que gera o projeto de exemplo. |
| [tests/ArduinoGenerator.Tests/](tests/ArduinoGenerator.Tests/) | Testes xUnit do gerador, incluindo a execução dos sketches no host e com simulações das placas. |
| [tests/cpp/](tests/cpp/) | Testes nativos do motor no computador (host) e testes com mocks de AVR e ESP32. |
| [templates/](templates/) | Fontes do motor C++, sketch base e configuração do PlatformIO incorporados à biblioteca durante a compilação. |

## API C#

O namespace continua sendo `PFC_Final`. Os métodos recebem `plants` e `supervisors` como listas de `UltraDES.DeterministicFiniteAutomaton`. A chamada original usa os valores padrão:

```csharp
INOGenerator.ConvertDEStoINO(plants, supervisors);
```

Para personalizar a geração, passe um terceiro argumento. Neste exemplo, se as duas solicitações estiverem habilitadas, o motor prioriza `a2`:

```csharp
using System.Collections.Generic;
using PFC_Final;

// plants e supervisors já contêm os autômatos do modelo.
var options = new GeneratorOptions
{
    OutputDirectory = "MinhaFabrica",
    Target = TargetBoard.Auto,
    ControllablePriorityPolicy = PriorityPolicy.DeterministicPriority,
    ControllablePriorityOrder = new List<string> { "a2", "a1" }
};

INOGenerator.ConvertDEStoINO(plants, supervisors, options);
```

### Análise e relatório de geração

`INOGenerator.Analyze` não lê templates nem grava arquivos. Use o [GenerationReport](src/ArduinoGenerator/GenerationReport.cs) para decidir se deve gerar o sketch:

```csharp
GenerationReport report = INOGenerator.Analyze(plants, supervisors, options);
foreach (var diagnostic in report.Diagnostics)
    Console.WriteLine($"{diagnostic.Severity} {diagnostic.Code}: {diagnostic.Message}");

if (report.IsValid)
{
    GenerationResult result = INOGenerator.Generate(plants, supervisors, options);
    Console.WriteLine($"{result.WrittenFiles.Count} arquivos em {result.OutputDirectory}");
}
```

`IsValid` indica ausência de erros, não ausência de avisos. `Analysis` informa os estados conjuntos explorados, a controlabilidade, o não bloqueio e a ausência de impasses, ciclos não controláveis e conflitos modulares. Cada verificação pode retornar `Verified`, `Violated`, `Inconclusive` ou `Skipped`. Quando `StateBoundReached` é verdadeiro, a exploração ficou incompleta. Consulte `Diagnostics` e, quando disponível, a sequência de eventos em `CounterexampleTrace`.

`Memory` compara as estimativas de Flash, near-PROGMEM, RAM e pico da pilha com os orçamentos do alvo. `Automata` detalha as tabelas de cada autômato; `FlashBytesSaved` compara o total com a representação densa. Confirme o uso real de memória na compilação do firmware. `Generate` também retorna o relatório em `result.Report`. Chamado diretamente, pode gravar mesmo com violações comportamentais ou estimativas acima do orçamento; erros estruturais e limites rígidos de capacidade geram exceções.

### Redução de supervisores

Defina `options.SupervisorReduction = SupervisorReductionMode.Auto` antes de chamar `Analyze` ou `Generate`. O padrão `None` mantém os supervisores originais. Tanto `UltraDesReduce` (`--reduce ultrades`) quanto `Auto` (`--reduce auto`) tentam `ReduceSupervisor` do UltraDES com as plantas que compartilham eventos com o supervisor. O gerador também avalia `Minimal`, inclusive se a composição for grande demais ou o redutor falhar.

Para aceitar uma versão menor em estados ou em Flash, o gerador percorre em largura os estados conjuntos das plantas, do supervisor original e do candidato. Em cada estado alcançável, os dois devem permitir os mesmos eventos controláveis possíveis na planta e acompanhar os eventos não controláveis. Se a busca não terminar dentro de `MaxAnalysisStates`, inclusive quando o limite for `0`, a redução não é aplicada.

Cada entrada de `report.SupervisorReductions` indica se houve substituição (`Applied`), os tamanhos antes e depois e a economia estimada das tabelas (`FlashBytesSaved`). `RED001` indica redução verificada; `RED002` explica por que o original foi mantido. A verificação compara as decisões de controle, não os IDs dos estados: revise os hooks que consultam `supervisorState()` após uma redução.

### Compressão em Flash e geração de tabelas

As transições sempre usam CSR. `TableCompression` define como representar os eventos habilitados em cada estado:

| CLI | `TableCompressionMode` | Representação |
| --- | --- | --- |
| `auto` | `Auto` | Escolhe por autômato conforme a densidade das transições e o tamanho das máscaras. |
| `none` | `None` | Grava uma máscara por estado. |
| `dedup` | `DeduplicatedMasks` | Compartilha máscaras idênticas e grava um índice por estado. |
| `csr` | `CsrDerived` | Deriva os eventos habilitados das transições CSR em execução, sem gravar máscaras por estado. |

`Analyze` e `Generate` usam `Auto` por padrão. Por compatibilidade, `ConvertDEStoINO` mantém as máscaras densas se `TableCompression` não for definida explicitamente.

O gerador fixa a ordem dos eventos e dos autômatos antes de construir as tabelas em paralelo (*parallel lowering*). A emissão de `ScGeneratedModel.cpp` é incremental (*streaming*): as tabelas são escritas diretamente no fluxo de saída, sem montar todo o fonte em uma única string. Para modelos grandes, `--no-label-comments` reduz o texto gerado sem alterar as transições.

### Referência de [GeneratorOptions](src/ArduinoGenerator/GeneratorOptions.cs)

| Propriedade | Padrão | Efeito |
| --- | --- | --- |
| `OutputDirectory` | `"GeneratedSketch"` | Pasta de saída. Caminhos relativos partem do diretório de trabalho. |
| `SketchName` | Nome da pasta | Nome do sketch, com ou sem `.ino`. O gerador normaliza o nome para um identificador C++. |
| `TemplateDirectory` / `TemplatesDirectory` | `null` | Dois nomes para a mesma opção. Se informada, a pasta substitui os templates incorporados e deve conter todos os arquivos necessários. |
| `Target` | `Auto` | Detecta a plataforma na compilação do firmware ou define o alvo conforme a tabela de plataformas. |
| `TableCompression` | `Auto` | Seleciona a representação das máscaras por estado em `Analyze` e `Generate`. |
| `SupervisorReduction` | `None` | `UltraDesReduce` e `Auto` tentam uma redução com verificação de equivalência de controle. |
| `MaxAnalysisStates` | `50000` | Limite de estados conjuntos; `0` desativa a análise comportamental. |
| `EnableParallelLowering` | `true` | Constrói as tabelas dos autômatos em paralelo. |
| `EmitLabelComments` | `true` | Inclui comentários com rótulos de estados e nomes de autômatos. |
| `AllowSupervisorOnlyEvents` | `true` | Aceita eventos exclusivos de supervisores; `false` rejeita esses eventos na validação. |
| `DefaultTriggerMode` | `Rising` | `Rising` e `Falling` detectam bordas de subida e descida. `LevelHigh` e `LevelLow` repetem o evento a cada leitura no nível ativo. |
| `DefaultDebounceMs` | `20` | Tempo de estabilização da entrada, em milissegundos. |
| `DefaultBootPolicy` | `IgnoreUntilReleased` | Define como tratar entradas já ativas na partida. |
| `StateTimeoutRules` | Lista vazia | Limites de permanência nos estados das plantas, em milissegundos. |
| `MaxTransitionsPerCycle` | `1` | Limite de transições por ciclo do motor. Com `0`, o limite é 255. |
| `EventQueueCapacity` | `16` | Capacidade da fila FIFO de eventos não controláveis. Mínimo: 1. |
| `ControllablePriorityPolicy` | `RoundRobin` | Alterna a prioridade após cada seleção. `DeterministicPriority` usa uma ordem fixa; `DynamicPolicy` consulta um hook. |
| `ControllableRequestPolicy` | `Latched` | Mantém solicitações pendentes; `SingleCycle` as descarta no fim do ciclo. |
| `ControllablePriorityOrder` | Lista vazia | Nomes originais dos eventos controláveis, em ordem de preferência, com distinção entre maiúsculas e minúsculas. Os demais seguem por ID crescente. |
| `OverwriteUserFiles` | `false` | Se ativada, substitui os hooks e, se a geração do INI estiver habilitada, o `platformio.ini`. |
| `GeneratePlatformIoIni` | `true` | Gera `platformio.ini`. Desativar a opção não remove um arquivo existente. |
| `EnableEsp32FreeRtos` | `false` | Executa o motor em uma tarefa do FreeRTOS no ESP32. Os ambientes ESP32 do PlatformIO também ativam essa opção. |
| `Esp32TaskCore` | `1` | Núcleo da tarefa (0 ou 1). Use 0 em chips de núcleo único. |
| `EnableEsp32Watchdog` | `true` | Solicita o watchdog para a tarefa do motor no ESP32. |
| `EnableEsp32LightSleep` | `false` | Permite sono leve (light sleep) durante a ociosidade no ESP32. |
| `EnableSerialTelemetry` | `false` | Telemetria serial a 115200 baud (`ScSerialTransport`). |
| `EnableMqttTelemetry` | `false` | Telemetria por MQTT (`ScMqttTransport`). |
| `EnableBleTelemetry` | `false` | Telemetria por BLE (`ScBleTransport`). |
| `EnableEspNowTelemetry` | `false` | Telemetria por ESP-NOW (`ScEspNowTransport`). |

## Código do usuário e regeneração

**Edite `UserHooks.h` e `UserHooks.cpp`.** Por padrão, cada arquivo existente é preservado. Compare o novo `UserHooks.h.template` ou `UserHooks.cpp.template` com o seu arquivo e incorpore as mudanças de assinatura antes de recompilar. Revise os índices dos autômatos e estados se mudar o modelo. `platformio.ini` também é preservado; `GeneratePlatformIoIni = false` desativa a cópia. `OverwriteUserFiles = true` substitui os hooks e, se habilitado, o INI. Os demais arquivos gerados são regravados.

- Configure pinos em `scUserSetup`. Depois, `scModelInit()` lê os níveis iniciais e reinicia o motor. Os hooks padrão não acionam o hardware.
- Retorne o nível bruto em `userRead_B1()`, por exemplo `return scHalReadDigital(2);`. Cada evento não controlável tem um canal com debounce. `Rising` e `Falling` detectam bordas; `LevelHigh` e `LevelLow` repetem o evento a cada leitura ativa.
- Em `scPollInputs`, solicite eventos controláveis com `engine.requestControllable(EVENT_A1);`. Por padrão, a solicitação permanece até a execução ou o cancelamento. Use `userOnEnter_plant_0` e `userOnExit_plant_0` para ações de estado; o motor chama `userOnLoop_*` das plantas a cada ciclo.

### Escolha dinâmica de eventos (`DynamicPolicy`)

Com `ControllablePriorityPolicy = PriorityPolicy.DynamicPolicy`, o gerador conecta a função de escolha (`chooseFn`) ao hook abaixo em `UserHooks.cpp`. A máscara contém apenas eventos controláveis solicitados e habilitados. A implementação padrão escolhe o menor ID disponível:

```cpp
ScEventId scUserChooseControllable(const ScEventMask& candidates, const ScEngine& engine, uint32_t nowMs) {
    (void)engine; (void)nowMs;
    size_t index;
    return scMaskFindNextSetBit(candidates, 0, index) ? static_cast<ScEventId>(index) : SC_INVALID_EVENT;
}
```

Na sua implementação de `choose()`, consulte `engine.plantState(i)`, `engine.supervisorState(i)` ou `nowMs` para decidir. Retorne `SC_INVALID_EVENT` para não emitir um comando nessa decisão. Outro ID fora da máscara incrementa `invalidPolicyPickCount()` e o motor escolhe o menor ID candidato.

### Segurança em robótica móvel

Por exemplo, para exigir um comando novo a cada ciclo e detectar falta de progresso no estado `EmMovimento` da planta `Base`:

```csharp
options.DefaultBootPolicy = BootPolicy.FaultIfActive;
options.ControllableRequestPolicy = ControllableRequestPolicy.SingleCycle;
options.StateTimeoutRules.Add(new StateTimeoutRule
{
    PlantName = "Base", StateName = "EmMovimento", TimeoutMs = 1500
});
```

- **Partida:** `scModelInit()` lê as entradas depois de `scUserSetup`. O nível ativo é alto em `Rising` e `LevelHigh`, baixo em `Falling` e `LevelLow`. `BootPolicy.IgnoreUntilReleased` aguarda a liberação; `EmitIfActive` deixa o evento pendente; `FaultIfActive` desarma o motor com `SC_SAFE_BOOT_UNSAFE` se alguma entrada estiver ativa.
- **Comandos:** com `SingleCycle`, renove a solicitação em `scPollInputs` enquanto o comando continuar válido. O motor descarta as solicitações restantes ao fim de `step()`, mesmo se só processar entradas. Com `Latched`, use `clearControllableRequest(id)` ou `clearAllControllableRequests()` para cancelar.
- **Tempo no estado:** use `PlantIndex` (a partir de zero) ou `PlantName` (tem precedência) e o `StateName` exato. Nomes desconhecidos ou ambíguos e índices inválidos geram erro em `Analyze` e `ArgumentException` em `Generate`. A entrada no estado, inclusive por autolaço, reinicia o prazo. Ao atingir `TimeoutMs`, o motor sinaliza `SC_SAFE_STATE_TIMEOUT`. Sem regras, não há tabela de temporização em Flash.
- **Saídas seguras:** implemente `void scUserOnSafeOutputs(ScSafeReason reason)` para desabilitar os acionamentos físicos. Ao atualizar um projeto, adapte também a declaração antiga sem argumento. `scEngine.disarm()` cancela solicitações e chama o hook com `SC_SAFE_MANUAL_DISARM`; `triggerEmergencyStop()` faz o mesmo com `SC_SAFE_EMERGENCY_STOP`. O hook padrão não aciona pinos nem substitui um circuito físico de parada de emergência.
- **Retomada:** consulte `isArmed()`, `isSupervisorFaulted()` e `lastSafeReason()`. O desarme impede comandos, mas o motor continua processando entradas e chamando os hooks das plantas. Falhas de tempo e de sincronismo (`SC_SAFE_SUPERVISOR_DESYNC`) também bloqueiam comandos. Corrija a causa, descarte comandos antigos e use `clearFault()` para limpar a falha. Se o motor estiver desarmado, chame `arm()` somente após confirmar condições seguras.

## Motor de controle supervisório

`ScGeneratedConfig.h` dimensiona o motor. `ScGeneratedModel.h/.cpp` exportam `scEngine`, IDs `EVENT_*` e nomes. Cada planta e supervisor tem três tabelas de transições em Flash, no formato **CSR** (linhas esparsas comprimidas). O descritor aponta para as tabelas e usa `transitionFn = nullptr`, sem gerar um `switch` por estado.

- `csrOffsets` tem uma entrada por estado e uma sentinela final. As transições do estado `s` vão de `csrOffsets[s]` até `csrOffsets[s + 1]`, sem incluir o limite superior. Limites iguais indicam uma linha vazia.
- `csrEvents` contém os IDs dos eventos em ordem crescente dentro de cada linha. `csrTargets` contém os estados de destino nas mesmas posições. O motor faz busca linear em linhas de até oito transições e busca binária nas demais.
- `SC_MAX_TRANSITIONS` é o maior número de transições de um único autômato. Até 255, `ScTransitionOffset` ocupa 8 bits; de 256 a 65.535, ocupa 16 bits. Esse valor não é o limite de execuções por ciclo (`SC_MAX_TRANSITIONS_PER_CYCLE`).

Cada máscara gravada em Flash (alfabeto, eventos habilitados, controláveis ou não controláveis) usa `SC_EVENT_BYTES = max(1, ceil(SC_NUM_EVENTS / 8))` bytes. O evento 0 ocupa o bit menos significativo do primeiro byte. Na RAM, `ScEventMask` usa bytes (`uint8_t`) no AVR e palavras de 32 bits (`uint32_t`) quando `SC_ARCH_32BIT` está ativo, inclusive no ESP8266 e no ESP32. `scMaskFromProgmem` monta as palavras a partir dos bytes e zera o espaço restante na última palavra. Por exemplo, com 33 eventos são cinco bytes em Flash e duas palavras de 32 bits na RAM do ESP32.

Na composição paralela, só entram eventos presentes em pelo menos uma planta. Todas as plantas que conhecem o evento devem habilitá-lo. Cada supervisor modular restringe apenas o próprio alfabeto. O motor processa ocorrências não controláveis em FIFO, verifica a possibilidade na planta sem veto do supervisor e depois escolhe solicitações controláveis permitidas. O padrão `RoundRobin` continua após o último evento executado. `DeterministicPriority` usa os nomes originais em ordem de preferência e depois IDs crescentes. Monitore `scEngine.queueOverflowCount()` para detectar perdas.

## Recursos da plataforma, interrupções e telemetria

`ScHal.h` seleciona a camada de hardware. Nos hooks, use `#if SC_HAS_WIFI`, por exemplo, em vez de `#ifdef SC_HAS_WIFI`: [ScPlatform.h](templates/ScPlatform.h) define os indicadores mesmo quando valem `0`. As macros `SC_PLATFORM_*` identificam a plataforma; `SC_PLATFORM_ESP32` abrange toda a família e `SC_PLATFORM_ESP32_CLASSIC` identifica o modelo clássico.

| Macros | O que indicam |
| --- | --- |
| `SC_ARCH_32BIT`, `SC_HAS_PROGMEM` | Largura das operações de máscara e necessidade de acesso especial à Flash. No AVR e no ESP8266, `SC_PROGMEM`, `SC_READ_BYTE`, `SC_READ_WORD` e `SC_READ_DWORD` usam a API de memória de programa. Nos demais alvos, a leitura é direta. |
| `SC_HAS_FREERTOS`, `SC_CPU_CORES`, `SC_IS_RISCV` | Disponibilidade do FreeRTOS, número de núcleos e arquitetura RISC-V. S2, C3, C6 e H2 usam um núcleo; C3, C6 e H2 usam RISC-V. |
| `SC_HAS_WIFI`, `SC_HAS_BLE`, `SC_HAS_ESPNOW` | Recursos de rádio disponíveis conforme o alvo e a configuração do SDK. O H2 não tem Wi-Fi nem ESP-NOW. S2 e ESP8266 não têm BLE. O compilador rejeita MQTT sem Wi-Fi, BLE sem Bluetooth LE e ESP-NOW sem suporte ao protocolo. |
| `SC_HAS_USB_CDC`, `SC_HAS_PSRAM` | USB CDC habilitado na inicialização e indicação de PSRAM pela placa ou pelo SDK. Por padrão, `SC_AVOID_SLEEP_WITH_USB_CDC` evita o sono leve com USB CDC ativo. |

`EnableEsp32FreeRtos` ativa a tarefa do motor (núcleo `Esp32TaskCore = 1` por padrão, ajustado para 0 em chips de núcleo único). Todos os ambientes ESP32 fornecidos definem `SC_ENABLE_ESP32_FREERTOS`; para usar apenas o `loop()`, remova a opção do ambiente e deixe a opção C# desligada. O watchdog é solicitado por padrão; `EnableEsp32LightSleep` permite sono leve quando ocioso. Na ISR do ESP32 com a tarefa ativa, use `scPushEventFromIsr(EVENT_B1)` de `ScEsp32Runner.h` e verifique o retorno. No AVR use `scEngine.enqueueUncontrollableFromIsr(EVENT_B1)`. Não conte o mesmo sinal por interrupção e leitura periódica.

Para MQTT, BLE ou ESP-NOW, inclua `ScTelemetry.h` em `UserHooks.cpp`. Em `scUserSetup`, configure a conexão e registre um transporte de duração estática com `ScTelemetry::begin(transport, scEventName)`. Apenas um transporte fica ativo por vez. O gerador não cria conexões nem credenciais.

## Compilação e testes

Na raiz do repositório, com o SDK do .NET 8, Bash e `g++` com suporte a C++17, execute os mesmos comandos do [fluxo de CI](.github/workflows/ci.yml):

```bash
dotnet build ArduinoGenerator.sln --configuration Release
dotnet test ArduinoGenerator.sln --configuration Release --no-build --filter FullyQualifiedName~CliTests
dotnet test ArduinoGenerator.sln --configuration Release --no-build --filter 'FullyQualifiedName!~CliTests' --verbosity normal
bash tests/cpp/run_tests.sh
```

Compile a solução inteira antes dos testes: [CliTests](tests/ArduinoGenerator.Tests/CliTests.cs) exporta modelos com o UltraDES, executa a DLL da CLI em outro processo e verifica os relatórios, os códigos de saída e os arquivos gerados. O segundo filtro executa os demais testes xUnit, incluindo a compilação e execução dos sketches com `g++` no host e com mocks de AVR, ESP8266, todas as variantes ESP32 da tabela e Arduino genérico. O script C++ testa o motor separadamente. Nenhuma etapa exige placas físicas.

O GitHub Actions executa essas etapas em `ubuntu-latest` a cada push em `main` ou `feat/**` e em pull requests.

## Licença

MIT.
