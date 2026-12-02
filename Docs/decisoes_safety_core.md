# Registro de decisões de projeto: SafetyMonitor e CoreController

Projeto: núcleo OO em C++17 para gestão e diagnóstico de baterias (BMS).
Atualizado em: 01/12/2026. Válido até o congelamento do código (04/12).

Formato: contexto, decisão, motivo, consequência para o código e para os testes.

**Numeração.** As decisões **D1 a D4** são as do cabeçalho de `test_safety_monitor.cpp` e dizem respeito à detecção. As decisões **P1 a P6** dizem respeito à política e à máquina de estados (`CoreController`). As decisões **P7 a P13** (adicionadas em 01/12) dizem respeito à auditoria, à estimativa, à cadeia de ingestão e à verificação de tempo real. A numeração P7 é a citada nos comentários do código.

| ID | Assunto | Situação |
|---|---|---|
| D1 | Sinal da corrente | Decidida (aceita em 17/11) |
| D2 | Valor exatamente no limite | Decidida (aceita em 17/11) |
| D3 | Só um dos limiares térmicos | Decidida; no radar (ver L1) |
| D4 | Prioridade entre violações | Decidida (ver L2) |
| P1 | Quem aplica a política | Decidida |
| P2 | V/I/T → Failsafe direto | Decidida |
| P3 | Alvo do rearme: Boot | Decidida |
| P4 | dT/dt e memória da amostra anterior | Decidida |
| P5 | Sem debounce nem histerese | Decidida |
| P6 | O monitor não faz watchdog; o tempo só serve ao dT/dt | Decidida (ver L3) |
| P7 | Failsafe ignora eventos e não os registra | Decidida |
| P8 | `setThresholds()` mantém a amostra anterior | Decidida |
| P9 | Filtro antes do injetor; só V, I e T são filtrados | Decidida |
| P10 | Controlador com dependências por referência; `DeadlineViolation` pelo `IClock` | Decidida (ver L6, L10) |
| P11 | Auditoria: registro fixo, buffer que sobrescreve o mais antigo, gravação fora do ciclo | Decidida (ver L9) |
| P12 | Estimativa: emulador por perfis, leitura sem bloqueio | Decidida (ver L7) |
| P13 | Escopo da CLI e método de medição do Req. 8 | Decidida (ver L8) |
 
---

# Parte 1. Detecção (SafetyMonitor)

## D1. Sinal da corrente

**Contexto.** Em bases como a da NASA, a corrente de descarga pode aparecer com sinal negativo. O limite `max_current_a` é positivo.

**Decisão.** Comparar o **módulo**: violação quando `|I| > max_current_a`. Vale para carga e descarga.

**Motivo.** Uma sobrecorrente é perigosa nos dois sentidos, e o teste não depende da convenção de sinal do dataset.

**Consequência.** Limites assimétricos (um para carga, outro para descarga) ficam como trabalho futuro. Confirmar no CSV a convenção de sinal antes do teste 5.

## D2. Valor exatamente no limite

**Decisão.** Há violação **somente quando o valor passa estritamente do limite**: `V > Vmax`, `V < Vmin`, `|I| > Imax`. Valor igual ao limite é permitido.

**Motivo.** O limite é o máximo permitido, então atingi-lo ainda é operar dentro dele.

**Consequência.** O teste 4 usa o valor exato do limite e espera `None`. Cuidado com `float`: usar valores representáveis (por exemplo 4.0f, 30.0f) ou comparar com margem, para o teste não depender de arredondamento.

## D3. Só um dos limiares térmicos

**Contexto.** O CONOPS (seção 2.7.1) define o detector com limiares **acoplados**: `T > Tmax` **e** `dT/dt > θ`.

**Decisão.** Se só um dos dois ocorrer, o resultado é **`None`**.

**Motivo.** Segue o CONOPS. Não cria um evento fora do conjunto enumerado de `SafetyEvent` (Req. 3).

**Consequência.** Lacuna conhecida: um superaquecimento lento (T alta e dT/dt baixa) não é detectado. Registrada como **L1** (seção de limitações).

## D4. Prioridade com várias violações na mesma amostra

**Decisão.** `evaluate()` devolve **um único** evento, por ordem fixa de severidade:

1. `ThermalRunaway`
2. `OverCurrent`
3. `OverVoltage`
4. `UnderVoltage`
   `None` apenas se não houver violação. O teste 11 verifica a ordem.

**Consequência.** Com um único evento por amostra, as violações simultâneas não prioritárias não aparecem no registro. Registrada como **L2**.

## Limites e estrutura

`SafetyThresholds` precisa de um campo por condição usada no `evaluate()`:

| Condição | Campo | Unidade |
|---|---|---|
| Sobretensão | `max_voltage_v` | V |
| Subtensão | `min_voltage_v` | V |
| Sobrecorrente | `max_current_a` | A |
| Temperatura máxima (Tmax) | `max_temperature_c` | °C |
| Taxa crítica (θ) | `max_dtemp_c_per_s` | °C/s |

Valor de θ: definir a partir do CONOPS, seção 2.7.1. Os limites entram por esta struct; o core não lê arquivo (Req. 7).
 
---

# Parte 2. Política e máquina de estados (CoreController)

## P1. Quem aplica a política de segurança

**Decisão.** O monitor só **classifica**: devolve um `SafetyEvent`. Quem decide a transição é o estado ativo, em `handleEvent` (por exemplo `NominalState`).

**Motivo.** Separa detecção de política. O monitor fica testável sozinho, sem conhecer o `CoreController`. Transições apenas por eventos enumerados (Req. 3).

**Consequência.**
- `SafetyMonitor` não inclui nem referencia `CoreController` nem `IState`.
- Testes do monitor verificam o evento devolvido. Testes dos estados verificam a transição.
## P2. Violação leva direto ao Failsafe

**Decisão.** Em `Nominal`, qualquer evento diferente de `None` leva ao `EmergencyFailsafe`. Não há estado intermediário nesta etapa.

**Motivo.** Menos estados, menos transições, menos testes, dentro do prazo de código (04/12).

**Consequência.** `Degraded` e tolerância temporal ficam como trabalho futuro.

## P3. Alvo do rearme é o Boot

**Decisão.** O rearme leva a **`Boot`**. O autoteste roda de novo e só então o sistema chega a `Nominal`.

**Motivo.** É o caminho mais seguro e reaproveita a lógica de Boot existente.

**Consequência.**
- `requestRearm()` só tem efeito em `EmergencyFailsafe` e com o **modo de caracterização ligado**. Caso contrário, recusa.
- Testes: recusado com caracterização desligada; aceito com ela ligada, indo para `Boot`; recusado fora do Failsafe.
### O que é rearme

Quando o sistema entra em `EmergencyFailsafe`, ele fica **retentivo** (*latched*): permanece em estado seguro **mesmo que a causa desapareça**. Exemplo: a tensão passou do limite, o sistema foi ao Failsafe, e dois segundos depois a tensão voltou ao normal. Mesmo assim ele não volta sozinho.

Isso é intencional. Se voltasse sozinho, uma grandeza oscilando no limite faria o sistema entrar e sair do Failsafe repetidamente. E uma violação de segurança deve ser reconhecida antes de a operação continuar.

**Rearme** é o comando explícito que libera essa retenção. Analogia: o disjuntor desarma na sobrecarga e só volta a conduzir depois que alguém o rearma.

Diferença para o que pode ser confundido com rearme:
- **Reiniciar o programa**: recria tudo do zero. O rearme acontece com o programa em execução e só troca o estado.
- **Retorno automático**: não existe neste projeto. Nenhum evento, inclusive `None`, tira o sistema do Failsafe.
  O rearme só é aceito no **modo de caracterização** (bancada de experimentos, com injeção de anomalias e cenários repetidos). Em operação normal, é recusado.

```
Nominal --(OverVoltage)--> EmergencyFailsafe
EmergencyFailsafe: recebe None, OverCurrent... -> ignora (retentivo)
requestRearm() com caracterização desligada -> recusado
setCharacterizationMode(true); requestRearm() -> Boot
Boot --(None, autoteste ok)--> Nominal
```

## P4. dT/dt e a memória da amostra anterior

**Decisão.**
- Unidade de dT/dt: **°C/s**.
- O monitor guarda `previous_` e `hasPrevious_`.
- Na **primeira amostra** (`hasPrevious_ == false`), o dT/dt não é avaliado.
- O Δt vem de `timestamp_ms` da amostra (campo já existente em `BatteryTelemetry`). Se o instante atual não for maior que o anterior, o dT/dt não é avaliado nessa amostra.
  **Atenção (tipo sem sinal).** `timestamp_ms` é `uint32_t`. Se o instante atual for menor que o anterior, `atual - anterior` **não dá negativo: dá um número enorme**. Comparar os dois instantes **antes** de subtrair.

**Motivo.** Com período fixo, qualquer atraso de leitura vira falso `ThermalRunaway`. Com timestamp, a taxa é calculada sobre o intervalo real.

**Consequência.** `evaluate()` **não pode ser `const`**.

### Por que `evaluate()` não é `const`

`const` é a promessa de não alterar o estado interno. O `evaluate()` atualiza `previous_` e `hasPrevious_` a cada chamada, para que a amostra seguinte tenha com o que ser comparada. O motivo não é o monitor tratar de segurança: é ele ter **memória**. Um método de verificação puro, sem memória, deveria ser `const`. Evitar `mutable`, que esconderia a mutação que importa.

## P5. Sem debounce nem histerese nesta etapa

**Decisão.** Uma amostra fora do limite gera o evento. Se a dissertação precisar de filtragem, o `MovingAverageFilter` pode ser composto antes do monitor numa etapa posterior. *Atualização de 01/12: o filtro foi composto na cadeia de ingestão (ver P9); a confirmação da violação em N amostras continua fora do escopo (L4).*

## P6. O monitor não faz watchdog

**Contexto.** `BatteryTelemetry` tem `timestamp_ms`. Surgiu a dúvida se o monitor deveria também vigiar o tempo (watchdog) ou apenas usar a diferença entre amostras.

**Decisão.** O monitor usa o tempo **somente** para calcular dT/dt (Δt entre duas amostras). Detectar **ausência ou atraso de dados** é função do ciclo do controlador, que gera o evento `DeadlineViolation` (Req. 3 e 8). `DeadlineViolation` nunca é devolvido por `SafetyMonitor::evaluate()`.

**Motivo.** O `evaluate()` só executa quando uma amostra chega. Se o sensor parar, a função não é chamada e nada dentro dela percebe a ausência. Um watchdog exige uma referência de tempo **externa** ao fluxo de amostras (relógio ou temporizador).

**Consequência.**
- A detecção de `DeadlineViolation` é implementada no `CoreController::tick`, com um relógio injetável (por exemplo, `IClock`), testável com um relógio falso.
- `timestamp_ms` é `uint32_t` em milissegundos e dá a volta em cerca de 49,7 dias. Nesse caso o instante atual fica menor que o anterior, e o dT/dt não é avaliado naquela amostra. Aceitável no escopo da dissertação.
---

# Parte 3. Auditoria, estimativa, ingestão e tempo real

## P7. Em Failsafe, eventos são ignorados e não são registrados

**Contexto.** O `EmergencyFailsafe` é retentivo (P3). Se a violação persiste, cada amostra seguinte traz o mesmo evento, e o estado o ignora.

**Decisão.** O controlador registra um `SafetyViolation` apenas quando o evento chega a um estado que o trata (`Boot` ou `Nominal`). Em `EmergencyFailsafe`, o evento é ignorado e **não gera registro**. Em `Boot`, qualquer evento diferente de `None` leva ao Failsafe; um `None` leva a `Nominal`.

**Motivo.** O buffer circular tem N posições e sobrescreve o mais antigo (P11). Com uma violação que dura vários ciclos, a repetição empurraria para fora justamente o registro mais importante: a transição que levou ao Failsafe.

**Consequência.** O log mostra a primeira violação e a transição, e não as repetições. Teste: `FailsafeIgnoresAndDoesNotLogFurtherViolations`.

## P8. `setThresholds()` não zera a memória do monitor

**Decisão.** Trocar os limites sobrescreve `threshold_` e vale a partir da próxima amostra. `previous_` e `hasPrevious_` **não** são alterados.

**Motivo.** Trocar limites não muda a série medida. Zerar a memória faria a amostra seguinte ser tratada como "primeira" e perderia a avaliação de dT/dt justamente nesse ciclo.

**Consequência.** Testável pela sequência: duas amostras, troca de limites, terceira amostra com dT/dt acima de θ deve ser detectada.

## P9. Ordem da cadeia de ingestão: filtro antes do injetor

**Decisão.** A cadeia é **CSV → `FilteredDataSource<N>` → `AnomalyInjector` → controlador**, com N = 5. O filtro altera apenas tensão, corrente e temperatura. `timestamp_ms`, SoC, SoH e RUL passam como vieram da fonte (o `MovingAverageFilter` não calcula tempo, e o monitor precisa do instante real para o dT/dt).

**Motivo.** Na série usada, o intervalo entre amostras é de 10 a 13 s. A janela de injeção de 15 s cobre uma ou duas amostras. Com o filtro depois do injetor, os 45 A forçados seriam diluídos pela média de 5 amostras (cerca de 17 A com duas amostras, 8 A com uma) e ficariam abaixo do limite de 30 A: a anomalia não seria detectada.

**Consequência.** O injetor representa uma falha no sinal **já condicionado**. Uma falha real passaria pelo filtro e seria atenuada e atrasada; isso é uma propriedade do filtro, registrada em L4. Para estudar o efeito do ruído, executa-se com `--sem-injecao`.

## P10. Controlador com dependências por referência e prazo pelo `IClock`

**Decisão.**
- O `CoreController` recebe `IEventSink&`, `IClock&` e `IEstimateModel&` no construtor, por referência, e não é dono deles. Não pode ser copiado.
- `tick(amostra)` recebe a amostra pronta: a leitura da `IDataSource` fica no laço do programa (`main`). A fonte **não** é injetada no controlador.
- Ordem dentro do `tick()`: confere o prazo, o monitor classifica e o estado decide, e **só depois** o modelo recebe as características. A segurança nunca espera pela estimativa.
- `deadlineMs` é o intervalo máximo aceito entre dois `tick()`; **0 desliga** a checagem. O instante atual e o anterior são comparados **antes** de subtrair (`uint32_t`). Intervalo exatamente igual ao limite é permitido (`>` estrito). Relógio que volta no tempo **não** é violação.
- No `main`, o relógio é um `ManualClock` ajustado ao `timestamp_ms` da série, então a auditoria sai no tempo do dado e é reproduzível.

**Motivo.** Simplicidade e testabilidade: os testes controlam o relógio com `ManualClock`, o sink com um buffer pequeno e o modelo com o emulador.

**Consequência.** Das interfaces do Req. 9 (fora da avaliação), `IDataSource`, `IClock`, `IEventSink` e `IEstimateModel` existem; `ISafetyOutput` não (L10).

## P11. Auditoria: registro fixo, buffer que sobrescreve, gravação fora do ciclo

**Decisão.**
- `EventRecord` tem tamanho fixo, sem texto: instante, tipo (`StateTransition`, `SafetyViolation`, `RearmAccepted`, `RearmRejected`), estado de origem e destino, `SafetyEvent` e, **só nas violações**, os valores de V, I e T da amostra avaliada.
- Uma `push()` por fato, em custo constante, no `RingBufferEventSink<N>` (N fixo, `std::array`).
- **Buffer cheio:** sobrescreve o registro mais antigo, incrementa `lost()` e `push()` devolve `false`. É a política de caixa-preta: o evento mais recente (a entrada em Failsafe) nunca é rejeitado.
- A gravação em arquivo é feita pelo `FileEventWriter` **fora do `tick()`**: o programa esvazia o buffer quando ele passa da metade e ao final.
- Formato do arquivo: uma linha por evento, instante em **segundos com 3 casas** (igual à coluna `Time` do CSV, para conferir na mão), mais linhas de comentário com a origem dos dados, o filtro e a injeção ativa.

**Motivo.** Req. 5 e 8: nada de alocação nem de texto dentro do ciclo de supervisão, e rastreabilidade de cada linha contra o dado de entrada.

**Consequência.** Se o programa não esvaziar o buffer a tempo, registros antigos são perdidos e o arquivo avisa quantos (L9).

## P12. Estimativa (Req. 4): emulador por perfis e leitura sem bloqueio

**Decisão.**
- `FeatureVector` de tamanho fixo (3 posições: tensão, corrente, temperatura). `Estimate` guarda SoC, SoH, RUL, `valid` e `timestamp_ms`.
- `estimate()` calcula e guarda; `lastEstimate()` só devolve uma cópia da última estimativa, em custo constante, sem recalcular nem bloquear.
- `ProfileEstimateModel` (emulador): SoC linear entre `vMin` e `vMax`, limitado a 0 a 100 (faixa degenerada devolve 0); SoH e RUL **fixos por perfil**: `Healthy` 100 % e 1000 ciclos, `Aged` 85 % e 400, `EndOfLife` 70 % e 50.
- Tensão menor ou igual a zero (sensor em curto ou leitura perdida) marca `valid = false`, mantém os números anteriores e atualiza o instante.

**Premissa a declarar no relatório.** Os valores do emulador **não são** de um modelo de degradação: servem para exercitar a interface do Req. 4 até existir o modelo real da Etapa 2. No `main`, `vMin` e `vMax` acompanham os limites do monitor (2,4 V e 4,3 V).

## P13. Escopo da linha de comando e método de medição do Req. 8

**Decisão (CLI, Req. 6).** A CLI só **consome**: lê o estado e `lastEstimate()` e imprime uma linha a cada 50 amostras. As colunas do CSV e a janela de injeção (sobrecorrente de 45 A entre 1000 e 1015 s) estão fixas no `main` para a série da base NASA. No 3º argumento, qualquer valor diferente de `--sem-injecao` mantém a injeção.

**Decisão (medição, Req. 8).**
- Contagem de alocações: `operator new` global substituído por um que conta chamadas. O laço lê o contador antes e depois.
- Tempo: `steady_clock` em torno de cada `tick()`, em 10^6 ciclos por cenário, com vetor estático de medidas. Média, P99,9 e máximo.
- Dois cenários: nominal, e sobrecorrentes periódicas seguidas de rearme (exercita Failsafe, transições, registro e sobrescrita do buffer).
- O sobrecusto de ler o relógio (cerca de 30 ns) está dentro de cada medida e é impresso. O **máximo** reflete interrupções do sistema operacional; o **P99,9** é a medida representativa.
- Só vale em Release. O `ctest` roda uma versão curta (`rt_zero_alloc`, 10^5 ciclos) que falha se houver qualquer alocação.

---

# Limitações conhecidas e trabalho futuro

| # | Limitação | Origem | Evolução futura |
|---|---|---|---|
| L1 | Superaquecimento **lento** (T alta com dT/dt baixa) não é detectado | D3 | Novo evento `OverTemperature` em `SafetyEvent` |
| L2 | Violações **simultâneas**: o registro mostra só a prioritária. A segurança não é afetada, pois qualquer evento leva ao Failsafe retentivo (P2, P3); perde-se informação de **diagnóstico** | D4 | O monitor expor também uma máscara `FaultCode` (enum de bits já existente) com todas as violações da amostra, mantendo um único `SafetyEvent` para a máquina de estados |
| L3 | Amostras **atrasadas** diluem o dT/dt: 20 °C em 10 s dá 2 °C/s, embora o aquecimento possa ter ocorrido nos últimos 2 s, o que pode mascarar um `ThermalRunaway` | P6 | Guarda de Δt máximo no monitor (não confiar no dT/dt acima de um limite) e watchdog no controlador |
| L4 | Sem debounce nem histerese: uma única amostra fora do limite aciona o evento. O filtro de média móvel (P9) atenua o ruído, mas também atenua e atrasa uma violação real | P5, P9 | Confirmar a violação em N amostras; escolher N do filtro conforme o período de amostragem |
| L5 | Sem estado intermediário (`Degraded`) nem tempo de tolerância | P2 | Novo estado entre `Nominal` e `EmergencyFailsafe` |
| L6 | `DeadlineViolation` só é percebido quando o ciclo seguinte chega; a ausência total de ciclos não é detectada | P10 | Temporizador ou watchdog externo ao fluxo de amostras |
| L7 | As estimativas do emulador não refletem a bateria (SoH e RUL fixos por perfil) | P12 | Modelo real atrás do `IEstimateModel` (Etapa 2) |
| L8 | Colunas do CSV e janela de injeção fixas para a série NASA | P13 | Colunas e perfil de anomalia por argumentos ou arquivo de configuração, na camada de plataforma |
| L9 | Buffer cheio descarta os registros mais antigos | P11 | Aumentar N ou esvaziar com mais frequência; registro persistente (Black Box) na Etapa 2 |
| L10 | Sem `ISafetyOutput`: a entrada em Failsafe não aciona nenhuma saída externa | P10 | Interface injetada por referência (Req. 9) |

Critério para entrar nesta lista: a limitação é conhecida, tem efeito explicável e tem uma evolução identificada. O relatório deve apresentá-las como escolhas de escopo, não como falhas.
 
---

## Pendências

- [ ] Definir o valor de θ (CONOPS 2.7.1). Hoje `max_dtemp_c_per_s = 1.0` é **provisório**.
- [ ] Confirmar na proposta se o Req. 8 pede 10^6 ciclos (o texto extraído mostra "106").
- [ ] Atualizar os diagramas: `IEstimateModel`, `ProfileEstimateModel`, `IClock`, `ManualClock`, `FilteredDataSource`, `IEventSink`, `EventRecord`, `RingBufferEventSink<N>`, `FileEventWriter`, `CsvDataSource` (em `platform_desktop`), `IDataSource.reset()` e `DataStatus`, injeções por referência no `CoreController`, atributos do `SafetyMonitor`.
- [ ] Colar no README o resultado de `bms_bench` em Release, com o processador usado.
- [ ] Marcar a versão de entrega (`git tag v1.0-entrega`) depois dos diagramas.
- [x] Remover o `class SafetyMonitor {};` global de `src/SafetyMonitor.cpp`.
- [x] Reconciliar `IState` com o do demo (`handleEvent(ctx, SafetyEvent)`).
- [x] Implementar `DeadlineViolation` com relógio injetável (Req. 3; não era cortável).