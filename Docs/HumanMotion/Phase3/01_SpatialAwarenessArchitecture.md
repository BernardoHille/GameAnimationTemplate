# Arquitetura da percepção e do alcance

O personagem percebe pontos de interação, decide se os alcança, vai até onde dá para tocá-los, leva a mão, toca e se recompõe. Não há animação dedicada: a pose sai de contas feitas a cada quadro sobre a locomoção que já existia.

Este documento mostra como as partes se encaixam. O detalhe de cada uma está nos vizinhos:

| Parte | Documento |
|---|---|
| Pontos de interação e seleção | [02](02_InteractionTargets.md), [03](03_TargetSelection.md) |
| Avaliador, mão, peso e equilíbrio | [04](04_ReachabilitySolver.md), [07](07_HandSelection.md), [08](08_WeightShiftAndBalance.md) |
| Aproximação e posição | [05](05_ApproachAndStancePlanning.md) |
| Corpo inteiro, olhar, trajetória e contato | [06](06_FullBodyReaching.md), [09](09_GazeAndAnticipation.md), [10](10_HandTrajectory.md), [11](11_ContactAndAlignment.md) |
| Obstáculos | [12](12_ObstacleAwareness.md) |
| Estados, eventos e cancelamento | [13](13_StateMachineAndCancellation.md) |
| Regiões do corpo e prioridades | [14](14_BodyControlIntegration.md) |
| Estilos e laboratório | [15](15_InteractionProfiles.md), [16](16_InteractionLaboratory.md) |
| Teclas, uso por código e testes | [17](17_ControlsAndUsage.md), [18](18_AutomatedTests.md) |

## As oito etapas

```mermaid
flowchart LR
    P[PERCEBER] --> A[AVALIAR]
    A -->|fora de alcance| AP[APROXIMAR]
    AP --> PO[POSICIONAR]
    PO --> A
    A -->|ao alcance| AL[ALCANÇAR]
    AL --> T[TOCAR]
    T --> R[RECOLHER]
    R --> RE[RECUPERAR]
    RE --> P
```

| Etapa | Estado (`EHMInteractionState`) | Quem faz | O que acontece |
|---|---|---|---|
| PERCEBER | `Idle` | `UHMSpatialAwarenessComponent` | Lista os pontos por perto, confere a visão e escolhe um |
| AVALIAR | `Evaluating` | `UHMInteractionComponent`, com a conta do `UHMReachComponent` | Decide se o corpo chega ao ponto de onde vai parar |
| APROXIMAR | `Approaching` | `UHMInteractionComponent` escolhe o lugar, `UHMLocomotionComponent` anda | Vai em linha reta até a posição planejada |
| POSICIONAR | `Aligning` | `UHMInteractionComponent` | Espera o corpo parar, terminar de virar e assentar os pés |
| ALCANÇAR | `Preparing`, `Reaching`, `PreContact` | `UHMReachComponent` | Olhar e tronco saem antes, a mão vai em curva e chega pela normal da superfície |
| TOCAR | `Contact`, `Holding` | `UHMReachComponent` mede, `UHMInteractionComponent` conta o tempo | A palma fica no ponto, que pode estar em movimento |
| RECOLHER | `Retracting` | `UHMReachComponent` | A mão volta ao lugar que a animação lhe dá |
| RECUPERAR | `Recovering` | `UHMReachComponent` | Tronco, pelve e olhar terminam de voltar |

Depois de POSICIONAR, a avaliação é refeita. O corpo nunca para exatamente onde o plano previu, e quem decide é o lugar em que ele parou. Se o alvo já está ao alcance e o corpo está assentado, o pedido vai de AVALIAR direto para ALCANÇAR no mesmo quadro.

## Componentes

Três componentes novos no personagem (`HM Interaction`, `HM Spatial Awareness` e `HM Reach`), os dois da fase 2 (`HM Locomotion` e `HM Body Control`) e um em cada objeto que pode ser tocado (`HM Interaction Target`).

```mermaid
flowchart TD
    subgraph Personagem
        I["HM Interaction<br/>regras e eventos"]
        S["HM Spatial Awareness<br/>candidatos e seleção"]
        R["HM Reach<br/>mede o corpo e conduz a mão"]
        B["HM Body Control<br/>árbitro por região"]
        L["HM Locomotion<br/>velocidade, MoveTo e dados da pose"]
        N["nó HM Body Mechanics<br/>pós-processo da malha"]
    end
    subgraph Objeto
        T["HM Interaction Target<br/>pontos e reservas"]
    end
    W["UHMInteractionSubsystem<br/>lista de alvos do mundo"]

    T -->|registra-se| W
    S -->|procura por perto| W
    I -->|alvo escolhido, consultas| S
    I -->|lê, reserva, avisa o toque| T
    I -->|avaliar, alcançar, recolher| R
    I -->|MoveTo, entrada do jogador| L
    R -->|pede regiões| B
    R -->|articulações medidas| L
    L -->|copia os pedidos| B
    L -->|dados do quadro| N
```

| Componente | Sabe | Não sabe |
|---|---|---|
| `UHMInteractionTargetComponent` | Onde ficam os pontos, suas regras, quem os reservou | Quem é o personagem e como ele chega |
| `UHMSpatialAwarenessComponent` | O que está por perto, o que se vê, o que o jogador parece querer | Agir. Ele não toca em nada |
| `UHMInteractionComponent` | A ordem das etapas, quando desistir, que eventos emitir | Cinemática |
| `UHMReachComponent` | As proporções do corpo e como levar a mão a um ponto do mundo | O que é um objeto e por que tocá-lo |
| `UHMBodyControlComponent` | Quem tem direito a cada região do corpo | Que existe interação |
| `UHMLocomotionComponent` | Andar até um ponto pela mesma entrada do jogador | Por que foi mandado |

Um personagem conduz uma interação por vez, com uma mão. Um pedido feito enquanto o braço da anterior volta espera por ele, até 2 s (`PendingTimeout`, no código). Só um espera por vez.

No `BeginPlay`, cada componente procura os outros no mesmo ator. Se faltar algum, escreve um aviso no log e desliga o próprio tick:

| Componente | Precisa de |
|---|---|
| `HM Interaction` | `ACharacter`, `HM Locomotion`, `HM Reach`, `HM Spatial Awareness` |
| `HM Reach` | `ACharacter`, `HM Locomotion`, `HM Body Control` |
| `HM Locomotion` | `ACharacter` com CharacterMovement e malha |
| `HM Spatial Awareness` | Nada. Mas sem um corpo entregue por `HM Interaction`, não há candidatos |

## Módulos e plugins

```mermaid
flowchart BT
    subgraph HumanMotion["plugin HumanMotion"]
        HM["HumanMotion<br/>Runtime"]
        AG["HumanMotionAnimGraph<br/>UncookedOnly"]
        ED["HumanMotionEditor<br/>Editor"]
        TE["HumanMotionTests<br/>Editor"]
    end
    GASP["plugin HumanMotionGASP<br/>só conteúdo"]
    GAME["/Game<br/>template da Epic"]

    AG --> HM
    ED --> HM
    TE --> HM
    TE --> ED
    GASP --> HM
    GASP --> GAME
```

O código da interação está todo no módulo `HumanMotion`, na pasta `Interaction`. O jogo empacotado leva só esse módulo; os outros três são do editor.

Dentro do módulo, as dependências vão num sentido:

| Pasta | Usa | Não usa |
|---|---|---|
| `Interaction` | `BodyControl`, `Locomotion`, `Animation` (as contas de tronco, cotovelo e punho de `HMBodyMechanicsSolver`, as mesmas do nó de pose) | `Lab`, `Debug`, `Telemetry` |
| `BodyControl` | nada das outras | `Interaction`, `Locomotion` |
| `Lab` e `Debug` | `Interaction` e as demais | |

O laboratório e o HUD leem a interação; ela não sabe que eles existem. Estão no mesmo módulo, mas um projeto pode usá-la sem pôr nenhum dos dois no mapa.

`HumanMotion` não referencia `/Game`. O que depende do template fica em `HumanMotionGASP`: o personagem `BP_HM_Character`, os Animation Blueprints e os estilos `DA_HM_Reach_Realistic` e `DA_HM_Reach_Responsive`.

## Um quadro

Todos os componentes rodam em `TG_PrePhysics`. A ordem vem de pré-requisitos de tick, não da ordem em que foram criados.

```mermaid
sequenceDiagram
    participant C as Controller
    participant I as Interaction
    participant R as Reach
    participant B as BodyControl
    participant L as Locomotion
    participant M as CharacterMovement
    participant K as Malha e nó de pose

    C->>I: entrada do jogador deste quadro
    I->>I: lê o alvo, decide a etapa
    I->>R: SetGoal, BeginReach ou Retract
    I->>L: MoveTo ou cancelamento
    R->>B: alvo de cada região
    B->>B: pesos e disputa
    L->>L: entrada do MoveTo, perfil, cópia dos pedidos
    L->>M: velocidade, aceleração, entrada
    M->>L: cápsula andou, refaz a cópia no lugar novo
    L->>K: dados do quadro (PreUpdate)
    K->>K: Animation Blueprint e depois HM Body Mechanics
    K-->>R: pose pronta, mede a mão
    R-->>I: contato, lido no quadro seguinte
```

| Passo | Garantido por |
|---|---|
| Controller antes de Interaction | `UHMInteractionComponent::SyncTickOrder`, refeito quando o Controller muda |
| Interaction antes de Reach e de Locomotion | Pré-requisitos postos no `BeginPlay` da Interaction |
| Reach antes de BodyControl | Pré-requisito posto no `BeginPlay` do Reach |
| BodyControl e Controller antes de Locomotion | `UHMLocomotionComponent::SyncTickOrder` |
| Locomotion antes de CharacterMovement e da malha | O mesmo |

O pedido feito neste quadro aparece na pose deste quadro. Dois dados voltam com um quadro de atraso:

- **Articulações.** `GetBodyPose` traz a pose do quadro anterior, lida antes dos controles de região. O avaliador parte dela.
- **Contato.** `UHMReachComponent` compara a mão com o alvo quando a pose final fica pronta, e a Interaction lê o resultado no tick seguinte.

Duas ressalvas:

- `UHMSpatialAwarenessComponent` não tem pré-requisito em relação à Interaction e não atualiza a cada quadro. `Interact` usa a seleção da última atualização. O pedido relê o alvo no mundo, então isso não altera o toque.
- O tick de `UHMBodyControlComponent` só fica ligado enquanto há região pedida, e a engine ignora um pré-requisito desligado. Por isso a Interaction declara direto a sua ordem antes da Locomotion, sem depender da corrente que passa pelo Reach e pelo BodyControl: rodando depois, tomaria a entrada posta pelo `MoveTo` pela do jogador.

## Conta pura e consulta ao mundo

As contas não conhecem mundo nem componentes. São testadas em `HumanMotion.Core` sem abrir o jogo, e a mesma função serve ao jogo, ao planejamento e aos testes.

| Conta pura | Arquivo | Responde |
|---|---|---|
| Avaliador | `HMReachSolver` | Como o corpo se dispõe para a mão chegar, ou por que não chega |
| Trajetória | `HMReachMotion` | Onde a mão está em cada instante, e em quanto tempo |
| Seleção | `HMTargetSelection` | Que nota cada ponto recebe e qual fica escolhido |
| Percepção | `HMPerception` | Quais pontos conferir agora, dentro do orçamento |
| Posicionamento | `HMStancePlanner` | De que lugares dá para alcançar, do melhor ao pior |
| Disputa de regiões | `HMBodyControlArbiter` | Quem controla cada parte do corpo, com que peso |
| Deslocamento | `HMPreciseMove` | Que entrada dar para parar num ponto |

Percepção e posicionamento precisam do mundo em um ponto cada: a visão e a validação da posição. Recebem isso como função, e os testes passam uma função falsa.

| Consulta ao mundo | Onde | Para quê |
|---|---|---|
| Visão do ponto | `FHMSpatialQueries::IsVisible` | Percepção |
| Piso, espaço em pé, caminho reto da cápsula | `FindFloor`, `HasRoom`, `IsPathClear` | Posicionamento |
| Caminho da mão, do braço e da cabeça | `CheckReach`, `IsHandPathClear`, `IsArmClear` | Antes do alcance, os três. Durante a ida, a mão e o braço. Com a mão no alvo, só o braço. No fim, sem urgência, a mão e o braço na volta. Ao escolher o caminho da ida e o da volta, os dedos esticados também contam, mas só para preferir um em que não raspem |

As consultas usam dois canais, em `UHMSpatialAwarenessComponent`: `SightChannel` (`ECC_Visibility`) para ver e para o braço, `BodyChannel` (`ECC_Pawn`) para a cápsula. Vale a colisão simples. Uma malha sem ela é invisível às consultas, e o braço a atravessa.

### Orçamento

| Limite | Valor | Onde |
|---|---|---|
| Raio da percepção | 350 cm | `Scoring.Radius` |
| Atualizações por segundo: sem candidatos, com candidatos, durante uma interação | 3, 12, 20 | `Scoring.IdleRate`, `NearRate`, `ActiveRate` |
| Consultas de visão por atualização | 4 | `Scoring.MaxQueries` |
| Avaliações de alcance por atualização | 2 | `FPerception::MaxSolves`, no código |
| Posições avaliadas e conferidas no mundo, por planejamento | 48 e 10, fora a comparação final com ficar no lugar | `Approach.MaxCandidates`, `Approach.MaxValidated` |
| Consultas por planejamento | 1000 para o corpo e 1000 para o braço | `PlanBudget`, no código |
| Consultas por conferência do caminho da mão, na ida e na volta | 300 | `PathBudget`, no código |
| Conferências do caminho durante a ida e em contato | 12 por segundo | `Clearance.RecheckRate` |

Sem orçamento, a conferência de espaço responde "não está livre", nunca um palpite otimista. `IsExhausted` diz que foi por isso. Quando o orçamento acaba num planejamento ou no começo do alcance e o pedido não passa, um aviso vai para o log. A conferência de visão fica sem resposta, e o ponto espera a atualização seguinte.

As avaliações de alcance ficam guardadas entre as atualizações. A Interaction entrega os limites do corpo à percepção a cada quadro, com `SetLimits`. Quando eles mudam, por exemplo porque outro sistema tomou o tronco, as avaliações guardadas perdem a validade. Cada ponto é avaliado de novo na sua vez, e até lá vale o resultado antigo.

Depois que o alcance começa, são precisas duas conferências seguidas com o caminho obstruído para encerrar a interação (`BlockedChecksNeeded`, no código). Elas usam 80% dos raios da mão, do antebraço e do braço do perfil (`RecheckClearance`, no código): o balanço do corpo não derruba um alcance rente. Uma conferência esgotada não conta como obstáculo e zera a contagem.

As seções `Scoring`, `Approach` e `Clearance` são do `UHMReachProfile`. Os valores são os padrões da classe, e os dois estilos entregues os mantêm.

### Custo

| Item | Como ler | Medido |
|---|---|---|
| Uma atualização da percepção | `UHMSpatialAwarenessComponent::GetStats` | Com um alvo por perto e o personagem parado: 0,11 ms em média, P95 de 0,16 e máximo de 0,49, em 298 atualizações. Sem candidatos só há captura do Insights: 0,02 ms em média, contra 0,12 com alvo por perto na mesma ferramenta |
| Tick da Interaction | `UHMInteractionComponent::GetLastTickCostMs` | Parada: 0,008 ms em média e máximo de 0,12. Tocando em ciclo: 0,015 ms em média, P95 de 0,03 e máximo de 0,18. Nenhum planejamento caiu dentro dessa medida. O quadro que planeja custa mais: 0,76 ms numa captura do Insights, 0,56 deles do planejamento. Por etapa, não medido: o benchmark mistura o ciclo inteiro |
| Tick do Reach | `UHMReachComponent::GetLastTickCostMs` | Parado: 0,003 ms em média e máximo de 0,11. Tocando em ciclo: 0,015 ms em média, P95 de 0,04 e máximo de 0,33 |
| Um planejamento de posição | `GetLastPlanCostMs`, `GetLastPlanQueries` | Com o caminho livre e um passo, no mesmo benchmark: 0,40 ms em média e 0,63 no pior de 24, com 24 consultas na mediana. Nos testes, com obstáculos: 0,88 ms em média e 4,21 no pior; 66 consultas em média e 560 no pior. São 147 pedidos do *Realistic*, com relógio sintético e outros programas abertos: ordem de grandeza, e não custo. Ver [05](05_ApproachAndStancePlanning.md#o-que-foi-medido) |

As três primeiras linhas vêm do benchmark `reach_01`, em tempo real, com um personagem no estilo *Realistic*. Essas funções são só de C++. No Unreal Insights, os trechos aparecem como `HumanMotion::Perception`, `HumanMotion::Interaction`, `HumanMotion::InteractionPlan` e `HumanMotion::Reach`.

## Como usar em outro projeto

O núcleo pede um `ACharacter` com CharacterMovement, uma malha com esqueleto humano e um pós-processo com o nó **HM Body Mechanics**. Não pede Motion Matching nem os perfis de locomoção.

1. Copie `Plugins/HumanMotion`. `HumanMotionGASP` só serve a quem tem o template.
2. Crie um Animation Blueprint de pós-processo: pose de entrada, conversão para o espaço do componente, **HM Body Mechanics**, conversão para o espaço local, saída. `bContactIsInvertedPercent` só deve ser ligado se as curvas de contato chegarem invertidas, como no Animation Blueprint CMC do template.
3. Acrescente os cinco componentes ao personagem.
4. Em `HM Locomotion`, preencha `PostProcessAnimClass` com o Animation Blueprint do passo 2. O componente o instala na malha no `BeginPlay` e avisa no log se não conseguir. `IsPoseLayerInstalled` confirma.
5. Ainda em `HM Locomotion`, preencha `InputProfile`. Sem ele, a entrada do jogador vem só do vetor de movimento, que muitos personagens normalizam: um ruído da alavanca pode valer como entrada total e cancelar a interação.
6. Em `HM Reach`, preencha `Profile`, ou deixe vazio para usar os padrões de `UHMReachProfile`.
7. Ponha `HM Interaction Target` nos objetos e ajuste `Points`.
8. Chame `Interact` numa tecla.

Com outro esqueleto, troque também os nomes de ossos. Os padrões são os do UEFN Mannequin, e estão em três lugares: no nó de pose, em `SkeletonProfile` da locomoção e em `LeftHand` e `RightHand` do Reach (`HandBone`, `MiddleFingerBone`, `IndexFingerBone`, `LittleFingerBone`). Se faltar um osso da mão, o log avisa e ela não é usada. `PalmOffset` e `FingertipOffset` dizem onde a pele encosta e dependem da malha.

Sem perfil de locomoção, o personagem anda como antes. `MoveTo` usa a aceleração e a frenagem dele, na `WalkSpeed` do `InputProfile` ou, se ela for zero, na `MaxWalkSpeed` do CharacterMovement. Nos dois casos, até `Approach.MaxSpeed`. Virar o corpo no lugar com passos depende das variáveis `HM_TurnInPlace`, `HM_TrajectoryFacing` e `HM_TrajectoryFacingTime` no Animation Blueprint. Sem elas a cápsula vira do mesmo jeito, e a animação do giro é a que o projeto tiver.

### Em C++

O módulo do jogo declara a dependência `HumanMotion` no `Build.cs`.

```cpp
#include "BodyControl/HMBodyControlComponent.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMReachComponent.h"
#include "Interaction/HMSpatialAwarenessComponent.h"
#include "Locomotion/HMLocomotionComponent.h"

// Interaction é um TObjectPtr<UHMInteractionComponent> declarado com UPROPERTY na classe.
AMyCharacter::AMyCharacter()
{
	CreateDefaultSubobject<UHMBodyControlComponent>(TEXT("HMBodyControl"));
	CreateDefaultSubobject<UHMLocomotionComponent>(TEXT("HMLocomotion"));
	CreateDefaultSubobject<UHMSpatialAwarenessComponent>(TEXT("HMSpatialAwareness"));
	CreateDefaultSubobject<UHMReachComponent>(TEXT("HMReach"));
	Interaction = CreateDefaultSubobject<UHMInteractionComponent>(TEXT("HMInteraction"));
}
```

Para tocar um ponto escolhido pelo jogo, e não pelo jogador:

```cpp
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

void AMyCharacter::TouchPoint(UHMInteractionTargetComponent* Target, FName Point)
{
	FHMInteractionPointRef Ref;
	Ref.Target = Target;
	Ref.Point = Point;

	FHMInteractionOptions Options;
	Options.Mode = EHMApproachMode::Automatic;
	Options.Priority = 5;

	if (!Interaction->InteractWith(Ref, Options))
	{
		// Recusado agora, ou ignorado porque há outro pedido que não cede.
	}
}
```

### Em Blueprint

`Interact`, `InteractWith`, `Cancel`, `Interrupt`, `Release`, `SetMode`, `SetHand`, `GetRecord`, `IsInteracting`, `HasPending` e `IsBusy` são nós de `HM Interaction`. Na categoria Debug há `Explain` e `SetRecordStances`. `Defaults` guarda as opções usadas por `Interact`. Os eventos estão em [13](13_StateMachineAndCancellation.md). No objeto, `OnTouched` e `OnTouchEnded` trazem o ponto, o personagem e a mão.

`Cancel` é a desistência do jogador e respeita a política `Locked`. `Interrupt` para já, seja qual for a política, descarta o pedido que espera e apressa um braço que já voltava. É o que chamar antes de teleportar, trocar ou tomar o personagem.

`SetApproachMode`, de `HM Spatial Awareness`, não deve ser usado junto com `HM Interaction`: ela o reescreve a cada tick com `Defaults.Mode`. O caminho é `SetMode`.

## Como desligar

Sem pedido em andamento, nada da interação move o corpo. O que sobra é o custo da percepção, da medida do corpo e da cópia das articulações.

| Para desligar | Faça | Efeito |
|---|---|---|
| A percepção | `SetPerceptionEnabled(false)` em `HM Spatial Awareness` | Solta o alvo escolhido. `InteractWith` com alvo explícito continua |
| O deslocamento | `SetMode` com `Manual`, ou `bAllowApproach` falso no ponto | Fora de alcance, o pedido é recusado com o motivo |
| Um alvo ou um ponto | `SetTargetEnabled(false)` ou `SetPointEnabled` | Quem estiver tocando termina com `TargetDisabled` |
| O tronco, a pelve, a clavícula | `Limits.TrunkInfluence`, `PelvisInfluence` e `ClavicleInfluence` em 0 | Sobra o mínimo necessário para chegar. Não proíbe a participação |
| O olhar | `Gaze.Weight` em 0 | A cabeça segue a locomoção |
| A conferência da cabeça | `Clearance.HeadRadius` em 0 | Ela pode encostar em algo ao se inclinar |
| A conferência depois de começar | `Clearance.RecheckRate` em 0 | Um obstáculo novo não interrompe a mão a caminho nem o braço em contato |
| Todo controle corporal na pose | `hm.Locomotion.Feature BodyControl 0` | As regiões pedidas saem da pose numa rampa suavizada de 0,35 s (`ControlFadeTime`, no código) e voltam em outra igual, ao religar. Um alcance pedido com o controle desligado termina com `TimedOut`. Um toque em andamento perde o contato e termina com `TargetMoved` |
| A locomoção da fase 2 | Perfil *Original*, com `hm.Locomotion.Profile Original` ou a tecla **L** | O personagem anda como no template. A interação continua funcionando |
| Tudo da interação | Retirar `HM Interaction`, `HM Reach` e `HM Spatial Awareness` do personagem | Fica a fase 2 |
| Tudo do HumanMotion | Usar o personagem do template | Os originais nunca foram alterados |

Cada componente devolve no `EndPlay` o que tomou: a Interaction termina o pedido, solta a reserva e descarta com evento o que esperava, o Reach solta as regiões e desliga a cópia das articulações, a Locomotion restaura o CharacterMovement e o Animation Blueprint.

## O que o sistema não faz

| Não faz | Por quê |
|---|---|
| Contornar obstáculos andando | Não há navegação. A aproximação é uma reta livre. No modo padrão, `Assisted`, vai até 60 cm (`Approach.AssistedDistance`) e 75° de giro (`Approach.AssistedTurn`); em `Automatic`, até 320 cm (`Approach.AutomaticDistance`). Mais longe, quem leva o personagem é o jogo |
| Pegar, empurrar ou abrir | `Kind` é só um rótulo. O objeto decide o que o toque significa, ouvindo `OnTouched` |
| Fechar os dedos | O contato é a palma ou a ponta dos dedos. O punho é orientado, e os dedos ficam como a animação os deixou |
| Usar as duas mãos | O registro, a reserva e o alcance são de uma mão |
| Reagir a forças | O equilíbrio é uma conta geométrica do centro de massa. Não há simulação |
| Alcançar andando | O corpo é medido parado, e a mão só sai com os pés assentados. Em contato, o alvo pode se mover, mas andar encerra o toque. Numa interação `Locked`, o movimento do jogador é ignorado do começo ao fim do toque: na aproximação, pelo `MoveTo`; nas outras etapas, porque a Interaction o retém |
| Replicar em rede | Não há código de replicação na interação. Cada máquina veria só os pedidos feitos nela |
| Aproximar-se agachado | `MoveTo` recusa quem está agachado, no ar ou numa montagem com movimento de raiz |
