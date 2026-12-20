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

## Estrutura da solução

A solução usa projetos no formato SDK do .NET 8 (`net8.0`).

| Caminho | Conteúdo |
| --- | --- |
| [ArduinoGenerator.sln](ArduinoGenerator.sln) | Solução para compilar os projetos .NET e executar os testes incluídos nela. |
| [src/ArduinoGenerator/](src/ArduinoGenerator/) | Biblioteca pronta para empacotamento NuGet como `UltraDES.ArduinoGenerator`, com os templates C++ incorporados ao assembly. |
| [samples/ArduinoGenerator.Sample/](samples/ArduinoGenerator.Sample/) | Aplicação de console que gera o projeto de exemplo. |
| [tests/ArduinoGenerator.Tests/](tests/ArduinoGenerator.Tests/) | Testes xUnit do gerador, incluindo a execução dos sketches no host e com simulações das placas. |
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
| `Target` | `Auto` | Detecta a plataforma na compilação do firmware ou define o alvo conforme a tabela de plataformas. |
| `DefaultTriggerMode` | `Rising` | `Rising` e `Falling` detectam bordas de subida e descida. `LevelHigh` e `LevelLow` repetem o evento a cada leitura no nível ativo. |
| `DefaultDebounceMs` | `20` | Tempo de estabilização da entrada, em milissegundos. |
| `MaxTransitionsPerCycle` | `1` | Limite de transições por ciclo do motor. Com `0`, o limite é 255. |
| `EventQueueCapacity` | `16` | Capacidade da fila FIFO de eventos não controláveis. Mínimo: 1. |
| `ControllablePriorityPolicy` | `RoundRobin` | Alterna a prioridade após cada seleção. `DeterministicPriority` usa uma ordem fixa. |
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
- Em `scPollInputs`, solicite eventos controláveis com `engine.requestControllable(EVENT_A1);`. A solicitação permanece até a execução ou o cancelamento. Use `userOnEnter_plant_0` e `userOnExit_plant_0` para ações de estado; o motor chama `userOnLoop_*` das plantas a cada ciclo.

## Motor de controle supervisório

`ScGeneratedConfig.h` dimensiona o motor. `ScGeneratedModel.h/.cpp` exportam `scEngine`, IDs `EVENT_*` e nomes. Cada planta e supervisor tem três tabelas de transições em Flash, no formato **CSR** (linhas esparsas comprimidas). O descritor aponta para as tabelas e usa `transitionFn = nullptr`, sem gerar um `switch` por estado.

- `csrOffsets` tem uma entrada por estado e uma sentinela final. As transições do estado `s` vão de `csrOffsets[s]` até `csrOffsets[s + 1]`, sem incluir o limite superior. Limites iguais indicam uma linha vazia.
- `csrEvents` contém os IDs dos eventos em ordem crescente dentro de cada linha. `csrTargets` contém os estados de destino nas mesmas posições. O motor faz busca linear em linhas de até oito transições e busca binária nas demais.
- `SC_MAX_TRANSITIONS` é o maior número de transições de um único autômato. Até 255, `ScTransitionOffset` ocupa 8 bits; de 256 a 65.535, ocupa 16 bits. Esse valor não é o limite de execuções por ciclo (`SC_MAX_TRANSITIONS_PER_CYCLE`).

As máscaras de alfabeto, de eventos habilitados por estado e de eventos controláveis e não controláveis usam `SC_EVENT_BYTES = max(1, ceil(SC_NUM_EVENTS / 8))` bytes em Flash. O evento 0 ocupa o bit menos significativo do primeiro byte. Na RAM, `ScEventMask` usa bytes (`uint8_t`) no AVR e palavras de 32 bits (`uint32_t`) quando `SC_ARCH_32BIT` está ativo, inclusive no ESP8266 e no ESP32. `scMaskFromProgmem` monta as palavras a partir dos bytes e zera o espaço restante na última palavra. Por exemplo, com 33 eventos são cinco bytes em Flash e duas palavras de 32 bits na RAM do ESP32.

Na composição paralela, só entram eventos presentes em pelo menos uma planta. Todas as plantas que conhecem o evento devem habilitá-lo. Cada supervisor modular restringe apenas o próprio alfabeto. O motor processa ocorrências não controláveis em FIFO, verifica a possibilidade na planta sem veto do supervisor e depois escolhe solicitações controláveis permitidas. O padrão `RoundRobin` continua após o último evento executado. `DeterministicPriority` usa os nomes originais em ordem de preferência e depois IDs crescentes. Monitore `scEngine.queueOverflowCount()` para detectar perdas.

## Recursos da plataforma, interrupções e telemetria

`ScHal.h` seleciona a camada de hardware. Nos hooks, use `#if SC_HAS_WIFI`, por exemplo, em vez de `#ifdef SC_HAS_WIFI`: [ScPlatform.h](templates/ScPlatform.h) define os indicadores mesmo quando valem `0`. As macros `SC_PLATFORM_*` identificam a plataforma; `SC_PLATFORM_ESP32` abrange toda a família e `SC_PLATFORM_ESP32_CLASSIC` identifica o modelo clássico.

| Macros | O que indicam |
| --- | --- |
| `SC_ARCH_32BIT`, `SC_HAS_PROGMEM` | Largura das operações de máscara e necessidade de acesso especial à Flash. No AVR e no ESP8266, `SC_PROGMEM`, `SC_READ_BYTE` e `SC_READ_WORD` usam a API de memória de programa. Nos demais alvos, a leitura é direta. |
| `SC_HAS_FREERTOS`, `SC_CPU_CORES`, `SC_IS_RISCV` | Disponibilidade do FreeRTOS, número de núcleos e arquitetura RISC-V. S2, C3, C6 e H2 usam um núcleo; C3, C6 e H2 usam RISC-V. |
| `SC_HAS_WIFI`, `SC_HAS_BLE`, `SC_HAS_ESPNOW` | Recursos de rádio disponíveis conforme o alvo e a configuração do SDK. O H2 não tem Wi-Fi nem ESP-NOW. S2 e ESP8266 não têm BLE. O compilador rejeita MQTT sem Wi-Fi, BLE sem Bluetooth LE e ESP-NOW sem suporte ao protocolo. |
| `SC_HAS_USB_CDC`, `SC_HAS_PSRAM` | USB CDC habilitado na inicialização e indicação de PSRAM pela placa ou pelo SDK. Por padrão, `SC_AVOID_SLEEP_WITH_USB_CDC` evita o sono leve com USB CDC ativo. |

`EnableEsp32FreeRtos` ativa a tarefa do motor (núcleo `Esp32TaskCore = 1` por padrão, ajustado para 0 em chips de núcleo único). Todos os ambientes ESP32 fornecidos definem `SC_ENABLE_ESP32_FREERTOS`; para usar apenas o `loop()`, remova a opção do ambiente e deixe a opção C# desligada. O watchdog é solicitado por padrão; `EnableEsp32LightSleep` permite sono leve quando ocioso. Na ISR do ESP32 com a tarefa ativa, use `scPushEventFromIsr(EVENT_B1)` de `ScEsp32Runner.h` e verifique o retorno. No AVR use `scEngine.enqueueUncontrollableFromIsr(EVENT_B1)`. Não conte o mesmo sinal por interrupção e leitura periódica.

Para MQTT, BLE ou ESP-NOW, inclua `ScTelemetry.h` em `UserHooks.cpp`. Em `scUserSetup`, configure a conexão e registre um transporte de duração estática com `ScTelemetry::begin(transport, scEventName)`. Apenas um transporte fica ativo por vez. O gerador não cria conexões nem credenciais.

## Compilação e testes

Na raiz do repositório, com o SDK do .NET 8, Bash e `g++` com suporte a C++17, execute os mesmos comandos do [fluxo de CI](.github/workflows/ci.yml):

```bash
dotnet build ArduinoGenerator.sln --configuration Release
dotnet test ArduinoGenerator.sln --configuration Release --no-build --verbosity normal
bash tests/cpp/run_tests.sh
```

O primeiro comando restaura os pacotes NuGet e compila a solução. O segundo executa os testes xUnit, que usam `g++` com C++17 para compilar e executar os sketches no host e com mocks de AVR, ESP8266, todas as variantes ESP32 da tabela e Arduino genérico. O script C++ testa o motor separadamente. Nenhuma etapa exige placas físicas.

O GitHub Actions executa essas etapas em `ubuntu-latest` a cada push em `main` ou `feat/**` e em pull requests.

## Licença

MIT.
