# Desempenho da fase 3

Quanto custa perceber, decidir e tocar. Com um personagem, nenhuma diferença no quadro se distingue de zero, e os contadores dos três componentes somam 0,05 ms. Com vinte, perceber e tocar deixam o quadro 1,07 ms mais longo no *Realistic*.

Esta página traz o método, o significado de cada coluna, os limites que o código impõe e as medidas da versão final, de 27/12/2026.

Máquina de referência: i5-11400F, RTX 3060, Unreal Engine 5.9.0, no editor. Confira com o campo `environment` do JSON de cada benchmark. **Nada foi medido em executável empacotado.**

## Orçamentos

Os orçamentos são do personagem principal e se somam aos da fase 2.

<!-- tabela 19.1 -->

| Orçamento | Como se verifica | Resultado |
|---|---|---|
| Até 0,30 ms a mais na *game thread*, em média | `game_ms` com um personagem, `C_Realistic` menos `A_None` | Cumprido: −0,03 ms (−0,35 a 0,29), que não se distingue de zero. Os contadores somam 0,05, e na captura o trabalho da *game thread* sobe 0,09 |
| Até 0,50 ms a mais na animação, em média | Captura do Unreal Insights. O benchmark não separa a animação | Cumprido: −0,05 ms, de 1,19 para 1,15. É uma captura por configuração |
| Custo ocioso mínimo | `game_ms`, `B_Idle` menos `A_None`, e os contadores de `B_Idle` | Com um personagem, −0,23 ms (−0,33 a 0,05), que não se distingue de zero. Os contadores somam 0,03. Com vinte, +0,65 ms (0,41 a 0,90) |
| Nenhuma consulta excessiva contínua | Limites do código, em [Consultas ao mundo](#consultas-ao-mundo), e `counter_perception_queries` | Cumprido: 2,4 consultas de visão por segundo e por personagem em `B_Idle`, para um limite de 48 |
| Nenhuma alocação recorrente evitável | Sem instrumento nesta fase | Não medido |
| Nenhum crescimento contínuo de memória | Série de `Watch-Editor.ps1` durante a bateria | Cumprido: a memória privada do editor tinha mediana de 11.315 MB nos primeiros 10 minutos e de 11.355 nos últimos, 4,4 h e 1.127 execuções de teste depois |

As tabelas do benchmark usam a média de cada bloco, porque o orçamento fala em média. `hm_report.py` usa a mediana de cada bloco e descarta os quadros com coleta de lixo e as travadas. As duas leituras se afastam até 0,2 ms e concordam sobre quais diferenças para `A_None` se distinguem de zero.

## Como é medido

`run_baseline.start_reach_benchmark()` roda quatro benchmarks, com 1, 5, 10 e 20 personagens em cena. Cada um compara as mesmas quatro configurações:

| Configuração | Percepção, interação e alcance | O que ela isola |
|---|---|---|
| `A_None` | Desligados | A referência. O que resta é o custo de o personagem ter os componentes |
| `B_Idle` | Ligados. Ninguém pede nada | Perceber, com alvos por perto |
| `C_Realistic` | Cada personagem toca, em ciclo, um alvo só dele | O uso, no estilo Realistic |
| `D_Responsive` | O mesmo | O uso, no estilo Responsive |

| Regra | Valor |
|---|---|
| Blocos | 24, com as quatro configurações em ordem sorteada dentro de cada um |
| Quadros | 90 por configuração em cada bloco, depois de ao menos 2 s de preparação e de 10 quadros descartados |
| Teto de quadros e VSync | Desligados |
| Telemetria, HUD e visuais | Desligados |
| Perfil de locomoção | O que `BP_HM_Character` traz, igual nas quatro |
| Personagens | O do jogador e cópias conduzidas por `AIController`, em fileiras de 5, a 200 cm uma da outra |
| Movimento | Parados. Andar cancela um toque, e comparar quem corre com quem está parado mediria a corrida |

A ordem sorteada em blocos existe porque a máquina muda de ritmo ao longo dos minutos. Cada diferença é calculada dentro do bloco.

### A carga de toque

Cada personagem recebe um alvo próprio, a 80 cm à frente e 100 cm do piso. Um alvo só para todos seria recusado pela reserva. Os alvos existem nas quatro configurações, para a cena ser a mesma, e não têm malha: nada a desenhar nem em que esbarrar.

A 80 cm é preciso um passo. Por isso, toda configuração que toca começa com um planejamento e uma aproximação. O primeiro pedido de cada personagem é espalhado por 3 s: juntos, um quadro teria o custo de todos os braços e o seguinte o de nenhum. Depois, cada um repete assim que o corpo volta.

A medição só começa depois que todos tocaram ao menos uma vez, e cai numa parte diferente do ciclo a cada bloco. Se alguém não toca em 20 s, ou falha três vezes seguidas, o benchmark termina como `Blocked`, com o motivo, em vez de medir uma carga que não existe.

Três consequências para a leitura:

- **`C` e `D` misturam as etapas.** Alcance, contato e volta entram na mesma média. Quase não há espera: `counter_busy_share` ficou em 0,99.
- **O caminho da mão está sempre livre.** É o caso barato das conferências. Um lugar apertado custa mais.
- **Com vários personagens, cada um percebe também os alvos dos vizinhos**, que cabem no raio de 350 cm. Em `B_Idle`, a percepção custou por personagem 0,016 ms por quadro com um e com cinco, 0,037 com dez e 0,034 com vinte. Parte do aumento é o quadro mais longo: ela roda por segundo, e não por quadro.

## O que cada coluna mede

O benchmark grava um CSV, com uma linha por quadro, e um JSON, com o ambiente e os resumos.

| Coluna do CSV | Conteúdo |
|---|---|
| `arm`, `block`, `order` | Configuração, bloco e posição dela na ordem sorteada |
| `frame_ms` | Duração real do quadro |
| `game_ms`, `render_ms`, `rhi_ms`, `gpu_ms` | Tempo de cada thread e da GPU, informado pela engine. Vazio = não informado |
| `gc` | 1 se houve coleta de lixo no quadro. O relatório descarta esses quadros |
| `telemetry_ms` | Vazio neste benchmark: a telemetria está desligada |
| `counter_interaction_ms` | Tick do `HM Interaction`, inclusive o planejamento feito dentro dele |
| `counter_reach_ms` | Tick do `HM Reach`: medida do corpo, pés, olhar e trajetória da mão |
| `counter_perception_ms` | Atualização da percepção. Zero num quadro em que ninguém se atualizou |
| `counter_perception_queries` | Consultas de visão feitas no quadro |
| `counter_busy_share` | Parte dos personagens com interação em andamento ou braço voltando, de 0 a 1 |

As colunas `counter_` são **médias por personagem**, contadas pelos próprios componentes. `frame_ms` e `game_ms` são do quadro inteiro, com todos os personagens, a cena e o editor. Uma célula `counter_` vazia quer dizer indisponível. Em `A_None`, os componentes estão desligados e não há o que contar.

No JSON, cada configuração traz `interaction`:

| Campo | Conteúdo |
|---|---|
| `load`, `reachStyle` | Carga e estilo aplicados |
| `touchesWithPreparation` | Toques feitos, com os da preparação |
| `requestsWithoutTouch` | Pedidos que não chegaram ao contato. Foi zero em todas as configurações, com 5.200 toques |
| `internalCounters` | Resumo de cada contador: `mean`, `median`, `p95`, `p99`, `max` e outros |
| `internalCounters.planMs`, `planQueries` | Tempo e consultas **por planejamento**, e não por quadro. Incluem os da preparação, onde quase todos acontecem |

### O que os contadores deixam de fora

- **O começo do pedido.** `InteractWith` avalia, e às vezes planeja, na hora da chamada, fora do tick. Esse tempo entra em `game_ms` e em `planMs`, mas não em `counter_interaction_ms`.
- **A leitura da pose final** pelo `HM Reach` e a cópia das articulações pelo `HM Locomotion`. Elas continuam em `A_None`, então também não aparecem na diferença.
- **O tick do `HM Body Control`**, que só roda com regiões pedidas.
- **A animação.** Ela roda em outra thread.

Por isso, a soma dos contadores não é o custo do sistema. O custo real é a diferença entre configurações. Os contadores dizem onde ele está.

`A_None` também não é a fase 2: é o personagem de hoje, com os componentes parados. O custo de trazê-los não aparece neste benchmark.

## Quadro inteiro

Diferença para `A_None`, com intervalo de 95%, em ms por quadro, somados todos os personagens.

<!-- tabela 19.2 -->

| Personagens | `A_None`, quadro (ms) | `B_Idle` | `C_Realistic` | `D_Responsive` |
|---:|---:|---:|---:|---:|
| 1 | 11,66 | −0,23 (−0,32 a 0,06) | −0,04 (−0,32 a 0,26) | +0,02 (−0,13 a 0,30) |
| 5 | 12,79 | +0,31 (−0,11 a 0,63) | +0,14 (−0,10 a 0,32) | +0,22 (−0,07 a 0,46) |
| 10 | 14,21 | +0,62 (0,38 a 0,73) | +0,84 (0,08 a 1,08) | +0,60 (0,16 a 1,02) |
| 20 | 17,63 | +0,65 (0,40 a 0,90) | +1,07 (0,63 a 1,32) | +0,97 (0,65 a 1,31) |

`game_ms` repete o quadro inteiro: as diferenças dele se afastam destas no máximo 0,03 ms. Ele conta também a espera pela animação e pela renderização. O trabalho da *game thread* sai das capturas do Insights, uma por configuração, em ms por quadro. A espera entra pelo tempo exclusivo do cronômetro: o inclusivo conta também o que a thread executa enquanto espera.

<!-- tabela 19.3 -->

| Personagens | Medida | `A_None` | `B_Idle` | `C_Realistic` | `D_Responsive` |
|---:|---|---:|---:|---:|---:|
| 1 | Percepção, interação e alcance | 0,00 | 0,03 | 0,05 | 0,05 |
| 1 | Mundo inteiro (`UWorld_Tick`) | 2,69 | 2,67 | 2,78 | 2,77 |
| 1 | Só a espera (`WaitForTasks`) | 0,93 | 0,90 | 0,94 | 0,94 |
| 10 | Percepção, interação e alcance | 0,00 | 0,26 | 0,65 | não capturado |
| 10 | Mundo inteiro (`UWorld_Tick`) | 6,10 | 6,47 | 6,19 | não capturado |
| 10 | Só a espera (`WaitForTasks`) | 0,94 | 0,91 | 0,16 | não capturado |

- Fora da espera, o mundo de `C_Realistic` trabalha 0,09 ms a mais que o de `A_None` com um personagem, e 0,86 com dez. Com dez, os três componentes somam 0,65 desse total: o resto não foi isolado.
- Um intervalo que passa por zero não se distingue de zero. Com 1 e 5 personagens, nenhuma diferença do quadro se distingue. Com 10 e 20, todas se distinguem.
- Tocar mal se separa de perceber. Só acontece com 20 personagens: +0,33 ms (0,01 a 0,66) no *Realistic* e +0,37 (0,14 a 0,71) no *Responsive*. Pela mediana dos blocos, os dois intervalos passam por zero. Entre os dois estilos não há diferença que se possa medir.
- O custo de um personagem a mais é a inclinação entre os totais, e não o valor com um só, que inclui a cena e o editor. Entre 1 e 20, a interação acrescenta por personagem 0,05 ms (0,03 a 0,06) em `B_Idle`, 0,06 ms (0,02 a 0,08) em `C_Realistic` e 0,05 ms (0,03 a 0,07) em `D_Responsive`.
- Com dez personagens, a captura e os contadores não concordam sobre os três componentes: a captura dá 0,26 ms em `B_Idle` e 0,65 em `C_Realistic`, e os contadores, 0,40 e 0,46. A captura é uma só; os contadores vêm de 24 blocos.
- Tempos de threads diferentes não se somam para dar o quadro.
- Na medição da [fase 1](../07_PerformanceBaseline.md), a diferença entre configurações tinha resolução de cerca de ±0,2 ms. Aqui, com um personagem, ela vai de ±0,2 a ±0,3. Um custo menor que isso só aparece nos contadores e nas capturas.

## Custo por parte

### Contadores, por personagem

Média / p95, em ms por quadro. Fonte: `arms[].interaction.internalCounters`, no JSON.

<!-- tabela 19.4 -->

| Parte | `B_Idle`, 1 personagem | `C_Realistic`, 1 personagem | `D_Responsive`, 1 personagem | `C_Realistic`, 20 personagens |
|---|---:|---:|---:|---:|
| `HM Interaction` | 0,008 / 0,010 | 0,015 / 0,034 | 0,015 / 0,036 | 0,007 / 0,012 |
| `HM Reach` | 0,003 / 0,004 | 0,015 / 0,036 | 0,015 / 0,037 | 0,006 / 0,010 |
| `HM Spatial Awareness` | 0,016 / 0,119 | 0,020 / 0,122 | 0,020 / 0,121 | 0,031 / 0,081 |
| Consultas de visão por quadro | 0,03 / 0,00 | 0,03 / 0,00 | 0,03 / 0,00 | 0,05 / 0,15 |
| Tempo ocupado, de 0 a 1, só a média | 0,00 | 0,99 | 0,99 | 0,99 |

A percepção não trabalha em todos os quadros. A média por quadro serve para o orçamento. Com um personagem, o p95 cai num quadro em que ela trabalha. Com vinte, o p95 é o da média dos vinte no quadro, e não o de um personagem.

### Percepção

Lista os pontos no raio, dá as notas, avalia o alcance de até dois e confere a visão de até quatro. As notas são contas curtas e crescem com o número de pontos. As outras duas partes têm limite por atualização. Ver [03](03_TargetSelection.md#custo-por-fator).

Com um personagem em `B_Idle`, uma atualização custou 0,11 ms em média. Na captura do Insights, com os eventos nomeados ligados, foram 0,12, e cada consulta de visão custou 0,007.

### Solucionador de alcance

`HMReachSolver` é conta pura, sem consulta ao mundo. **Não tem contador nem trecho próprio no Insights.** O tempo dele aparece dentro de quem o chama:

| Quem chama | Quando | Onde o tempo aparece |
|---|---|---|
| Percepção | Até 2 avaliações por atualização, só de quem está perto e mudou | `counter_perception_ms` |
| Avaliação do pedido | No pedido e depois de cada aproximação | `game_ms`; `counter_interaction_ms` quando é no tick |
| Planejador | Até 48 por busca, mais as do próprio lugar | `planMs` |
| Alcance em andamento | Só se o alvo ou o ombro andou mais de 0,25 cm, a direção mudou ou os limites do tronco e da pelve mudaram | `counter_reach_ms` |

Cada busca de postura tem no máximo 26 iterações (`MaxIterations`). Uma solução repete a busca até quatro vezes para acomodar a mão ao antebraço, e até seis enquanto o punho não fecha. Procurar também para onde se mover, quando o alvo não é alcançável, custa cerca de dez avaliações, segundo o comentário do código. Durante o alcance essa busca fica desligada.

Custo de uma solução isolada: não medido, por falta de contador. O mais perto disso é o `planMs`, abaixo, que soma as avaliações de uma busca e as consultas ao mundo.

### Planejador de posição

É a conta mais cara, e não roda a cada quadro. Acontece quando o lugar atual não serve ou só serve com esforço acima de 0,55, depois de uma aproximação que não resolveu e quando o alvo se move no caminho.

<!-- tabela 19.5 -->

| Situação | Tempo por planejamento (ms) | Consultas por planejamento | Fonte |
|---|---:|---:|---|
| Piso livre, sem móvel, um personagem | 0,40 em média, 0,63 no pior | 24 em média, 26 no pior | Benchmark, 24 planejamentos |
| Aproximação de 200 cm, em HM_109 | 0,55 a 0,56 | 38 | `interaction.attempts`, no JSON do teste |
| Obstáculos, pior caso | 3,04, em HM_098, a coluna | 147, em HM_098, a coluna | Idem |
| Pior caso de HM_087 a HM_119, no *Realistic* | 4,21, em HM_117, a lata | 560, em HM_118, a prateleira | Idem |

Somando os quatro totais de personagens e os dois estilos, o benchmark fez 1.726 planejamentos, e o pior custou 0,73 ms.

As três últimas linhas da tabela vêm de testes com relógio sintético e outros programas abertos na máquina: servem de ordem de grandeza. O perfil é o *Realistic*, com 147 planejamentos: mediana de 0,48 ms e p95 de 2,99. Os piores tempos são de uma execução só: a mesma coluna custou 1,28 e 1,40 ms nas outras duas, com as mesmas 147 consultas. No *Responsive*, com 48, o pior tempo foi 3,99 ms, em HM_118, e o maior número de consultas, 1.021, em HM_103.

O teste só guarda o último planejamento de cada pedido, e só quando ele leva a andar ou virar. As 54 recusas do *Realistic* ficaram sem ele, inclusive as que procuraram uma posição e não acharam. O pior caso real pode ser maior.

Um planejamento cai inteiro num quadro só. Compare o pior caso com a duração do quadro, e não com o orçamento médio: 4,21 ms são 25% de um quadro de 16,7 ms.

### Pose

O tronco, a pelve, o olhar e a mão são calculados pelo nó `HM Body Mechanics`, em *worker thread*. O benchmark não o registra. Há três fontes:

| Fonte | O que dá |
|---|---|
| Telemetria, coluna `node_cost_ms` de `procedural.csv` | O nó, quadro a quadro. Inclui o custo de medir |
| HUD no modo técnico, linha *Custo do nó de pose* | O valor do instante |
| Unreal Insights, trecho `HumanMotion::BodyMechanics` | O nó dentro da avaliação da malha, com as outras partes da animação ao lado |

<!-- tabela 19.6 -->

| Nó de pose, um personagem | Mediana / p95 (ms) |
|---|---:|
| Parado, sem interação | 0,021 / 0,037 |
| Da preparação ao contato | 0,029 / 0,045 |
| Avaliação inteira da animação, a mais que `A_None` | −0,05 em média |

As duas primeiras linhas são das 3 sessões de HM_087 no *Realistic*, com 1.989 e 981 quadros, também com relógio sintético e outros programas abertos. A última é a do orçamento de 0,50 ms, e vem das capturas do Insights. Em ms por quadro, somados os personagens e um manequim do laboratório, presente em todas:

| *Worker thread* | `A_None` | `B_Idle` | `C_Realistic` | `D_Responsive` |
|---|---:|---:|---:|---:|
| Animação inteira, 1 personagem | 1,19 | 1,18 | 1,15 | 1,15 |
| … Motion Matching | 0,52 | 0,51 | 0,43 | 0,43 |
| … nó `HM Body Mechanics` | 0,02 | 0,02 | 0,03 | 0,03 |
| Animação inteira, 10 personagens | 21,33 | 21,21 | 15,66 | não capturado |
| … Motion Matching | 16,02 | 15,79 | 9,39 | não capturado |
| … nó `HM Body Mechanics` | 0,17 | 0,17 | 0,26 | não capturado |

O nó custa 0,01 ms a mais por personagem quando ele toca. O total não subiu: nas capturas com toque, o Motion Matching custou menos, embora tenha rodado em todos os quadros, e não em três de cada quatro. Com dez personagens, a diferença é maior. O motivo não foi isolado, e não há repetição que mostre quanto esses números variam.

## Consultas ao mundo

Estes são limites da configuração e do código, e não medições. Valores do perfil de alcance: os dois estilos usam os mesmos.

| Quem consulta | Quando | Limite por vez | Limite por segundo |
|---|---|---:|---:|
| Percepção, sem candidatos | 3 atualizações por segundo (`IdleRate`) | 4 (`MaxQueries`) | 12 |
| Percepção, com candidatos | 12 por segundo (`NearRate`) | 4 | 48 |
| Percepção, durante uma interação | 20 por segundo (`ActiveRate`) | 4 | 80 |
| Caminho da mão, antes de sair | A cada tentativa de alcance; outra vez se a primeira mão não passa e a outra serve | 300 (`PathBudget`) | |
| Caminho da mão, na ida | 12 conferências por segundo (`RecheckRate`) | 300 | |
| Braço em contato | 12 conferências por segundo | 3 | 36 |
| Caminho da volta | Uma vez, se não for urgente. Até quatro caminhos, até achar um livre | 300 | |
| Planejamento de posição | Quando o lugar não serve | 1.000 do corpo e 1.000 do braço (`PlanBudget`) | |

Os limites por segundo não contam as atualizações pedidas por `RequestRefresh` nem a do sumiço de um candidato.

| Conta | Custo no código |
|---|---|
| Conferência de um caminho livre | De 20 a 38 consultas com 7 amostras (`PathSamples`), segundo o comentário de `CheckReach`: até 4 por amostra, mais 2 onde a mão raspa no alvo e mais 2 por conferência extra do braço. Antes de sair, somam-se uma da cabeça e uma dos dedos por pose do braço conferida longe do contato |
| Desvios | Até 6 no começo do alcance (`MaxDetours`) e até 3 ao planejar (`StanceDetours`), além do caminho natural. Um candidato igual ao anterior é pulado, sem consultas |
| Uma posição conferida pelo planejador | Uma do piso, uma do espaço para o corpo, a varredura do caminho com as amostras de piso, uma da cabeça e os caminhos da mão |
| Uma busca de posição | Até 48 posições avaliadas (`MaxCandidates`) e 10 conferidas no mundo (`MaxValidated`), mais as do próprio lugar |
| Um pedido | Até 3 aproximações (`MaxApproaches`) e 8 replanejamentos por alvo que se move no caminho (`MaxReplans`), com ao menos 0,25 s entre eles |

As únicas consultas contínuas são as da percepção e, com a mão no alvo, as três do braço. Tudo o mais acontece uma vez por etapa ou enquanto a mão vai. As consultas da locomoção não entram nesta conta. A [fase 2.1](../Phase2_1/07_Performance.md) acrescentou a elas a procura de paredes perto dos pés.

Com o orçamento esgotado, a resposta é "não está livre". Ver [12](12_ObstacleAwareness.md#orçamento).

## Escalar para outros personagens

| Mecanismo | Situação |
|---|---|
| Frequência adaptativa | Existe: 3, 12 ou 20 atualizações por segundo, conforme a situação |
| Cache | Existe: o alcance só é refeito se algo mudou, e a visão vale por 0,35 s (`VisibilityLifetime`) |
| Distribuição entre quadros | Existe: personagens criados juntos não se atualizam no mesmo quadro |
| Desligar a percepção | `SetPerceptionEnabled(false)`, no `HM Spatial Awareness`. É do jogo decidir quando |
| Reduzir o ritmo | `NearRate`, `ActiveRate` e `MaxQueries`, em outro perfil de alcance |
| Desligar por distância ou relevância, sozinho | Não existe |
| Solucionador mais simples para figurantes | Não existe |

Um figurante que não interage não precisa dos três componentes ligados. `B_Idle` menos `A_None`, por personagem, diz quanto se ganha: 0,05 ms (0,03 a 0,06) de quadro.

## Cuidados ao ler o relatório

`hm_report.py benchmark` calcula as medianas, os percentis e as diferenças por bloco. Neste benchmark ele tem um limite: **não mostra os contadores.** As colunas `counter_` e o campo `interaction` não aparecem no relatório. Leia-os no JSON.

Nenhum par daqui serve de controle: as quatro configurações diferem na carga ou no estilo da interação, e o relatório as trata como diferentes.

## Repetir

No editor, com `L_HM_AnimationLab` aberto e fora do PIE. Uma bateria por vez, sem compilação ao mesmo tempo.

```python
import sys, unreal
sys.path.append(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Tools/Unreal")
import run_baseline
run_baseline.start_reach_benchmark()
```

O andamento fica em `Saved/HumanMotion/Reports/Phase3/benchmark_progress.json`, e as medidas, em `Saved/HumanMotion/Benchmarks/reach_01_*`, `_05`, `_10` e `_20`. Para cada CSV:

```powershell
python -X utf8 Tools\HumanMotion\hm_report.py benchmark Saved\HumanMotion\Benchmarks\<arquivo>.csv
```

Para abrir o custo da animação, capture uma configuração por vez com o Unreal Insights: `Trace.File`, canais `cpu,frame`, e `stat namedevents`. Uma configuração só se monta assim:

```python
arm = run_baseline.make_arm("C_Realistic", run_baseline.DERIVED, unreal.HMTelemetryLevel.OFF,
    load=unreal.HMInteractionLoad.REACHING, style="Realistic")
run_baseline.start_benchmark(blocks=2, frames=1500, name="traco_reach_C", arms=[arm])
```

Repita com `load=unreal.HMInteractionLoad.NONE` para a referência. A captura inclui a preparação de cada bloco. Os trechos do HumanMotion começam com `HumanMotion::`: `Perception`, `Interaction`, `InteractionPlan` (dentro de `Interaction`, ou fora dele no começo do pedido), `Reach` e `BodyMechanics`.

O arquivo guarda também os 8 a 10 s anteriores ao comando, e os cronômetros de animação da engine só existem depois de `stat namedevents`. Divida a soma deles pelos quadros em que aparecem, e não por todos os do trecho: em `A_None`, são 1.640 de 2.127. Os trechos do HumanMotion e o `UWorld_Tick` existem em todos os quadros. Os eventos nomeados encarecem tudo um pouco: as capturas servem para comparar colunas, não como custo absoluto.

Só compare custos da mesma sessão do editor: entre sessões, os mesmos sistemas já variaram de 24% a 50%. O executor de testes impede que o editor caia para 3 quadros por segundo quando perde o foco; um script próprio precisa cuidar disso.

## O que não é medido

- **Dispersão das capturas.** Há uma por configuração: não se sabe quanto a animação varia de uma para outra.
- **O solucionador sozinho.** Não tem contador.
- **Sistema ligado sem nenhum alvo por perto.** Em `B_Idle` há sempre um alvo a 80 cm. O caso sem alvos só aparece nas capturas da [locomoção](../Phase2_1/07_Performance.md#metas), com o personagem correndo: a percepção cai para 3 atualizações por segundo, e os três componentes somam 0,01 ms por quadro. Parado, não foi medido.
- **Alcance e contato em separado.** `C` e `D` dão a mistura do ciclo.
- **Personagens em movimento, alvos móveis e obstáculos.** O benchmark roda parado e com o caminho livre. Os testes dão só o tempo de cada planejamento.
- **Visuais e HUD.** Estão desligados. Na fase 1, o HUD técnico custou mais que a telemetria inteira.
- **Memória e alocações.** `Watch-Editor.ps1` registra a memória do processo do editor, que inclui tudo o mais. Não há contagem de alocações.
- **Jogo empacotado, outra máquina e rede.**
