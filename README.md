# UltraDES → Arduino / ESP32

O ArduinoGenerator converte plantas e supervisores determinísticos do [UltraDES](https://github.com/lacsed/UltraDES) em um projeto C++ para Arduino AVR ou ESP32. A mesma pasta gerada funciona na **Arduino IDE** e no **PlatformIO**.

## Gerar o primeiro projeto

Instale o [SDK do .NET 8](https://dotnet.microsoft.com/download/dotnet/8.0) e execute na raiz do repositório:

```bash
dotnet run --project samples/ArduinoGenerator.Sample -- MinhaFabrica
```

O [exemplo](samples/ArduinoGenerator.Sample/Program.cs) sintetiza um supervisor para duas máquinas que compartilham um buffer de uma posição. O argumento após `--` define a pasta de saída. Sem ele, o exemplo usa `GeneratedSketch`.

Antes de gravar o firmware, configure os pinos, sensores e atuadores em `MinhaFabrica/UserHooks.cpp`. Os hooks padrão não acionam o hardware.

### Arduino IDE

1. Instale o pacote da placa no Gerenciador de Placas: **Arduino AVR Boards** para Uno ou Mega 2560, ou **esp32** da Espressif para ESP32.
2. Abra `MinhaFabrica/MinhaFabrica.ino` diretamente. A IDE exige o padrão `<Folder>/<Folder>.ino`. Use um nome de pasta simples, sem espaços ou acentos, e mantenha `SketchName` igual ao nome da pasta ou deixe a opção em branco.
3. Selecione a placa e a porta. Clique em **Verificar** para compilar e em **Carregar** para gravar.

### PlatformIO

Abra a pasta que contém o `platformio.ini` gerado. O arquivo define `src_dir = .`, portanto não é preciso mover os fontes para uma subpasta `src/`. Com o PlatformIO Core instalado, execute o comando da sua placa:

```bash
cd MinhaFabrica
pio run -e uno             # Arduino Uno
pio run -e megaatmega2560  # Arduino Mega 2560
pio run -e esp32dev        # ESP32 Dev Module
```

Para gravar, acrescente `-t upload` ao comando escolhido, por exemplo, `pio run -e uno -t upload`.

## Estrutura da solução

A solução usa projetos no formato SDK do .NET 8 (`net8.0`).

| Caminho | Conteúdo |
| --- | --- |
| [ArduinoGenerator.sln](ArduinoGenerator.sln) | Solução para compilar os projetos .NET e executar os testes incluídos nela. |
| [src/ArduinoGenerator/](src/ArduinoGenerator/) | Biblioteca pronta para empacotamento NuGet como `UltraDES.ArduinoGenerator`, com os templates C++ incorporados ao assembly. |
| [samples/ArduinoGenerator.Sample/](samples/ArduinoGenerator.Sample/) | Aplicação de console que gera o projeto de exemplo. |
| [tests/ArduinoGenerator.Tests/](tests/ArduinoGenerator.Tests/) | Testes xUnit do gerador, incluindo a compilação e a execução dos sketches com mocks de AVR e ESP32. |
| [tests/cpp/](tests/cpp/) | Testes nativos do motor no computador (host) e testes com mocks de AVR e ESP32. |
| [templates/](templates/) | Fontes do motor C++, sketch base e configuração do PlatformIO incorporados à biblioteca durante a compilação. |

## API C#

O namespace continua sendo `PFC_Final`. As duas sobrecargas recebem `plants` e `supervisors` como listas de `UltraDES.DeterministicFiniteAutomaton`. A chamada original usa os valores padrão:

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

### Referência de [GeneratorOptions](src/ArduinoGenerator/GeneratorOptions.cs)

| Propriedade | Padrão | Efeito |
| --- | --- | --- |
| `OutputDirectory` | `"GeneratedSketch"` | Pasta de saída. Caminhos relativos partem do diretório de trabalho. |
| `SketchName` | Nome da pasta | Nome do sketch, com ou sem `.ino`. O gerador normaliza o nome para um identificador C++. |
| `TemplateDirectory` / `TemplatesDirectory` | `null` | Dois nomes para a mesma opção. Se informada, a pasta substitui os templates incorporados e deve conter todos os arquivos necessários. |
| `Target` | `Auto` | Detecta a plataforma na compilação do firmware. Para fixá-la, escolha `ArduinoAvr` ou `Esp32`. |
| `DefaultTriggerMode` | `Rising` | `Rising` e `Falling` detectam bordas de subida e descida. `LevelHigh` e `LevelLow` repetem o evento a cada leitura no nível ativo. |
| `DefaultDebounceMs` | `20` | Tempo de estabilização da entrada, em milissegundos. |
| `MaxTransitionsPerCycle` | `1` | Limite de transições por ciclo do motor. Com `0`, o limite é 255. |
| `EventQueueCapacity` | `16` | Capacidade da fila FIFO de eventos não controláveis. Mínimo: 1. |
| `ControllablePriorityPolicy` | `RoundRobin` | Alterna a prioridade após cada seleção. `DeterministicPriority` usa uma ordem fixa. |
| `ControllablePriorityOrder` | Lista vazia | Nomes originais dos eventos controláveis, em ordem de preferência, com distinção entre maiúsculas e minúsculas. Os demais seguem por ID crescente. |
| `OverwriteUserFiles` | `false` | Se ativada, substitui os hooks e, se a geração do INI estiver habilitada, o `platformio.ini`. |
| `GeneratePlatformIoIni` | `true` | Gera `platformio.ini`. Desativar a opção não remove um arquivo existente. |
| `EnableEsp32FreeRtos` | `false` | Executa o motor em uma tarefa do FreeRTOS no ESP32. Veja a configuração de `esp32dev` abaixo. |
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
- Em `scPollInputs`, solicite eventos controláveis com `engine.requestControllable(EVENT_A1);`. A solicitação permanece até a execução ou o cancelamento. Use `userOnEnter_plant_0` e `userOnExit_plant_0` para ações de estado; o motor chama `userOnLoop_*` das plantas a cada ciclo.

## Motor de controle supervisório

`ScGeneratedConfig.h` dimensiona o motor. `ScGeneratedModel.h/.cpp` exportam `scEngine`, IDs `EVENT_*`, nomes e transições. Cada alfabeto e cada linha de eventos habilitados usa `max(1, ceil(N/8))` bytes, com o evento zero no bit menos significativo. As tabelas usam `SC_PROGMEM` para economizar RAM no AVR. `ScHal.h` separa o hardware de `ScCore`. Use `Auto` para detectar a plataforma na compilação ou selecione `ArduinoAvr` ou `Esp32` para uma placa compatível.

Na composição paralela, só entram eventos presentes em pelo menos uma planta. Todas as plantas que conhecem o evento devem habilitá-lo. Cada supervisor modular restringe apenas o próprio alfabeto. O motor processa ocorrências não controláveis em FIFO, verifica a possibilidade na planta sem veto do supervisor e depois escolhe solicitações controláveis permitidas. O padrão `RoundRobin` continua após o último evento executado. `DeterministicPriority` usa os nomes originais em ordem de preferência e depois IDs crescentes. Monitore `scEngine.queueOverflowCount()` para detectar perdas.

## ESP32, interrupções e telemetria

`EnableEsp32FreeRtos` ativa a tarefa do motor (núcleo `Esp32TaskCore = 1`; use 0 em chips de núcleo único). O ambiente `esp32dev` fornecido também define `SC_ENABLE_ESP32_FREERTOS`; remova essa opção do INI para usar apenas o `loop()` quando a opção C# estiver desligada. O watchdog é solicitado por padrão; `EnableEsp32LightSleep` permite sono leve quando ocioso. Na ISR do ESP32 com a tarefa ativa, use `scPushEventFromIsr(EVENT_B1)` de `ScEsp32Runner.h` e verifique o retorno. No AVR use `scEngine.enqueueUncontrollableFromIsr(EVENT_B1)`. Não conte o mesmo sinal por interrupção e leitura periódica.

Para MQTT, BLE ou ESP-NOW, inclua `ScTelemetry.h` em `UserHooks.cpp`. Em `scUserSetup`, configure a conexão e registre um transporte de duração estática com `ScTelemetry::begin(transport, scEventName)`. Apenas um transporte fica ativo por vez. O gerador não cria conexões nem credenciais.

## Compilação e testes

Na raiz do repositório, com o SDK do .NET 8, Bash e `g++` com suporte a C++17, execute os mesmos comandos do [fluxo de CI](.github/workflows/ci.yml):

```bash
dotnet build ArduinoGenerator.sln --configuration Release
dotnet test ArduinoGenerator.sln --configuration Release --no-build --verbosity normal
bash tests/cpp/run_tests.sh
```

O primeiro comando restaura os pacotes NuGet e compila a solução. O segundo executa os testes xUnit, que usam `g++` com C++17 para compilar e executar os sketches gerados com mocks de AVR e ESP32. O script C++ testa o motor no host com diferentes quantidades de eventos e também usa os mocks das duas placas. Nenhuma etapa exige placas físicas.

O GitHub Actions executa essas etapas em `ubuntu-latest` a cada push em `main` ou `feat/**` e em pull requests.

## Licença

MIT.
