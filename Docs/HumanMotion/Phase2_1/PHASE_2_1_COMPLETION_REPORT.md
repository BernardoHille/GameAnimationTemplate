# Relatório de conclusão da fase 2.1

27/12/2026 · branch `feature/humanmotion-spatial-interaction` · ponto de retorno: tag `humanmotion-phase-2-complete`

## 1. Resumo

A fase 2.1 trata as pendências da fase 2 antes da interação com objetos: a parada que dependia da taxa de quadros, as viradas que arrastam o pé, o posicionamento preciso e a comparação com o original em velocidades iguais. A parada e o posicionamento estão resolvidos. **As metas de arrasto dos pés não foram cumpridas**, nem nas viradas, nem nos deslocamentos curtos.

| Pergunta | Resposta |
|---|---|
| Por que o HM_033 falhava conforme a taxa de quadros? | A animação escolhida era a mesma em todas as taxas. A parada casada com ela alongava a frenagem num toque curto, de 640 para 416 cm/s²: 0,24 s para parar, numa pausa de 0,25. A taxa só decidia de que lado dessa margem cada toque caía. Corrigido sem mudar o teste nem a inércia: o *Realistic* passa em 10 dos 11 relógios, e o *Responsive*, em todos. Com quadros de 100 ms, o *Realistic* ainda falha |
| As viradas estão resolvidas? | **Não por inteiro.** Nos dois perfis, o corpo responde e assume a direção no prazo em todas as viradas. No *Realistic*, ao virar de 90 a 180° e reduzir a marcha, ele agora usa a animação da velocidade que traz em 17 das 20 viradas de HM_054 e HM_056. O arrasto dos pés não cumpre as metas: em cada perfil, só 4 das 13 situações ficam dentro delas. No *Realistic*, eram 5 antes. De 120 a 150°, o *Realistic* não tem animação de virada: é limitação de assets |
| O personagem consegue parar num ponto exato? | Sim, por entrada de movimento e sem teleporte: 0,5 cm de erro de 10 a 150 cm, nos dois perfis. Ao terminar, um pé ainda arrasta |
| A melhora da fase 2 vinha só de andar mais devagar? | Não. Só mais devagar, o original desliza mais em 9 dos 12 testes. Na mesma velocidade, o *Realistic* desliza menos que ele em 11 dos 12. Na velocidade e com as animações do original, a mecânica do *Realistic* melhora 10 testes e piora os dois de virada |
| Algo que funcionava deixou de funcionar? | A 60 quadros por segundo, HM_001 a HM_050 não têm falha funcional, nem antes nem depois. Mas os pés arrastam mais em alguns casos: no *Responsive*, numa série de toques curtos (HM_033); no *Realistic*, em HM_053, HM_054, HM_058, nas inversões de 180° e ao alternar 180° a cada 0,2 s (HM_062) |

### Antes e depois

<!-- tabela 00.1 -->

| Realistic, relógio sintético | Antes | Depois |
|---|---:|---:|
| HM_033: relógios em que passa em todas as execuções | 4 de 11 | 10 de 11 |
| Transições de virada dentro das três metas de arrasto | 5 de 13 | 4 de 13 |
| Arrasto nas viradas, HM_051 a HM_061: média / p95 / pior (cm) | 2,9 / 8,3 / 105,3 | 2,9 / 8,4 / 78,5 |
| Prazo para assumir a direção ao virar e reduzir a marcha | HM_054 fora, HM_056 fora | HM_054 no prazo, HM_056 no prazo |
| Maior erro de posição, de 10 a 150 cm | 0,5 cm | 0,5 cm |
| Falhas funcionais, HM_001 a HM_050 | 0 | 0 |
| Falhas funcionais, HM_051 a HM_086 | 3 | 0 |

A média e o p95 do arrasto não mudaram, e o pior caso caiu. Os apoios acima de 10 cm foram de 41 em 925 para 43 em cerca de 920, por execução. Contando só o que se arrasta com a sola no chão, a média caiu de 2,6 para 2,0 cm e o pior caso, de 105,3 para 37,8; o p95 não mudou. A situação que deixou de cumprir as metas é HM_058, soltar a entrada e correr em outra direção.

O "antes" do HM_033 e de HM_001 a HM_050 é o estado da fase 2. O das viradas é uma compilação posterior, já com a correção do HM_033. As falhas funcionais são contadas a 60 quadros por segundo. No *Responsive*, a versão final tem uma, em HM_084.

## 2. O que foi entregue

| Entrega | Situação | Onde |
|---|---|---|
| Relógio sintético nos testes, de 24 a 144 quadros por segundo, variável e com engasgos | Funcionando | [02](02_FrameRateIndependence.md) |
| Causa do HM_033 demonstrada por ablação, e corrigida | Funcionando: 10 de 11 relógios no *Realistic*, 11 de 11 no *Responsive* | [02](02_FrameRateIndependence.md) |
| Frenagem casada sem degraus | Funcionando | [02](02_FrameRateIndependence.md) |
| Bancos de virada por faixa de velocidade, giro acima do limite e passo curto do pé solto | Funcionando. HM_054 e HM_056 passaram a cumprir o prazo de direção; as metas de arrasto continuam fora | [03](03_PivotAndDirectionReversal.md) |
| Deslocamento preciso de 5 a 150 cm, com orientação final e cancelamento imediato | Funcionando. O arrasto dos pés no fim passa da meta | [04](04_MicroLocomotion.md) |
| Busca do piso que não põe o pé em cima de móveis | Funcionando nos dois perfis. Um tampo entre 45 e 50 cm acima do pé ainda pode passar por degrau | [05](05_StairsAndGroundAdaptation.md) |
| 36 testes de movimento e 23 de unidade | Escritos e em uso | [06](06_RegressionTests.md) |
| Comparação com velocidades iguais e 12 ablações | Medidas em tempo real: 216 resultados na comparação e 156 nas ablações | [01](01_BaselineAndMethodology.md) |
| Revisão visual | Quatro ciclos por IA, contados com os da fase 3. Nenhuma pessoa avaliou os vídeos | [08](08_VisualReview.md), [20 da fase 3](../Phase3/20_VisualReview.md) |

## 3. Problemas encontrados e o que foi feito

| Problema | Causa | Solução |
|---|---|---|
| Toques curtos não paravam em certas taxas de quadros | Frenagem alongada para acompanhar uma passada que não tinha começado | O alongamento só vale depois da primeira passada, e não vale quando a parada da animação está fora de alcance |
| A frenagem alternava de um quadro para o outro | A raiz da animação, a 30 quadros por segundo, lida a 60 | Leitura numa janela de um quadro da animação |
| Virar vindo do *sprint* arrastava o pé por até 105 cm | Banco de virada escolhido pela marcha pedida, e não pela velocidade | Faixas de velocidade. O pior caso ainda é de 63 cm |
| Ao virar 30 ou 45° e reduzir a marcha, o corpo demorava a virar: meio segundo depois, a direção só tinha mudado de 10 a 22° | O CharacterMovement pula o termo de giro acima do limite de velocidade | O componente o aplica |
| O pé solto pela trava raspava no chão | Era puxado rente ao piso | É erguido até 5 cm |
| Ao parar diante de um bloco ou de uma parede, a ponta do pé entrava nela | A busca do piso parte de cima, e não vê uma parede alta | Um traço na altura da ponta acha a face, e o passo encurta até ela |
| O pé subia numa mesa ao lado | A busca do piso, do template, parte de 75 cm acima do pé | Parte de 50 cm, nos dois perfis |
| Caminhada lenta rápida demais com a caminhada travada | A velocidade saturava no ponto em que começaria a corrida | A caminhada usa o curso inteiro da alavanca |

## 4. Classificação

`PASS`, `PASS WITH LIMITATIONS`, `KNOWN ASSET LIMITATION`, `FAIL`, `BLOCKED` ou `NOT TESTED`. As medidas são da compilação de 27/12/2026, 04:17 UTC, sobre o commit `07acacd`. As baterias registram de 3 a 5 arquivos de `Plugins` e `Tools` ainda sem commit: ver [01](01_BaselineAndMethodology.md#procedência-de-cada-medição).

| Item | Classificação | Evidência |
|---|---|---|
| Compilação sem avisos | PASS | Compilação completa da versão final, sem avisos do projeto |
| `HumanMotion.Core`, 168 testes | PASS | 168 aprovados em 27/12/2026 |
| Regressão, HM_001 a HM_050 | PASS WITH LIMITATIONS | Nenhuma falha funcional, a 60 quadros por segundo. *Realistic*: 46 aprovados, 2 com limitação conhecida e 2 com ressalva. *Responsive*: 45 aprovados e 5 com limitação conhecida. Nele, os pés do HM_033 pioraram: o maior apoio foi de 3,4 para 24,4 cm, ou 9,7 só com a sola no chão. [06](06_RegressionTests.md) |
| Consistência entre taxas de quadros, HM_033 | PASS WITH LIMITATIONS | A resposta aos toques passa em 10 de 11 relógios no *Realistic* e em 11 no *Responsive*. Na descida da escada, o deslizamento do *Realistic* ainda depende da taxa: 1,2 cm a 30 quadros por segundo e 14,9 a 144. [02](02_FrameRateIndependence.md) |
| HM_033 com quadro de 100 ms sobre a soltura | *Realistic*: FAIL. *Responsive*: PASS | Reprovado nas 3 execuções do *Realistic*. Em cada uma, um toque não cabe na pausa que sobra: é limite do teste. Em duas, o toque seguinte também falha, e aí o limite não explica tudo. [02](02_FrameRateIndependence.md) |
| Tempo real, de 24 a 144 de teto | PASS WITH LIMITATIONS | 80 de 80 aprovados, no *Realistic*. Os tetos de 90, 120 e 144 pararam em 85 ou 86 quadros por segundo: acima disso, só o relógio sintético mediu. [02](02_FrameRateIndependence.md) |
| Viradas de 15 a 90° | PASS WITH LIMITATIONS | Resposta e direção no prazo, nos dois perfis. No *Realistic*, somando os ângulos, a média e o p95 cumprem as metas, e o pior apoio, de 43 cm, não. Acima de 10 cm, são 11 de 475 por execução, contra 9 antes. No *Responsive* é igual: o pior é de 41 cm, com 6 de 408 acima de 10. [03](03_PivotAndDirectionReversal.md) |
| Viradas de 120 a 150° | Resposta e direção: PASS. Pés no *Realistic*: KNOWN ASSET LIMITATION. Pés no *Responsive*: PASS WITH LIMITATIONS | *Realistic*: 26 de 290 apoios acima de 10 cm por execução, contra 28 antes. Desses 26, 18 arrastam com um clipe de virada de 90 ou de 180°. *Responsive*, que tem animação de 135° andando e correndo: 15 de 274, e o pior é de 73 cm. [03](03_PivotAndDirectionReversal.md) |
| Inversão de 180° | Resposta e direção: PASS. Pés: FAIL | Resposta e direção no prazo, nos dois perfis. Os pés estão fora das três metas nos dois, e também do p95 com a sola no chão. No *Realistic*, pioraram: a média foi de 2,6 para 3,9 cm, e os apoios acima de 10 cm, de 3 em 94 para 5 em 90. Para esse ângulo existe animação. [03](03_PivotAndDirectionReversal.md) |
| Mudanças rápidas e repetidas, HM_062 | Resposta: PASS. Pés: FAIL | Continua controlável. Os pés passam de todas as metas nos dois perfis: o pior apoio é de 59 cm no *Realistic* e de 129 no *Responsive*. Alternando 180° a cada 0,2 s, o *Realistic* piorou, de 23 para 46 cm. [03](03_PivotAndDirectionReversal.md) |
| Prazo de direção em HM_054 e HM_056 | PASS | Todos os ângulos no prazo, nos dois perfis, sem mudar o critério. Antes, no *Realistic*, os dois testes falhavam a 30 e 45°. [03](03_PivotAndDirectionReversal.md) |
| Microdeslocamentos: posição e orientação | PASS | 0,5 cm e 0,0° de erro, nos dois perfis; a meta é 2 cm. O pedido de 5 cm não move a cápsula, de propósito. [04](04_MicroLocomotion.md) |
| Microdeslocamentos: pés | FAIL | Com a sola no chão, o p95 em HM_063, HM_064 e HM_065 é de 10,5, 9,6 e 7,8 cm no *Realistic*, e de 11,1, 10,1 e 8,1 no *Responsive*. Contando tudo, vai de 27 a 38 cm. O limite é 6. [04](04_MicroLocomotion.md) |
| Escadas e rampas, *Realistic* | PASS WITH LIMITATIONS | HM_076 a HM_086: 9 aprovados. HM_078 e HM_084 ficam com ressalva. [05](05_StairsAndGroundAdaptation.md) |
| Escadas e rampas, *Responsive* | FAIL | 9 aprovados e HM_085 com ressalva. **HM_084 é falha funcional**: na rampa de 30°, a pelve desce a 309 cm/s, para um limite de 300. O original faz 302. HM_078 é aprovado, mas deixa um pé de 9 a 11,3 cm acima do degrau com o corpo parado, e nenhum critério acusa. [05](05_StairsAndGroundAdaptation.md) |
| Passada em escada | KNOWN ASSET LIMITATION | [05](05_StairsAndGroundAdaptation.md) |
| HM_026 e HM_042 | PASS WITH LIMITATIONS | No *Realistic*, 3,10 e 3,03 cm por apoio, para um limite de 3, como na fase 2. No *Responsive*, aprovados. [06](06_RegressionTests.md) |
| Transições de marcha, círculos, oito e zigue-zague | PASS WITH LIMITATIONS | HM_067 a HM_075, sem falha funcional. *Realistic*: 5 aprovados e 4 com ressalva. *Responsive*: 6 e 3. [06](06_RegressionTests.md) |
| Identidade dos três perfis | PASS | Com tudo desligado, o personagem repete o original: nos 12 testes, nenhuma mediana de deslizamento difere em mais de 0,03 cm. Em HM_006, o *Realistic* corre a 375 cm/s e para em 93 cm; o *Responsive*, a 500 e em 65. A revisão visual não comparou os perfis entre si. [01](01_BaselineAndMethodology.md) |
| Desempenho: resposta visual | PASS | Até 33 ms a mais no *Realistic* e nada no *Responsive*, em 12 testes. A meta é até 50. [07](07_Performance.md) |
| Desempenho: metas da *game thread* e da animação | PASS WITH LIMITATIONS | Com um personagem, 0,10 ms a mais na *game thread*, para um limite de 0,30, e 0,25 a mais na animação, para um limite de 0,75. É uma captura do Unreal Insights por configuração, sem repetição. O `game_ms` do benchmark sobe 0,37, acima dos 0,30, mas conta também a espera. Com dez, a animação do *Realistic* custa 1,41 ms a mais por personagem. [07](07_Performance.md) |
| Revisão visual por IA | PASS WITH LIMITATIONS | Às cegas contra a fase 2, com três revisores: toques curtos melhores, viradas de 90 e 180° empatadas, descida da escada com vantagem pequena. Os deslocamentos curtos têm as piores notas, 4,2 e 5,5. As viradas de 120 a 150° não entraram na comparação. [08](08_VisualReview.md) |
| Revisão visual humana | NOT TESTED | [08](08_VisualReview.md) |
| Assets originais | PASS | `Test-Integrity.ps1` em 27/12/2026: 3.909 arquivos, nenhum modificado, removido ou novo |
| Reinicialização do editor | PASS | Depois de fechar e reabrir, às 06:58: `HumanMotion.Core` com 168 de 168, e 13 testes de movimento, 6 de locomoção e 7 da interação, com a mesma situação e as mesmas medidas. Entre as duas compilações só mudou o código de carga dos testes da interação |
| Jogo empacotado | PASS WITH LIMITATIONS | A versão final foi empacotada em Win64 Development, sem erro no empacotamento. O único aviso é o do plugin `Fab`, da Epic, na compilação. Ela abriu no laboratório: o personagem anda, toca, cancela e muda de perfil. Nada foi medido nela. [09](09_KnownLimitations.md) |
| Rede e controle físico | NOT TESTED | [09](09_KnownLimitations.md) |

### Portão para a fase 3

| Critério | Situação |
|---|---|
| A locomoção está funcional | No *Realistic*, sim: nenhuma falha funcional em HM_001 a HM_086, a 60 quadros por segundo. No *Responsive*, há uma, em HM_084 |
| Nenhuma regressão crítica | Cumprido. A 60 quadros por segundo, nenhuma falha funcional em HM_001 a HM_050, antes ou depois, nos dois perfis. As pioras são de arrasto dos pés, e estão na seção 6. Em HM_051 a HM_086, o *Responsive* não tem medida anterior |
| Nenhuma instabilidade estrutural | Cumprido. As baterias finais rodaram numa só sessão do editor, de cinco horas e meia, com mais de 1.100 testes executados, sem queda e com saída normal. A memória privada era de 11.330 MB às 02:10 e de 11.555 às 05:11 |
| O comportamento temporal está corrigido, ou a causa restante está isolada | Em parte. Na resposta à entrada, sim: a causa do HM_033 foi demonstrada e corrigida. No deslizamento dos pés do *Realistic* ao descer escada, não: ele cresce com a taxa, e o motivo não foi isolado |
| O controle corporal está operacional | Cumprido. Os 21 testes de `HumanMotion.Core.BodyControl` passam na versão final |
| Os perfis anteriores continuam disponíveis | *Original*, *Realistic* e *Responsive*, na tecla **L** |
| O projeto compila | Cumprido, sem avisos do projeto |

Dois critérios não estão cumpridos por inteiro: a locomoção no *Responsive* e o comportamento temporal dos pés. Aceitá-los como limitação é decisão do proprietário.

## 5. Desempenho

Com um personagem, o quadro do *Realistic* é 0,42 ms mais longo que o do original (0,23 a 0,60). Na fase 2 eram 0,39 (0,32 a 0,48): nenhuma mudança que se possa medir. Esses números usam a mediana de cada bloco. Pela média, a diferença é de 0,41 ms, e o intervalo encosta em zero (0,00 a 0,73). Com dez, são 2,00 ms, 0,20 por personagem. No *Responsive*, a diferença não se distingue de zero com um personagem. Com cinco, subiu de 0,10 para 0,40 ms, e a causa não foi isolada.

As três metas foram cumpridas com um personagem. A da resposta visual, nos 12 testes medidos. As outras duas se apoiam em uma captura do Unreal Insights por configuração, sem repetição:

- **Game thread:** 0,10 ms a mais de trabalho, para um limite de 0,30. O benchmark dá 0,37 (0,26 a 0,56) porque conta também a espera. Na captura, o mundo inteiro sobe 0,31 ms, e 0,26 são espera. Sobram 0,05. Os 0,10 são a soma das partes medidas uma a uma, e vale aqui o valor maior.
- **Animação:** de 1,05 para 1,30 ms, 0,25 a mais, para um limite de 0,75. Com dez personagens, a soma vai de 12,0 para 26,1 ms: 1,41 a mais por personagem. A meta é só do personagem principal.

A versão final traz junto a percepção e a interação da fase 3, sem nenhuma ação em curso. Na captura, elas custam 0,01 ms na *game thread*.

As consultas novas ao mundo são as que procuram uma parede perto dos pés e a que confere se um desnível de mais de 26 cm tem um vão embaixo. Detalhes em [07_Performance.md](07_Performance.md) e [05_StairsAndGroundAdaptation.md](05_StairsAndGroundAdaptation.md).

## 6. O que ficou faltando

- **Arrasto nas viradas.** As metas não foram cumpridas em nenhum dos dois perfis. No *Realistic*, HM_053, HM_054, HM_058, as inversões de 180° e a alternância de 180° a cada 0,2 s (HM_062) pioraram. As correções entraram juntas, e a origem da piora não foi isolada.
- **Deslizamento que cresce com a taxa de quadros**, no *Realistic*, na descida da escada. O motivo não foi isolado.
- **Animações.** Viradas de 135° no estilo Relaxed, viradas com redução de marcha e escada, um degrau por passo. Listas em [03](03_PivotAndDirectionReversal.md) e [05](05_StairsAndGroundAdaptation.md).
- **Passos de ajuste** de 10 a 30 cm, para o fim dos deslocamentos curtos. Hoje os pés não cumprem a meta, e o template não tem esses passos.
- **HM_084**, a rampa de 30°. No *Responsive*, a descida da pelve é falha funcional. Nos dois perfis, o pé anda 4,8 cm por apoio, para um limite de 3. Nenhum ajuste foi feito, e a causa não foi isolada.
- **HM_078.** No *Realistic*, segue com ressalva por um erro da medida, explicado em [05](05_StairsAndGroundAdaptation.md): o pé está assentado. No *Responsive*, um pé fica no ar com o corpo parado, e o teste precisa de um critério que acuse isso.
- **HM_033 no *Responsive***: a resposta é a mesma, mas algum apoio passa de 10 cm em 9 dos 11 relógios, contra 5 antes. A causa não foi isolada.
- **Mais medidas de custo.** As capturas do Unreal Insights não foram repetidas, o *Responsive* com dez personagens não foi capturado, e o custo durante uma virada não foi medido.
- **Revisão humana** dos vídeos.
- **Jogo empacotado.** A versão final abre e funciona, mas nenhum teste e nenhuma medida de custo foi feita nela.
- **Rede e controle físico.** Não testados.

Todas as limitações estão em [09_KnownLimitations.md](09_KnownLimitations.md).

## 7. Arquivos

| Onde | O que mudou |
|---|---|
| `Plugins/HumanMotion/Source/HumanMotion/…/Locomotion` | Parada, giro acima do limite, `MoveTo`, giro no lugar, `HMPreciseMove` |
| `Plugins/HumanMotion/Source/HumanMotion/…/Animation` | Faixas de velocidade nos bancos, trajetória com parada e giro planejados, passo curto |
| `Plugins/HumanMotion/Source/HumanMotionTests` | HM_051 a HM_086 e os testes de unidade |
| `Plugins/HumanMotionGASP` | Perfis, conjunto de animações e Animation Blueprint, todos gerados por script |
| `Tools/Unreal/build_locomotion.py` | Valores dos perfis e dos bancos |
| `Tools/Unreal/run_phase21.py` | As baterias desta fase |
| `Tools/HumanMotion/hm_pivots.py` | Relatório das viradas |

O Animation Blueprint derivado sobrescreve agora cinco funções do pai, e não quatro: entrou `ShouldTurnInPlace`, para o giro no lugar pedido por `MoveTo`.

## 8. Desligar e voltar

| Para | Faça |
|---|---|
| Jogar com o movimento da Epic | Tecla **L** até *Original*, ou `hm.Locomotion.Profile Original` |
| Desligar uma parte | **I** escolhe a funcionalidade e **Y** a desliga, ou `hm.Locomotion.Feature <nome> 0` |
| Desligar por código | `SetFeatureEnabled`, no componente **HM Locomotion** |

| Mudança desta fase | Funcionalidade que a desliga | Parâmetro |
|---|---|---|
| Parada curta e leitura da raiz | `Braking` | `bMatchStopAnimation`, `MinMatchScale` |
| Giro acima do limite de velocidade | `CurveCorrections` | `TurnAcceleration` da marcha |
| Bancos de virada por velocidade | `MotionMatching` | Entradas de `DA_HM_MotionSet_Relaxed` |
| Trava, mola das paradas e busca de 50 cm | `FootStabilization` | `PLANT`, `UNPLANT_SPRING` e `FLOOR_SEARCH`, em `build_locomotion.py` |
| Passo curto | `FootStabilization` | `StepOutLift = 0` desliga só ele |
| `MoveTo` | Só age quando chamado | — |

Os perfis são gerados por script. Um valor ajustado à mão no asset se perde na próxima execução: leve-o para `build_locomotion.py`.

Para voltar o repositório à fase 2, sem perder esta branch:

```powershell
git switch --detach humanmotion-phase-2-complete
```

A tag `humanmotion-phase-2-1` marca o commit que fecha esta documentação. As duas fases foram feitas juntas: ele já contém o código da fase 3.
