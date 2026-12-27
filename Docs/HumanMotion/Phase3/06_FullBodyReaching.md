# Alcance de corpo inteiro

O avaliador, descrito em [04_ReachabilitySolver.md](04_ReachabilitySolver.md), calcula uma postura: quanto o tronco gira, quanto a pelve se desloca, onde ficam ombro, cotovelo e punho. Este documento descreve como essa postura chega à pose do personagem sem substituir a animação que está tocando.

A pose passa por um caminho só. O `UHMReachComponent` faz pedidos ao `UHMBodyControlComponent`, descrito em [../Phase2/08_BodyControlArchitecture.md](../Phase2/08_BodyControlArchitecture.md), e o nó `HM Body Mechanics` os aplica no pós-processamento da malha. Não há segundo sistema de prioridades nem camada nova no Animation Blueprint.

## Da solução à pose

```mermaid
flowchart LR
    I[HM Interaction] --> R[HM Reach]
    R --> B[HM Body Control]
    B --> L[HM Locomotion]
    L -->|cópia por valor| N[Nó HM Body Mechanics]
    N --> P[Pose final]
    P -->|erro medido| R
    N -->|corpo sem os pedidos| R
```

Os quatro componentes atualizam nesta ordem, antes da animação. O pedido de um quadro entra na pose do mesmo quadro. O nó roda em outra thread e recebe só uma cópia dos valores.

Duas informações voltam para o quadro seguinte:

- a pose do corpo **sem** os pedidos, de onde saem as medidas do corpo em pé;
- a posição da mão na pose final, de onde sai o erro de contato. Veja [11_ContactAndAlignment.md](11_ContactAndAlignment.md).

A primeira é lida antes dos pedidos de propósito. Se o avaliador medisse o corpo já inclinado, somaria uma inclinação à outra a cada quadro.

## O que é pedido

Um alcance em andamento tem quatro pedidos, com a prioridade `BodyPriority` do perfil (20).

| Região | Modo | O que leva |
|---|---|---|
| `LeftArm` ou `RightArm` | `Override` | Alvo do punho, orientação da mão, direção do cotovelo e deslocamento do ombro |
| `Spine` | `Additive` | `TrunkTurn`: inclinação lateral, inclinação para a frente e giro |
| `Pelvis` | `Additive` | `PelvisOffset`: deslocamento em cm. `bPlantFeet`: segurar os pés onde estão |
| `Head` | `Override` | Ponto para onde olhar. Veja [09_GazeAndAnticipation.md](09_GazeAndAnticipation.md) |

O braço livre não é pedido. Continua com a locomoção, com respiração e balanço.

Se outro sistema já ocupa um braço com precedência, só o outro é avaliado. Sem outro permitido pelo ponto e pelo pedido, o alcance não começa e o motivo é `HandBusy`. Se o braço é tomado no meio, a interação termina com `Interrupted`, e o corpo é solto em `Timing.UrgentCancelTime`.

`BeginReach` recusa um alcance enquanto outro está em andamento, inclusive na volta. Quem pede pela Interaction não precisa cuidar disso: o pedido espera o braço voltar. Veja [07_HandSelection.md](07_HandSelection.md).

## Ordem no nó

O nó vem depois do Animation Blueprint principal, e portanto depois da trava de pés do template.

| Ordem | Etapa | O que faz |
|---|---|---|
| 1 | Pés parados | Fixa o lugar de cada pé, se um pedido tem `bPlantFeet` |
| 2 | Mecânica corporal da fase 2 | Postura, inclinação, respiração e estabilização da cabeça |
| 3 | Leitura do corpo | Copia as articulações para o avaliador |
| 4 | Pelve e tronco | Desloca a pelve e reparte `TrunkTurn` entre pelve e coluna |
| 5 | Pernas | Leva cada perna ao pé fixado ou, sem ele, ao pé da animação |
| 6 | Cabeça | Volta o rosto para o alvo |
| 7 | Braço | Leva o ombro, depois a mão, e resolve o cotovelo |

A ordem vai do centro para as pontas. Cada etapa encontra pronto aquilo de que depende: o braço só é resolvido quando o ombro já está no lugar final. As pernas vêm antes dele porque podem fazer a pelve ceder, e isso leva o ombro junto.

Os pedidos valem com qualquer perfil de locomoção, também com o *Original*. O perfil *Original* desliga a etapa 2, e não as outras.

## Tronco

O giro é um vetor de três ângulos no referencial do corpo. Ele é repartido entre a pelve e os ossos da coluna.

| Eixo | Pelve | Coluna |
|---|---|---|
| Inclinar para o lado | 20% | Um pouco mais na lombar que no tórax |
| Inclinar para a frente | 50% | Concentrado na lombar |
| Virar | 25% | Concentrado no tórax |

Quem se inclina para uma mesa dobra o quadril tanto quanto a coluna. Quem se vira com os pés parados gira o tórax, porque a lombar quase não gira nesse eixo.

A mesma função, `HumanMotion::BodyMechanics::GetTrunkShare`, é usada no avaliador e na pose. O ombro que a conta previu é o ombro que o personagem terá. Com duas repartições diferentes, a mão chegaria ao lado do alvo.

Inclinar o tronco leva junto os braços e o rosto. Dois ajustes evitam que ele pareça uma peça única:

- os braços desfazem 75% da inclinação e continuam pendurados;
- a cabeça desfaz 50% da inclinação, e o rosto não aponta para o chão.

Virar é diferente: braços e rosto vão junto.

### Limites da postura

Vêm de `FHMReachLimits`, no perfil. Os principais:

| Propriedade | Padrão | Limita |
|---|---|---|
| `MaxTwist` | 42° | Giro do tronco |
| `MaxForwardLean` | 62° | Inclinação para a frente |
| `MaxBackwardLean` | 6° | Inclinação para trás |
| `MaxSideLean` | 14° | Inclinação lateral |
| `MaxPelvisDrop` | 0,56 da perna | Quanto a pelve desce dobrando os joelhos |
| `MaxPelvisShift` | 14 cm | Deslocamento horizontal da pelve |
| `MaxClavicle` | 14° | Quanto a clavícula leva o ombro |
| `MaxExtension` | 0,95 do braço | Extensão máxima |
| `MinBalanceMargin` | 1,5 cm | Folga entre o centro de massa e a borda da base de apoio |

O equilíbrio é uma conta geométrica com as massas de cada parte do corpo, feita antes do movimento. Não é simulação física: o personagem não cai nem se corrige se algo o empurra. A conta está em [08_WeightShiftAndBalance.md](08_WeightShiftAndBalance.md).

## Pés travados

Os pés não saem do lugar durante o alcance. O pedido da pelve leva `bPlantFeet`, e o nó segura cada pé onde ele está na pose quando a trava começa. O pé fica ali mesmo que a animação de repouso troque ou balance.

O alcance liga `bPlantFeet` quando todas estas condições valem (`UHMReachComponent::CanPlantFeet`):

- no chão, sem entrada do jogador e a menos de 10 cm/s;
- sem giro parado do corpo em andamento;
- fora de um piso com mobilidade `Movable`, mesmo parado. Se ele andar, o pé preso a um ponto do mundo ficaria para trás.

O nó também confere o chão, a velocidade de até 10 cm/s e se houve teleporte.

| Situação | O que o pé faz |
|---|---|
| Preso | Fica no mesmo ponto do piso |
| Solto com o corpo parado | Leva consigo a diferença até a animação e a desfaz em 0,45 s (`PlantReleaseTime`) |
| Solto com o corpo saindo ou no ar | O mesmo, em 0,15 s (`PlantStepTime`) |
| A animação leva o pé a mais de 14 cm ou 40° dali | Solta e vai com ela |

A pelve pode descer, deslocar-se e girar, e cada perna é resolvida de novo do quadril até o pé.

- A perna parte da pose recebida, e não da que a pelve arrastou. O joelho não herda o giro do quadril.
- Se a pelve se afasta tanto que a perna passaria de 0,99 do comprimento, ela desce o que falta, até 8 cm. Essa descida não tem mola: um quadro de atraso já seria um escorregão.
- O avaliador recusa posturas que esticariam uma perna além de 0,985 do comprimento. A descida é o último recurso.
- **O calcanhar sobe quando o tornozelo não dá conta.** Com o quadril baixo, a canela tombaria sobre o pé além do que uma pessoa consegue. Passados 38° (`AnkleRange`), com uma curva de 8° para cada lado, o pé gira sobre a bola e a ponta fica onde pousou. O ângulo vem de uma bisseção (`GetHeelRise`). A pelve, o tronco e a mão não mudam: a conta do alcance continua valendo.

O alcance também só começa com os dois tornozelos parados. As condições estão em [05_ApproachAndStancePlanning.md](05_ApproachAndStancePlanning.md).

Fora de um alcance, quem trava os pés é o template. O que a fase 2 mudou nele está em [../Phase2/05_FootContactAndIK.md](../Phase2/05_FootContactAndIK.md).

## Braço

O alvo do punho entra na pose por uma mistura de **posições**, não de rotações. A mão vai de onde a animação a põe até o alvo por uma linha definida, com o desvio descrito em [10_HandTrajectory.md](10_HandTrajectory.md). Misturar rotações somaria três arcos, e o caminho da mão seria o que sobrasse deles.

O tronco leva a mão da animação consigo. O alcance desconta esse deslocamento a partir do primeiro quarto do caminho (`CarryEnd`), para a mão passar por onde a conferência a viu passar, e não mais baixo.

Depois da posição da mão, o nó resolve o resto do braço:

1. A clavícula gira para levar o ombro ao lugar previsto pela conta.
2. Ombro e cotovelo são resolvidos por cinemática inversa de dois ossos. `ElbowDirection` diz para onde o cotovelo aponta com a mão no alvo.
3. Perto da extensão total, o alcance é reduzido aos poucos, a partir de 0,97 do limite. O limite é 0,985 do comprimento do braço, e o cotovelo nunca trava.
4. A mão gira para a orientação pedida, com progresso próprio (`EffectorRotationAlpha`). O giro começa em 4% do caminho e termina em 76% (`HumanMotion::Reach::GetHandTurn`): a palma já chega pronta. Perto de 180° a mão continua pelo lado em que já girava, em vez de trocar para o mais curto (`HumanMotion::BodyMechanics::TurnToward`).

### Cotovelo

O nó não aponta o cotovelo para uma direção fixa no espaço. Quando a mão passa rente a essa direção, ela deixa de dizer para que lado dobrar, e o cotovelo salta.

Em vez disso, ele mede um ângulo: o giro do cotovelo em torno da linha do ombro ao punho, contado a partir de como um braço dobra naturalmente naquela direção (`HumanMotion::BodyMechanics::FElbowFrame`). O ângulo de partida é o do braço como a animação o deixou. O de chegada é o de `ElbowDirection` com a mão no alvo. O nó passa de um ao outro com o progresso da mão, e o cotovelo não troca de lado no caminho.

Toda referência assim tem uma direção em que não funciona. A desta fica atrás e acima do ombro, aonde a mão não vai.

## O que é suavizado, e por quê

A solução é recalculada quando o alvo, o corpo ou os limites dele mudam. Entre uma e outra, nada pode saltar na pose.

| Valor | Suavização | Parâmetro |
|---|---|---|
| Avanço da mão e do tronco | Jerk mínimo | Duração calculada. Veja [10_HandTrajectory.md](10_HandTrajectory.md) |
| Giro do tronco, deslocamento da pelve, cotovelo e ombro | Mola crítica | 14 rad/s (`SolutionFrequency`) |
| Orientação pedida para a mão, quando a solução muda | Aproximação exponencial | `Contact.FollowFrequency` (16 rad/s no *Realistic*, 22 no *Responsive*) |
| Salto do alvo | Mola crítica | `Contact.FollowFrequency` |
| Entrada do braço na disputa | Transição do controle corporal | 0,10 s (`ControlBlend`) |
| Controle corporal ligado ou desligado durante o jogo | Rampa suavizada | 0,35 s (`ControlFadeTime`) |
| Troca do caminho da ida pelo da volta | Mola crítica que leva a diferença consigo | Some em 0,4 da duração da volta |
| Olhar | Mola crítica com limite de velocidade | `Gaze.Frequency` e `Gaze.MaxSpeed` |
| Pé que deixa de ser segurado | Curva suave | 0,45 s parado, 0,15 s saindo |
| Pernas e cinemática inversa | Nenhuma | — |

Suavizar as pernas ou a cinemática inversa faria o pé escorregar ou a mão chegar atrasada.

As molas têm solução exata no tempo. O resultado não depende da taxa de quadros.

A solução só é recalculada em três casos:

- o alvo ou o ombro se moveu mais de 0,25 cm;
- a normal ou a direção pedida para os dedos girou cerca de 1°;
- os limites do tronco ou da pelve mudaram, porque outro sistema tomou ou devolveu essa parte. Nesse caso, a parte que tinha sido recusada na partida é pedida de novo (`RequestTrunk`).

O cálculo parte da solução anterior, para não trocar de postura no meio. Se a nova conta não alcança, a mão segue com a anterior. Com o alvo no lugar, quem decide se a interação acabou é o contato medido. Se ele saiu mais de 1,5 cm de onde estava na partida e continua fora de alcance por mais de `Contact.LostContactTime`, a interação termina com `TargetMoved`.

## A volta

`UHMReachComponent::Retract` devolve o braço e o tronco.

- **O alvo passa a ser do corpo.** O ponto de onde a mão saiu deixa de estar preso ao mundo e acompanha o ombro. Quem sai andando ou pula leva o braço junto.
- **O caminho é escolhido no mundo, com os dedos esticados.** Vale o primeiro livre entre quatro: direto, por cima da borda pela frente, por onde a mão entrou e por cima da borda com recuo. O terceiro é o caso do fundo de um vão. Numa volta que começa no meio, conta só o trecho já percorrido.
- **Com pressa, não há conferência.** A volta urgente vai por cima da borda e leva `Timing.UrgentCancelTime`, ou mais, se a mão passaria de 260 cm/s.
- **Nenhuma volta sem pressa dura menos de 0,15 s.**

As durações estão em [10_HandTrajectory.md](10_HandTrajectory.md).

## Classes de alcance

`FHMBodyReachSolution::Class` resume quanto do corpo entrou.

| Classe | Critério |
|---|---|
| `DirectReach` | Giro total do tronco até 6° e pelve até 1,5 cm |
| `UpperBodyReach` | Pelve até 4 cm |
| `FullBodyReach` | Além disso |

As classes descrevem o resultado. O caminho até a pose é o mesmo nas três.

## O que foi medido

Bateria final, versão 07acacd: relógio sintético de 60 quadros por segundo, locomoção *Realistic* e três execuções de cada teste, salvo indicação.

| Medida | Valor |
|---|---|
| Deslocamento dos pés durante o alcance | No plano do piso, até 0,11 cm no esquerdo e 0,07 cm no direito (456 pedidos). Na altura, a bola do pé desce até 1,9 cm quando o alcance vem de uma aproximação: o pé ainda assenta, quase todo em 0,3 s a partir do começo da preparação. Sem aproximação, a altura muda até 0,2 cm. Nenhum critério julga a altura |
| Diferença entre o ombro previsto e o da pose final | Não medido: os testes gravam o ombro da pose, e não o previsto |
| Maior velocidade angular do cotovelo | 254 °/s na ida e 637 °/s na volta, esta num pulo com a mão no alvo (HM_106). Com a locomoção *Responsive*, em uma execução, 250 e 715 °/s |
| Custo do componente de alcance | Com um personagem, 0,003 ms em média parado e 0,015 ms tocando em ciclo (P95 de 0,04 e máximo de 0,33 ms). Com 20 em ciclo, 0,006 ms por personagem. Do benchmark `reach_*`, em tempo real. Por etapa, não medido: o ciclo mistura a ida, o toque e a volta |
| Custo do nó de pose | 0,025 ms em média sem pedidos e parado, 0,033 ms durante o alcance (P95 de 0,039 e 0,055 ms). Tirado com relógio sintético e outros programas abertos: serve para comparar os dois, não como custo final. A primeira das três execuções custou mais de 30% acima das outras duas e puxa os valores para cima |

HM_087 a HM_093 cobrem profundidades, alturas e direções, HM_097 a HM_099, obstáculos, e HM_119, mudanças no meio da interação. Os testes de interação medem a pose final, e não a solução:

| Medida | Limite do teste |
|---|---|
| Deslocamento de cada pé, no plano do piso | 1 cm |
| Velocidade angular do cotovelo | 900 °/s |
| Velocidade angular da mão que age, vista do peito | 1.500 °/s |
| Velocidade angular da cabeça, vista do peito | 600 °/s |
| Velocidade do punho em relação à pelve | 800 cm/s |
| Salto do punho num quadro, que os quadros vizinhos não explicam | 3 cm |
| Comprimento dos ossos do braço | ±0,2 cm |
| Extensão do braço em contato | 0,98 do comprimento |

Os testes de toque conferem ainda quatro medidas de qualidade do corpo. Passar delas dá `QualityConcern`, e não falha: braço até 2 cm dentro da geometria, punho dobrado até 75°, canela tombada até 45° sobre o pé e cabeça virada até 80° em relação ao peito. A quinta, a precisão do contato, está em [11_ContactAndAlignment.md](11_ContactAndAlignment.md).

Com a locomoção *Realistic*, a 60 quadros por segundo, nenhum teste passou desses limites. No máximo 1,9 cm de osso do braço ficou dentro da geometria (HM_087, `A_45`). A 120, em uma execução, dois testes passaram por pouco dos 2 cm e receberam `QualityConcern`: HM_087, com 2,04 cm no mesmo alvo, e HM_117, com 2,16 cm em `J_Can`. Com a *Responsive*, a 60 e em uma execução, um teste recebeu `QualityConcern` por causa do braço: HM_117, com 5,3 cm em `J_Box_Front`. HM_119 não tem esse critério. Nele, uma placa surge de propósito no lugar do antebraço, e o braço fica até 5,4 cm dentro dela (5,9 cm com a *Responsive*), por cerca de 0,4 s, até a interação desistir e a mão recolher.

O giro do cotovelo e a trava dos pés têm testes de conta em `HumanMotion.Core.BodyMechanics.ElbowSide` e `HumanMotion.Core.BodyMechanics.FootPlant`. A mão que gira sem trocar de lado é conferida em `HumanMotion.Core.BodyMechanics.WristRelief`. O caminho da mão, em `HumanMotion.Core.ReachMotion`.

## Limites

- **A pose não conhece a geometria.** O nó não desvia de nada. Quem confere cabeça, mão e braço contra o mundo é o planejamento, antes. Depois, uma conferência periódica olha a mão e o braço, `Clearance.RecheckRate` vezes por segundo (12). No contato ela olha só o braço, porque a mão encosta de propósito. Duas falhas seguidas encerram a interação.
- **O tronco não é conferido contra o mundo.** A cabeça é, com `HeadRadius` (11 cm). O tronco e o braço livre, não.
- **Só um braço por vez.** Uma interação usa uma mão. Não há alcance com as duas.
- **Pés e pernas não ajudam a alcançar mais longe.** Não há passo, ponta dos pés nem joelho no chão.
- **Um pedido `Exclusive` de outro sistema na pelve, na cabeça ou no braço livre** tira do alcance a pelve ou o tronco. Antes de começar, a conta já desconta essa parte (`UHMReachComponent::GetLimits`): um alvo que depende dela pede uma aproximação ou é recusado, com o motivo do alcance que sobrou. Se o `Exclusive` chega no meio, a postura é refeita sem essa parte. Quando assim o alvo não é mais alcançável, a mão segue na solução anterior e para antes dele. A interação termina com `TimedOut`, ou com `TargetMoved` se já havia contato, sem dizer quem a impediu.
