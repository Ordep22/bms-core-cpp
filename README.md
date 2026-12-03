# BMS Core C++

Núcleo orientado a objetos em C++17 para supervisão de segurança e estimativa de indicadores de uma bateria de íon-lítio (BMS). Etapa 1 da dissertação **SmartBMS-RT**, desenvolvida na disciplina CABS002 (Programação Avançada), PPGCA/UTFPR.

O núcleo (`bms_core`) não depende de sistema operacional: sem `std::string`, `<iostream>`, `<fstream>`, `std::function` nem contêineres dinâmicos, compilado com `-fno-exceptions -fno-rtti`. Tudo que toca o desktop (CSV, arquivos, linha de comando) fica em `platform_desktop/`.

## Cadeia de execução

```
CSV (NASA) -> FilteredDataSource -> AnomalyInjector -> CoreController -> RingBufferEventSink -> arquivo de auditoria
              (média móvel, N=5)   (anomalias)         (monitor + FSM      (buffer circular)    (FileEventWriter,
                                                        + estimativa)                            fora do ciclo)
```

## Requisitos da proposta e onde estão

| Req. | Assunto | Onde |
|---|---|---|
| 1 | Ingestão e filtragem | `CsvDataSource` (platform), `FilteredDataSource` + `MovingAverageFilter`, `AnomalyInjector` (decorador de `IDataSource`: degrau de T, rampa dT/dt, violações de V e de I) |
| 2 | Monitoramento | `SafetyMonitor` (limites de V e I, detector térmico acoplado T > Tmax **e** dT/dt > θ), `SafetyThresholds`, `SafetyEvent` |
| 3 | Máquina de estados | `CoreController` + `IState`, `BootState`, `NominalState`, `FailsafeState` (padrão State, estados como membros, sem `new`). Failsafe retentivo; rearme só em modo de caracterização; `DeadlineViolation` pelo `IClock` |
| 4 | Indicadores preditivos | `IEstimateModel`, `FeatureVector` de tamanho fixo, `Estimate` (SoC, SoH, RUL, validade, instante), `ProfileEstimateModel` (emulador por perfis), leitura sem bloqueio com `lastEstimate()` |
| 5 | Auditoria | `IEventSink`, `RingBufferEventSink<N>` (custo constante), `FileEventWriter` (grava fora do ciclo de supervisão) |
| 6 | CLI | `platform_desktop/src/main.cpp`: só consome estado e estimativa, fora do core |
| 7 | Conformidade | Separação `include/` + `src/` (core) e `platform_desktop/`; flags de núcleo em `CMakeLists.txt`; instâncias injetadas por referência |
| 8 | Tempo real | `platform_desktop/src/bench_tick.cpp` (contador de `operator new` e medição do `tick()`), teste `rt_zero_alloc` no `ctest` |

## Compilar e testar

Requisitos: CMake >= 3.16 e um compilador C++17 (GCC ou Clang).

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

A suíte tem 84 testes GoogleTest, mais o teste `rt_zero_alloc` (zero alocações em `tick()`).

GoogleTest: se estiver instalado, o CMake o usa; senão, baixa via `FetchContent` (precisa de internet). Para usar uma cópia local: `cmake -S . -B build -DGTEST_PREFIX=/caminho`.

## Executar

```bash
./build/bms_app [serie.csv] [saida.txt] [--sem-injecao | qualquer-outro] [healthy|aged|eol]
```

| Argumento | Padrão | Significado |
|---|---|---|
| 1º | `data_csv/00001.csv` | Série de entrada (formato da base NASA, colunas fixas) |
| 2º | `audit_blackbox.txt` | Arquivo de auditoria gerado |
| 3º | com injeção | `--sem-injecao` usa o CSV puro. Qualquer outro valor mantém a injeção |
| 4º | `healthy` | Perfil do emulador: `healthy`, `aged` ou `eol` |

Exemplos:

```bash
./build/bms_app                                                  # série 00001 com injeção
./build/bms_app data_csv/00003.csv log3.txt --sem-injecao        # CSV puro
./build/bms_app data_csv/00001.csv log.txt --com-injecao eol     # perfil fim de vida
```

Com a injeção padrão (sobrecorrente de 45 A entre 1000 s e 1015 s) o log mostra: `Boot -> Nominal`, violação `OverCurrent`, `Nominal -> EmergencyFailsafe`, rearme recusado (caracterização desligada), rearme aceito, `Failsafe -> Boot -> Nominal`. O terminal imprime uma linha a cada 50 amostras com V, I, T, SoC, SoH, RUL e estado.

## Requisito 8: tempo real

Compile em **Release** (em Debug os tempos não têm significado):

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
./build-release/bms_bench          # 10^6 ciclos por cenário (padrão)
```

O programa substitui o `operator new` global por uma versão que conta chamadas, executa `tick()` em dois cenários (nominal; sobrecorrentes periódicas seguidas de rearme) e informa alocações, média, P99,9 e máximo. Devolve código 1 se houver qualquer alocação. Cada medida inclui cerca de 50 ns de sobrecusto da leitura do relógio, que o programa também imprime. O máximo reflete interrupções do sistema operacional; o P99,9 é a medida representativa.

Resultados da execução de referência (Release, Intel Core i5-7360U @ 2,30 GHz, macOS):

```
Req. 8: tick() em 1000000 ciclos por cenario
Sobrecusto de ler o relogio 2x: 49.9 ns (esta dentro de cada medida)
nominal  | ciclos=1000000 | new=0 | media=56.7 ns | P99.9=86 ns | max=61644 ns | eventos perdidos no buffer=0
eventos  | ciclos=1000000 | new=0 | media=55.8 ns | P99.9=89 ns | max=40338 ns | eventos perdidos no buffer=4936
Alocacoes dentro do laco: 0
```

Nos dois cenários não houve nenhuma chamada a `operator new` em 10^6 ciclos. A média e o P99,9 ficaram na faixa de dezenas de nanossegundos, já incluindo o sobrecusto de leitura do relógio. O máximo (dezenas de microssegundos) reflete interrupções do sistema operacional, não o custo do `tick()`. No cenário `eventos`, os 4936 eventos perdidos são esperados: o bench não esvazia o buffer circular, que sobrescreve o registro mais antigo (limitação L9 do registro de decisões). Esta é uma pré-caracterização em desktop, sem valor de WCET e sem transferência ao hardware-alvo.

## Relatório

O relatório da disciplina está em [`Docs/relatorio/Relatorio_SmartBMS-RT.pdf`](Docs/docs/NÚCLEO_ORIENTADO_A_OBJETOS_PARA_GESTÃO_E_DIAGNÓSTICO_DE_BATERIAS_COM_INJEÇÃO_DE_PERFIS_EXPERIMENTAIS.pdf). Os diagramas UML estão em `Docs/diagramas/`.


## Estrutura

```
include/bms/            núcleo: tipos, interfaces, monitor, estados, controlador, filtro, buffer, modelo
src/                    núcleo: implementações (.cpp)
platform_desktop/       CSV, gravador de auditoria, CLI e bench (usa std::string e <fstream>)
test_bms/               testes GoogleTest
data_csv/               séries de exemplo e metadata.csv
Docs/                   decisões de projeto e diagramas
```

## Decisões e limitações

O registro completo está em [`Docs/decisoes_safety_core.md`](Docs/decisoes_safety_core.md). Resumo do que o código assume:

- Violação só quando o valor passa **estritamente** do limite; para a corrente, vale o módulo.
- Prioridade entre violações simultâneas: `ThermalRunaway > OverCurrent > OverVoltage > UnderVoltage`. Só a prioritária é registrada.
- O monitor só classifica; quem decide a transição é o estado ativo. Qualquer evento em `Nominal` leva a `EmergencyFailsafe`, que é retentivo.
- `dT/dt` é calculado em °C/s a partir de `timestamp_ms`. O valor de θ (`max_dtemp_c_per_s = 1.0`) é **provisório**.
- A janela de anomalia do injetor e as colunas do CSV estão fixas em `main.cpp` para a série NASA. Séries com outro cabeçalho exigem ajustar `CsvColumns`.
- O filtro de média móvel atua **antes** do injetor, para que a anomalia injetada chegue ao monitor com a magnitude configurada.
- Limitações conhecidas: superaquecimento lento não é detectado, sem debounce nem histerese, sem estado `Degraded`, `DeadlineViolation` só é percebido quando o ciclo seguinte chega.
- A interface `ISafetyOutput` (Req. 9, fora da avaliação) não foi implementada.

## Autor

Pedro Pereira, PPGCA/UTFPR, disciplina CABS002.