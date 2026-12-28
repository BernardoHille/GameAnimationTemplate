# Aproximação e escolha da posição

Antes de levar a mão, o sistema decide se o personagem alcança o ponto de onde está. Se não alcança, ou se alcançaria com muito esforço, procura um lugar melhor, leva o corpo até lá e avalia de novo.

Quem conduz é o `UHMInteractionComponent`. A escolha do lugar é a função `HumanMotion::Reach::PlanStance`, que só faz contas. O deslocamento é o `UHMLocomotionComponent::MoveTo`, que só usa a entrada de movimento e um giro limitado.

## Modos de aproximação

O modo vem no pedido, em `FHMInteractionOptions::Mode`. O padrão é `Assisted`.

| Modo | Anda até | Vira o corpo até | Quando usar |
|---|---|---|---|
| `Manual` | Não anda | Não vira | O jogador se posiciona sozinho. Fora do alcance, o pedido é recusado com o motivo |
| `Assisted` | `AssistedDistance` (60 cm) | `AssistedTurn` (75°) | O jogador chega perto, e o sistema corrige o último passo |
| `Automatic` | `AutomaticDistance` (320 cm) | 180° | O sistema leva o personagem até o alvo |

Os limites estão em `FHMApproachSettings`, no perfil de alcance (`UHMReachProfile::Approach`). Os modos não mudam as contas, só o quanto o sistema pode mover o personagem.

Um ponto com `bAllowApproach` falso vale como `Manual`, qualquer que seja o modo pedido.

No laboratório, a tecla **Z** alterna os três modos.

```cpp
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

bool TouchFromAfar(UHMInteractionComponent& Interaction, UHMInteractionTargetComponent& Target)
{
	FHMInteractionPointRef Point;
	Point.Target = &Target;
	Point.Point = TEXT("Touch");

	FHMInteractionOptions Options = Interaction.Defaults;
	Options.Mode = EHMApproachMode::Automatic;
	return Interaction.InteractWith(Point, Options);
}
```

Em Blueprint, `InteractWith` recebe as mesmas estruturas, e `SetMode` muda o modo padrão do personagem.

## Etapas

```mermaid
stateDiagram-v2
    [*] --> Evaluating
    Evaluating --> Preparing: alcança daqui, corpo assentado
    Evaluating --> Aligning: alcança daqui, corpo ainda em movimento
    Evaluating --> Approaching: há um lugar melhor
    Evaluating --> [*]: recusa ou falha
    Approaching --> Aligning: chegou
    Approaching --> Evaluating: não chegou, ainda há tentativas
    Approaching --> [*]: cancelado, ou sem mais tentativas
    Aligning --> Evaluating: corpo assentado
    Aligning --> [*]: não assentou a tempo
```

`Preparing` em diante é o alcance, descrito em [06_FullBodyReaching.md](06_FullBodyReaching.md) e [10_HandTrajectory.md](10_HandTrajectory.md).

### Quando o sistema procura outro lugar

| Situação na avaliação | O que faz |
|---|---|
| Alcança com esforço de até 0,55 (`HighEffort`) | Fica onde está |
| Alcança com esforço maior, e ainda não houve aproximação | Procura um lugar melhor. Se não há, alcança daqui |
| Alcança, mas o caminho ou o braço está obstruído | Tenta a outra mão, se ela também alcança. Depois procura outro lugar |
| Não alcança | Procura outro lugar. Se não há, termina com o motivo mais frequente entre as posições que o mundo recusou, ou entre as avaliações, se nenhuma chegou a ser conferida |
| Não serve daqui, e a busca conclui que o melhor é ficar como está | Termina com o motivo do lugar atual |

Se nenhuma posição foi recusada pelo mundo e o motivo seria `TooFar` ou `TooClose`, uma avaliação completa do lugar atual diz se o problema é outro, como `TooHigh` ou `TooLow`.

Em `Manual`, ou depois da terceira aproximação, o sistema não procura outro lugar. Chegando de uma aproximação, qualquer esforço serve.

Quem pede o toque andando tem 0,40 s (`InputGrace`) para soltar a direção. Se não solta, o pedido é recusado com `PlayerMoved`. Um pedido `Locked` não espera: a direção do jogador fica retida desde o começo. A conta não é feita de onde o personagem está, mas de onde ele vai parar: a posição é adiantada por `PredictedStopDistance`, do `FHMLocomotionState`.

## Como a posição é escolhida

A função recebe o corpo medido, o alvo, os limites do ponto e o que o modo permite andar e girar. O esforço de cada posição vem do avaliador descrito em [04_ReachabilitySolver.md](04_ReachabilitySolver.md). As posições são conferidas no mundo em ordem de custo, corrigida pelo que cada recusa ensina. Como a correção muda a ordem, a primeira que passa pode não ser a mais barata. A busca gasta então mais algumas conferências com as que prometem custar menos, e no fim compara o resultado com ficar no lugar.

```mermaid
flowchart TD
    A[Avaliar o lugar atual] -->|barato e livre| Z[Ficar]
    A -->|caro, obstruído ou fora de alcance| B[Medir o esforço por distância]
    B --> C[Gerar posições em volta do alvo]
    C --> D[Tirar da fila a de menor custo previsto]
    D --> E{Já foi avaliada?}
    E -->|não| F[Avaliar o corpo inteiro ali] --> D
    E -->|sim| G{Serve no mundo?}
    G -->|não| H[Desfavorecer as parecidas] --> D
    G -->|sim| M[Conferir até 3 que prometem custar menos]
    M --> I[Aproximar, se faltou espaço]
    I --> L[Ficar no lugar, se custa menos]
    L --> J[Posição escolhida]
    D -->|fila vazia ou limite atingido| K[Sem posição, com o motivo mais frequente]
```

### 1. Custo

Tudo é somado na escala do esforço, de 0 a 1.

| Parcela | Valor | Constante |
|---|---|---|
| Esforço | (esforço − `PreferredEffort`)², com `PreferredEffort` = 0,22 | Perfil |
| Tirar os pés do lugar, para andar ou só virar | 0,08 | `MoveCost` |
| Distância | 1 a cada 600 cm. Até `StepDistance` o corpo não se vira para o caminho, e um passo de lado custa o dobro; de costas, o triplo | `TravelCost`, `BackwardCost` |
| Giro parado, ou num deslocamento de até `StepDistance` | 1 a cada 900° | `TurnCost` |
| Giro num deslocamento mais longo | Metade do valor acima. São dois giros: até o caminho e do caminho à orientação final | `WalkingTurn` |
| Mão que não é a dominante | `DominantBias` (0,06) | Perfil |
| Mão que não é a preferida pelo pedido ou pelo ponto | Duas vezes `DominantBias` | Perfil |

As constantes sem propriedade ficam em `HMStancePlanner.cpp`.

O esforço preferido não é zero. Colado ao alvo, o braço dobra demais e o corpo não tem espaço. O valor de 0,22 procura a distância em que o braço trabalha à vontade.

`MoveCost` é o que mantém parado quem já está razoavelmente bem. Com os valores padrão e a mão dominante, um esforço de até cerca de 0,50 custa menos que sair do lugar. Se o lugar atual também passa na conferência do mundo, a busca nem começa.

### 2. Medida do esforço

Avaliar o corpo inteiro é a parte cara. Antes de gerar posições, a função mede o esforço em algumas distâncias, em passos de um quarto de braço. Diante de uma superfície em pé, com a normal a mais de 45° da vertical, mede de frente para ela. Nos outros casos, mede na direção em que o personagem está. A medida usa uma mão só, com os dedos livres, e no máximo metade de `MaxCandidates`.

Ela para quando já tem duas medidas e passou do esforço preferido, ou quando deixa de alcançar. Se as primeiras distâncias falham por falta de espaço ou pelo punho (`TooClose`, `WristLimit` ou `WrongSide`), continua mais longe: ali o corpo tem espaço para se agachar, e o punho dobra menos. Se uma delas falha por outro motivo, como `TooFar`, não há outro lugar a procurar.

Essa curva serve para prever e ordenar. Nenhuma posição é aceita por previsão: todas passam pela avaliação completa.

### 3. Candidatos

| Origem | O que gera |
|---|---|
| Lugar atual | Como está e virado para o alvo. Um giro menor que `MinBodyTurn` (25°) conta como nenhum |
| Projeção | A posição atual levada ao raio confortável, ou até onde o modo deixa ir. Esse raio é o do esforço preferido, e de pelo menos 0,7 braço (`BodyRoom`) quando o alcance permite |
| Anéis | Raios a cada 0,1 braço, começando dois anéis mais perto que o confortável. Em cada um, desvios de 0, 15, 30, 45, 60, 80, 100, 120 e 150° para cada lado da direção mais próxima, e 180° |
| Frente da superfície | Em cada anel, a posição bem de frente para uma superfície em pé |

Cada posição entra uma vez por mão permitida e livre.

São descartadas sem avaliação:

- as que ficam a até `PosturalDistance` (7 cm) do lugar atual, porque a postura absorve essa diferença;
- as que passam do que o modo permite andar;
- as que violam `MinDistance`, `MaxDistance` ou `MaxAngle` do ponto. `MaxAngle` só vale para pontos com normal, em superfícies a mais de 45° da horizontal;
- as que deixam o alvo atrás do corpo, porque o modo não permite girar o bastante: mais de 90° além de `MaxTwist`;
- as que levariam o corpo por cima do alvo, com `PathObstructed` (`WalksThroughGoal`).

A última regra existe porque nem todo alvo tem colisão, e a conferência do mundo não veria nada no caminho. A reta até a posição não pode passar do alvo, no plano, a menos de 0,6 braço (`PassRoom`): a frente do corpo e os ombros não cabem ao lado. Quem já está mais perto que isso, ou vai ficar, não é recusado só por essa razão. Um alvo mais alto que o corpo não conta.

Em cada posição o corpo fica de frente para o alvo pelo ombro da mão que vai tocar, e não pelo nariz. O braço trabalha à frente do próprio ombro.

### 4. Ordem de conferência

A fila segue o custo mais algumas penalidades. Elas mudam só a ordem. A escolha entre posições aceitas compara os custos.

| Penalidade | Valor | Constante |
|---|---|---|
| Mais perto que 0,7 braço | Até 0,35 | `TightPenalty` |
| Dedos pedidos pelo ponto longe de como o braço os poria | 0,5 a 90° e 1 a 180° | `FingerDoubt` |
| Mais longe do que já se alcançou, sem avaliação | Até 0,2 | `ReachDoubt` |
| Perto de onde o corpo não coube | Até 1 | `BodyRefusal` |
| Parecida com uma de caminho ou braço obstruído | Até 1 | `SideRefusal` |
| Cada recusa por falta de espaço | Vantagem de 0,35 por braço de distância do alvo | `RetreatUrgency` |

### 5. Conferência no mundo

Só a posição do topo da fila é conferida, até `MaxValidated` (10) por planejamento. Aceita a primeira, restam no máximo três conferências (`MaxImprovements`), e só para posições que custam pelo menos 0,04 a menos (`RefinementCost`).

| Conferência | Canal | Motivo da recusa |
|---|---|---|
| Há piso caminhável a até 45 cm acima ou abaixo | `BodyChannel` | `NoStance` |
| A cápsula cabe com `BodyClearance` (4 cm) de folga | `BodyChannel` | `NoStance` |
| A reta até lá está livre, com a altura de degrau do `CharacterMovement` | `BodyChannel` | `PathObstructed` |
| Com o piso 1 cm ou mais acima ou abaixo, o alvo ainda é alcançável | — | O da avaliação |
| A cabeça vai até a postura prevista sem bater | `SightChannel` | `BodyObstructed` |
| A mão e o braço chegam ao alvo, pelo caminho natural ou por um dos três primeiros desvios (`StanceDetours`). Os dedos só entram na conta depois de chegar | `SightChannel` | `ArmObstructed` |

Os canais são propriedades do `UHMSpatialAwarenessComponent`: `BodyChannel` começa em `ECC_Pawn`, e `SightChannel`, em `ECC_Visibility`.

Quem só vai girar no lugar não passa pelas conferências de espaço e de caminho. Exigir folga recusaria quem está encostado num móvel.

Um caminho da mão sem saída conta aqui como `ArmObstructed`, para não se confundir com o caminho dos pés.

Uma posição aceita com o piso mais de 0,5 cm acima ou abaixo volta à fila com a altura nova e é avaliada e conferida outra vez.

Uma recusa ensina a busca:

| Motivo | O que é desfavorecido |
|---|---|
| `NoStance` | O triângulo entre as posições em que o corpo não coube e o alvo, e o que fica a até 0,8 braço dele. Se foi rente a uma superfície em pé, também o que fica tão perto dela. A procura se afasta |
| `PathObstructed` | As posições a até 45° da mesma direção, vistas de onde o personagem está |
| `ArmObstructed` | A mesma mão, a até 30° em volta do alvo e 0,3 braço de diferença de distância |
| `BodyObstructed` e outros | O mesmo, com as duas mãos |

### 6. Refino

A procura que se afastou por falta de espaço pode parar longe demais. Se houve alguma recusa por `NoStance`, a posição aceita é aproximada do alvo por bisseção, na mesma direção, em até três tentativas. O refino para quando a diferença é menor que 0,1 braço ou quando a nova posição custa mais de 0,04 além da aceita.

### 7. Ficar ou ir

Antes de responder, a função compara a posição aceita com ficar no lugar, como está ou só virando, com cada mão. Aqui o esforço previsto não basta: um erro pequeno faria o personagem andar à toa. As opções de ficar são avaliadas de verdade. A que custa menos e passa na conferência ganha.

A comparação é feita também quando a posição aceita já é virar no lugar: a outra mão, ou não virar, pode custar menos.

Para um alvo atrás do corpo, virar no lugar costuma ganhar. Ir até o outro lado dele passaria por cima do alvo, e os passos de lado e de costas custam mais.

Essas avaliações e conferências não contam para `MaxCandidates` e `MaxValidated`. O total pode passar um pouco dos limites.

## O deslocamento

`MoveTo` leva a cápsula ao lugar escolhido. As contas são da classe `FHMPreciseMove`, que não conhece o motor.

O personagem não é teleportado em nenhum momento. `FHMPreciseMove` devolve um vetor de entrada de 0 a 1 e uma orientação. O componente passa o vetor a `AddMovementInput` e aplica só a rotação. Quem move a cápsula é o `CharacterMovement`, com colisão, aceleração e frenagem, como na mão do jogador.

| Campo de `FHMPreciseMoveRequest` | Padrão | O que a interação envia |
|---|---|---|
| `Location` | — | Posição escolhida |
| `Yaw` | Sem valor: fica a do caminho | Frente escolhida |
| `LocationTolerance` | 1,5 cm | Padrão |
| `YawTolerance` | 3° | Padrão |
| `MaxSpeed` | 165 cm/s | `Approach.MaxSpeed` (165) |
| `TimeLimit` | 6 s | `Approach.Timeout` (6) |
| `PosturalDistance` | 7 cm | `Approach.PosturalDistance` (7) |
| `StepDistance` | 60 cm | `Approach.StepDistance` (60) |
| `MaxYawRate` | 180 °/s | Padrão |
| `YawAcceleration` | 600 °/s² | Padrão |
| `BodyTurnAngle` | 25° | `Approach.MinBodyTurn` (25) |

A velocidade também é limitada pela da caminhada do perfil de locomoção em uso. Com o perfil *Original*, ou sem perfil, vale a `WalkSpeed` do `InputProfile` ou, se ela for zero, a `MaxWalkSpeed` do CharacterMovement. Quem pede o toque correndo entra acima do limite e freia até ele: em HM_114, o primeiro quadro da aproximação teve 254 cm/s no *Realistic* e 293 no *Responsive*. O critério do teste conta do segundo quadro em diante: 242 e 266.

Até `StepDistance`, o corpo vai de lado ou de costas, sem se virar para o caminho. Mais longe que isso, vira-se para onde anda e volta à orientação pedida perto do fim. A entrada diminui ao longo da frenagem e é solta 0,5 cm antes do ponto.

| Resultado (`EHMPreciseOutcome`) | Significado |
|---|---|
| `Arrived` | Parou dentro das duas tolerâncias |
| `Postural` | Parou a até `PosturalDistance`. O corpo absorve o que falta |
| `Blocked` | 0,5 s sem avançar ou sem girar |
| `TimedOut` | Passou de `TimeLimit` |
| `Missed` | Parou longe demais três vezes |
| `Cancelled` | O jogador, uma queda ou outro sistema interrompeu |
| `Invalid` | Pedido com número inválido |

`MoveTo` recusa o pedido se o personagem não está no chão, está agachado ou toca uma montagem com *root motion*. Se isso acontece no caminho, cancela. Quando a recusa vem com o alvo já alcançável dali, só que com esforço alto, a interação alcança do lugar. Se não era alcançável, ou se o braço não passava dali, termina com `ApproachFailed`.

`MoveTo` funciona com qualquer perfil de locomoção, também com o *Original*. Outros sistemas podem usá-lo. Em C++, com todos os campos; em Blueprint, por `MoveToPoint`, com os limites padrão. `IsMovingTo` diz se ele ainda está em andamento. Ao terminar, a interação só cancela o deslocamento que ela mesma pediu e que ainda não acabou.

```cpp
#include "Locomotion/HMLocomotionComponent.h"

bool StepAside(UHMLocomotionComponent& Locomotion, const FVector& Place, double Yaw)
{
	FHMPreciseMoveRequest Request;
	Request.Location = FVector2D(Place);
	Request.Yaw = Yaw;
	Request.MaxSpeed = 120.0;
	return Locomotion.MoveTo(Request);
}
```

### Quem manda é o jogador

Uma entrada de `CancelInput` (0,3) ou mais encerra a interação no mesmo quadro, com `PlayerMoved`. Vale em todas as etapas de uma interação já aceita, também quando ela volta a `Evaluating` para refazer o plano. A saída é urgente com o *sprint* já em curso ou acima de 420 cm/s.

A exceção é o pedido `Locked`, por `FHMInteractionOptions::Interrupt` ou porque o ponto tem `bCancellable` falso. Na aproximação, `MoveTo` não se cancela com a entrada e a descarta. Em todas as outras etapas, da avaliação ao fim do contato, a interação retém a entrada de movimento do jogador, com `SetPlayerInputHeld`.

Continuam a encerrar um pedido `Locked`:

- um pulo ou uma queda, no mesmo quadro, com `Falling`;
- uma chamada a `Interrupt`, no `UHMInteractionComponent`, com `Interrupted`;
- um pedido de interação de prioridade maior, com `Interrupted`;
- outro sistema que cancele o deslocamento ou tome o braço, com `Interrupted`;
- uma falha: o alvo some ou foge, surge um obstáculo, ou o tempo acaba.

A lista completa das causas está em [13_StateMachineAndCancellation.md](13_StateMachineAndCancellation.md).

### Alvo que se move durante a aproximação

O lugar é replanejado quando o alvo sai mais de 6 cm de onde estava, ou quando a normal gira mais de 12°. Isso acontece no máximo a cada 0,25 s e oito vezes por pedido. Depois disso a interação termina com `TargetMoved`. Se uma nova busca não acha posição, termina com o motivo dela. Um alvo a mais de `Contact.MaxTargetSpeed` (75 cm/s) por mais de `Contact.LostContactTime` (0,25 s) também a encerra.

## Giro parado do corpo

No template, a cápsula vira antes do corpo. Parado, o corpo pode ficar torcido em relação a ela, porque a animação só dá passos a partir de certo ângulo. Um alcance feito assim partiria de um corpo que não está de frente para o alvo.

`UpdateTurnInPlace`, no componente de locomoção, compara a frente do corpo com a que `MoveTo` pediu.

| Torção com o personagem parado | O que acontece |
|---|---|
| Menor que `BodyTurnAngle` (25°) | Nada. O tronco absorve o que falta ao alcançar. Se não basta, a avaliação pede outra aproximação |
| Igual ou maior | O corpo dá passos até ficar a 8° ou menos, ou até passarem 2,5 s |

O pedido chega ao Animation Blueprint por três variáveis: `HM_TurnInPlace` liga o giro, `HM_TrajectoryFacing` diz quanto falta e `HM_TrajectoryFacingTime`, em quanto tempo. Os nomes são configuráveis em `TurnInPlaceVariable`, `TrajectoryFacingVariable` e `TrajectoryFacingTimeVariable`. A animação que gira continua sendo a do template.

O giro pode durar mais que `MoveTo`. `IsTurningInPlace` diz se ele ainda está em andamento, e o alinhamento espera por ele.

## Depois de chegar

O alcance só começa com o corpo assentado. A etapa `Aligning` espera todas estas condições:

- no chão, a menos de 3 cm/s e parado há mais de 0,05 s;
- corpo girando a menos de 12 °/s há 0,08 s, e nenhum giro parado em andamento;
- os dois tornozelos a menos de 8 cm/s há 0,08 s. A velocidade é medida em relação ao corpo: andar sobre uma plataforma que se move não conta.

A última existe porque a cápsula para antes dos pés. Quem deu meia passada ainda junta os pés, e alcançar nesse intervalo os arrastaria.

O corpo não precisa estar alinhado com a cápsula. Basta ter parado de girar, porque o alcance é avaliado da frente do corpo.

Assentado, o corpo é avaliado de novo, de onde realmente parou. É essa conta que corrige o erro de chegada: até alguns centímetros viram um pouco mais ou menos de tronco e braço. Se dali não alcança, há outra aproximação. São no máximo três por pedido (`MaxApproaches`), contando a primeira.

Quem não assenta em 1,6 s termina com `TimedOut`. A contagem recomeça enquanto o corpo dá passos no lugar.

## O que foi medido

Perfil *Realistic*, três execuções de HM_087 a HM_119, com relógio sintético de 60 quadros por segundo. Houve aproximação em 147 pedidos, de 49 casos diferentes. Em 21 deles, só um giro no lugar.

| Medida | Valor |
|---|---|
| Distância entre a posição pedida e a de parada | 0,50 cm nas 93 chegadas conferidas, sem variação |
| Orientação do corpo ao fim do alinhamento | A 5,3° da frente pedida em média, e a 24,4° no pior dos 129 alinhamentos |
| Custo de um planejamento | 0,88 ms em média, 4,21 ms no pior (`J_Can`, em HM_117) |
| Consultas ao mundo por planejamento | 66 em média, 560 no pior (`J_Shelf`, em HM_118) |
| Pedidos que terminam na primeira aproximação | 144 de 147. Dos 126 que terminaram em toque, 123 |

- **Posição.** O teste não grava a posição pedida. Ela foi refeita com a distância planejada e a direção do primeiro passo, só nos pedidos feitos parado, com uma aproximação e que chegaram ao alcance. A diferença é a distância em que a entrada é solta antes do ponto.
- **Orientação.** É a do osso raiz contra a da cápsula, que o `MoveTo` deixa na frente pedida. O pior caso é a primeira aproximação de `B_75`, em HM_088: a torção ficou logo abaixo dos 25° que pedem passos, e a avaliação dali levou a uma segunda. É o único caso com duas, nas três execuções.
- **Planejamento.** Conta o último de cada pedido com aproximação. O de quem foi recusado, ou ficou onde estava, não é gravado e pode ser maior. Os tempos foram tirados com outros programas abertos: servem de ordem de grandeza, e não de custo.
- ***Responsive*, uma execução.** 47 de 48 com uma aproximação. No pior caso, 3,99 ms (`J_Shelf`) e 1.021 consultas, estas ao refazer o plano para um alvo que se movia (`G_Escapes`, em HM_103).

| Teste | O que cobre aqui |
|---|---|
| HM_063 a HM_065 | `MoveTo`: deslocamentos de 5 a 150 cm e giros no lugar |
| HM_094 a HM_096 | Distâncias e modos |
| HM_098 e HM_099 | Barra, parede e coluna, e um obstáculo que surge |
| HM_104 e HM_105 | Cancelar e sair andando, em cada etapa |
| HM_106 | Pular, correr e cair, em algumas etapas |
| HM_109 e HM_110 | Aproximação de longe e por um vão de 76 cm, e várias partidas para o mesmo alvo |
| HM_114 | Pedido em movimento |
| HM_117 e HM_118 | Objetos comuns, em bancada e em cômodo |

As contas têm testes próprios em `HumanMotion.Core.StancePlanner` e `HumanMotion.Core.PreciseMove`.

## Como ver no laboratório

A tecla **,** percorre os visuais da interação. A vista de aproximação mostra as posições do último planejamento: a escolhida em verde, as alcançáveis em azul, as recusadas pelo mundo em vermelho, com o motivo, e as sem alcance em cinza. Azul não quer dizer livre: só as melhores são conferidas no mundo.

`Explain` devolve em texto por que um ponto é ou não alcançável. Com `SetRecordStances` ligado, conta também quantas posições caíram em cada motivo.

Os marcadores são `Reach.Distance.30` a `Reach.Distance.300`, com a distância em cm no nome, `Reach.Approach`, `Reach.Approach.Narrow`, com um vão de 76 cm, e `Reach.Obstacle.Column`.

## Limites

- **Não há navegação.** O caminho é uma reta livre. Uma coluna à frente do alvo se resolve com outra posição, a que se chega por outra reta. Se todas as retas estão obstruídas, o pedido é recusado.
- **A conferência vale para o instante do planejamento.** Um obstáculo que surge durante o caminho só é percebido quando o personagem para de avançar.
- **Não há passo durante o alcance.** Depois que a mão sai, os pés ficam. Um alvo que se afasta demais encerra a interação.
- **O personagem não se agacha para chegar.** `MoveTo` recusa quem está agachado. Alvos baixos são resolvidos com os joelhos e o tronco, sem trocar de postura de locomoção.
- **O fim é a melhor posição encontrada, não a melhor possível.** `MaxCandidates` (48) e `MaxValidated` (10) limitam a busca. Ficar no lugar é sempre comparado, mas num espaço muito apertado pode haver uma posição que ela não testou.
