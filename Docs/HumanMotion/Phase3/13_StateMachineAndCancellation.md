# Estados, eventos e cancelamento

`UHMInteractionComponent` conduz um pedido por vez, do começo ao fim. Onde ele se encaixa no quadro e nos outros componentes está em [01](01_SpatialAwarenessArchitecture.md). Cada pedido tem um registro, `FHMInteractionRecord`, com a etapa em que está (`State`), como acabou (`Outcome`) e por quê (`Reason`).

Estado e resultado são coisas separadas. O resultado sai no instante em que a interação acaba. O estado continua mudando depois, enquanto o braço volta.

| Função | Verdadeiro |
|---|---|
| `IsInteracting` | Do pedido ao resultado |
| `IsBusy` | Do pedido até o corpo inteiro voltar à locomoção |
| `HasPending` | Enquanto um pedido espera o braço anterior voltar |

## Estados

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Evaluating: pedido
    Evaluating --> Approaching: fora de alcance, ou há lugar melhor
    Evaluating --> Aligning: ao alcance, corpo ainda em movimento
    Evaluating --> Preparing: ao alcance, corpo assentado, caminho livre
    Evaluating --> Idle: recusa, cancelamento ou falha
    Approaching --> Aligning: chegou
    Approaching --> Evaluating: parou antes, restam tentativas
    Approaching --> Idle: cancelamento ou falha
    Aligning --> Evaluating: assentou
    Aligning --> Idle: cancelamento ou falha

    Preparing --> Reaching: a mão sai
    Reaching --> PreContact: perto da superfície
    PreContact --> Contact: fim da trajetória e palma na tolerância
    Contact --> Holding: acomodou
    Contact --> PreContact: palma fora da tolerância
    Holding --> PreContact: palma fora da tolerância
    PreContact --> Holding: palma de volta
    Preparing --> Recovering: fim antes de a mão sair
    Reaching --> Retracting: fim
    PreContact --> Retracting: fim
    Contact --> Retracting: fim
    Holding --> Retracting: fim
    Retracting --> Recovering: a mão voltou
    Recovering --> Idle: tronco e pelve voltaram
```

Dois caminhos ficam fora do desenho:

- Se outro sistema toma o braço entre `Preparing` e `Holding`, o estado vai direto a `Idle`, porque não sobra o que recolher. Durante a volta ninguém confere a disputa, e ela corre até o fim.
- Numa volta urgente com a mão já fora do lugar, mão e tronco terminam juntos. O estado passa de `Retracting` a `Idle`, sem `Recovering`. Se a mão ainda não saiu, vale o desenho: de `Preparing` a `Recovering`, enquanto o tronco volta.

| Estado | O personagem | Sai quando |
|---|---|---|
| `Idle` | Está na locomoção | Alguém pede |
| `Evaluating` | Continua o que fazia | A avaliação decide. Dura mais de um quadro só se o jogador ainda move o personagem ou se o corpo ainda não foi medido. Um pedido `Locked` não espera o jogador |
| `Approaching` | Anda até a posição escolhida. A menos de 220 cm, olha para o alvo | `MoveTo` termina |
| `Aligning` | Para, termina de virar e junta os pés, olhando para o alvo | O corpo assenta |
| `Preparing` | Olha para o alvo e começa a levar o tronco. A mão ainda não saiu | Passa a antecedência do olhar (`Timing.GazeLead`, menor nos alcances fáceis) |
| `Reaching` | Leva a mão | A mão entra no trecho final |
| `PreContact` | Chega pela normal da superfície | A palma mede dentro da tolerância, com ao menos 99,5% da trajetória. Antes do fim dela, vale metade da tolerância. Ver [11](11_ContactAndAlignment.md) |
| `Contact` | Encosta e acomoda a mão | Passam 0,10 s do fim da trajetória (`SettleTime`), ou a palma sai da tolerância |
| `Holding` | Mantém o toque | O tempo de permanência acaba, alguém solta, ou a palma sai da tolerância |
| `Retracting` | Recolhe a mão | A mão chega ao lugar da animação |
| `Recovering` | Devolve tronco e pelve | Os dois terminam |

De `Preparing` em diante, quem decide o estado é `UHMReachComponent`, pelo progresso da trajetória e pelo contato medido. A Interaction copia essa fase no tick seguinte. A exceção é o quadro da chegada: ao ler o contato, ela já passa a `Contact`.

O corpo está assentado quando a cápsula parou (menos de 3 cm/s por mais de 0,05 s), o corpo não gira (menos de 12 °/s por mais de 0,08 s), não há passos de giro em andamento e os dois tornozelos pararam (menos de 8 cm/s por mais de 0,08 s). Os tornozelos são medidos em relação ao corpo, então a regra vale também numa plataforma em movimento. Sem isso, a mão sairia com um pé no ar, e o tronco arrastaria os pés.

### Limites de tempo

Só a permanência pode durar sem limite, com `bHoldUntilReleased`. As outras esperas acabam sozinhas.

| Espera | Limite | Nome | Ao vencer |
|---|---|---|---|
| Jogador soltar a direção, ou primeira medida do corpo | 0,40 s | `InputGrace` | `PlayerMoved` ou `InvalidData` |
| Aproximação | 6 s | `Approach.Timeout` | Reavalia de onde parou. Na terceira aproximação (`MaxApproaches`), `ApproachFailed` |
| Alinhamento | 1,6 s | `AlignTimeout` | `TimedOut`. A contagem recomeça enquanto há um giro com passos, que tem limite próprio: 2,5 s (`TurnInPlaceTimeout`) |
| Chegada da mão ao contato | Duração prevista + `Timing.GazeLead` + 1,0 s | `ReachTimeout` | `TimedOut` |
| Contato perdido voltar | 0,60 s | 2 × `Contact.LostContactTime` + 0,1 s | `TargetMoved` |
| Pedido esperando o braço anterior | 2,0 s | `PendingTimeout` | O pedido é descartado: `OnInteractionFailed`, com `Refused` e `HandBusy` |

Os nomes com ponto são propriedades do `UHMReachProfile`. Os outros são constantes em `HMInteractionComponent.cpp`, menos `TurnInPlaceTimeout`, que está em `HMLocomotionComponent.cpp`.

## Começar

`Interact` pede o alvo selecionado com as opções de `Defaults`. `InteractWith` recebe o ponto e as opções. Se já existe um toque em andamento, `Interact` o solta, com ou sem prazo.

| Situação de `InteractWith` | Devolve | O que acontece |
|---|---|---|
| Corpo livre, avaliação positiva ou pendente | verdadeiro | Começa agora |
| Corpo livre, avaliação negativa | falso | Recusado. O motivo está em `GetRecord` e em `OnInteractionFailed` |
| Sem ponto definido | falso | Nada acontece: o registro não muda e nenhum evento sai |
| Mesmo ponto já em andamento | falso | Ignorado, como acima |
| Outro pedido em andamento que não cede | falso | Ignorado, como acima |
| Outro pedido em andamento que cede | verdadeiro ou falso, conforme o novo | O atual termina com `Interrupted`. O novo começa agora ou, se o braço já estava em uso, espera a volta |
| Braço ainda voltando, sem outro pedido em espera | verdadeiro | O pedido espera e começa quando o corpo ficar livre |

Um pedido cede ao novo se o novo tem prioridade maior, ou se tem a mesma prioridade e o atual é `Anytime`.

| `Interrupt` | O jogador interrompe andando ou com `Cancel` | Um pedido de prioridade igual substitui | Um de prioridade maior substitui |
|---|---|---|---|
| `Anytime` | Sim | Sim | Sim |
| `HigherPriority` | Sim | Não | Sim |
| `Locked` | Não | Não | Sim |

Um ponto com `bCancellable` falso transforma qualquer pedido nele em `Locked`.

### O pedido em espera

Só um pedido espera por vez. A vaga dele segue a mesma regra de prioridade, `Locked` inclusive.

| `InteractWith` com outro pedido já em espera | Devolve | O que acontece |
|---|---|---|
| Mesmo ponto | verdadeiro | Continua um pedido só, com o prazo que já corria. As opções novas valem se ele cederia a elas. Num ponto com `bCancellable` falso, ele continua `Locked` |
| Outro ponto, e o que espera cede | verdadeiro | O antigo termina com `Interrupted`. O prazo recomeça |
| Outro ponto, e o que espera não cede | falso | Ignorado |
| Outro ponto, pedido por quem está ouvindo o descarte do antigo | falso | Ignorado. Sem isso, dois ouvintes se descartariam sem fim |

Quem sai da espera sem começar também emite um evento:

| Causa | Evento | Resultado |
|---|---|---|
| Passaram 2 s | `OnInteractionFailed` | `Refused`, `HandBusy` |
| `Cancel`, se o pedido não é `Locked` | `OnInteractionCancelled` | `Cancelled`, `PlayerCancelled` |
| Outro pedido tomou a vaga, `Interrupt`, ou fim do jogo | `OnInteractionCancelled` | `Cancelled`, `Interrupted` |

O registro desse evento tem `Id` próprio, `State` em `Idle` e, em `Elapsed`, o tempo de espera. `GetRecord` continua com o da interação anterior.

O alvo não é conferido nem reservado durante a espera. Isso acontece quando o pedido começa, e uma recusa sai então por `OnInteractionFailed`.

## Eventos

```mermaid
sequenceDiagram
    participant J as Quem pede
    participant I as HM Interaction
    participant T as Alvo

    J->>I: InteractWith
    I->>T: reserva o ponto
    I-->>J: OnInteractionStarted
    opt fora de alcance
        I-->>J: OnApproachStarted
    end
    I-->>J: OnReachStarted
    I->>T: OnTouched
    I-->>J: OnContact
    opt contato perdido e refeito
        I->>T: OnTouchEnded
        I-->>J: OnContactLost
        I->>T: OnTouched
        I-->>J: OnContact
    end
    I->>T: solta a reserva
    I->>T: OnTouchEnded
    I-->>J: OnInteractionCompleted, Cancelled ou Failed
    Note over I: o braço ainda volta
```

| Evento | Quando | `Record.State` na hora |
|---|---|---|
| `OnTargetSelected` | A percepção escolheu outro ponto. Não sai quando a escolha fica vazia | Sem registro |
| `OnInteractionStarted` | O pedido foi aceito e o ponto, reservado | `Evaluating` ou `Approaching` |
| `OnApproachStarted` | Primeira saída do lugar. As correções seguintes não o repetem | `Approaching` |
| `OnReachStarted` | O braço foi obtido | `Preparing` |
| `OnContact` | A mão tocou na pose do quadro anterior: dentro da tolerância, ou de metade dela se a trajetória ainda não tinha terminado | `Contact` |
| `OnContactLost` | Mais de 0,25 s fora da tolerância (`Contact.LostContactTime`). O estado já tinha voltado a `PreContact` logo depois de a palma sair | `PreContact` |
| `OnInteractionCompleted` | O tempo de permanência acabou, ou alguém chamou `Release` | `Retracting` |
| `OnInteractionCancelled` | Jogador, queda, outro pedido, outro sistema ou `Interrupt`. Também um pedido que saiu da espera | `Retracting`, `Recovering` ou `Idle` |
| `OnInteractionFailed` | Falha ou recusa, inclusive a de quem esperou demais. `Outcome` distingue as duas | `Retracting`, `Recovering` ou `Idle` |

Para reagir à chegada da mão, use `OnContact`. Para saber se ela está no alvo neste momento, compare o `State` de `GetRecord` com `Contact` e `Holding`.

Regras que o código mantém:

- Cada pedido emite um único evento final, e ele é o último. Vale também para os recusados e para os que saíram da espera. Não emitem nada os ignorados das tabelas acima, nem a repetição de um ponto que já espera.
- `OnInteractionStarted`, `OnApproachStarted` e `OnReachStarted` saem no máximo uma vez.
- `OnContact` só se repete depois de `OnContactLost`.
- `OnTouched` sai antes de `OnContact`, e `OnTouchEnded`, antes de `OnContactLost`. Se quem ouve o alvo encerra a interação ali, o segundo evento não sai: vem direto o evento final.
- Os eventos de `HM Interaction` levam uma cópia do registro. Quem os ouve pode pedir outra interação, cancelar ou destruir o alvo. Um alvo destruído ali encerra a interação no quadro seguinte, com `TargetDestroyed`, a não ser que ela tenha terminado antes.
- O corpo já está sendo devolvido quando o evento final sai. Um pedido feito dentro dele espera o braço voltar, se ele estava em uso.

`Refused` quer dizer que `OnInteractionStarted` não saiu, e `Failed`, que saiu. Um pedido `Cancelled` pode ter acabado antes de começar, na avaliação ou na espera. Não conte pares de início e fim: conte os finais.

`OnTouched` e `OnTouchEnded` são do `UHMInteractionTargetComponent` e servem ao objeto, que não precisa conhecer o personagem de antemão.

```cpp
// No cabeçalho da classe, com #include "Interaction/HMInteractionComponent.h":
UFUNCTION()
void HandleInteractionEnded(const FHMInteractionRecord& Record);

// No BeginPlay:
Interaction->OnInteractionCompleted.AddDynamic(this, &AMyCharacter::HandleInteractionEnded);
Interaction->OnInteractionCancelled.AddDynamic(this, &AMyCharacter::HandleInteractionEnded);
Interaction->OnInteractionFailed.AddDynamic(this, &AMyCharacter::HandleInteractionEnded);
```

## Cancelar

### Por causa

A cada tick, antes de avançar a etapa, a Interaction confere estas causas, nesta ordem. A primeira que valer encerra.

| Causa | Resultado | Volta | Vale com `Locked` |
|---|---|---|---|
| Alvo destruído, desativado, reservado por outro, sem a etiqueta que exige do personagem, ou ponto removido | `Failed`, com o motivo do alvo | normal | Sim |
| Personagem fora do chão, ou pulo pedido neste quadro e possível | `Cancelled`, `Falling` | urgente | Sim |
| Outro sistema tomou o braço | `Cancelled`, `Interrupted` | imediata, sem recolher | Sim |
| Entrada do jogador de 0,3 ou mais (`Approach.CancelInput`) | `Cancelled`, `PlayerMoved` | urgente se já corria em sprint ou acima de 420 cm/s; senão normal | Não |
| Alvo acima de 75 cm/s (`Contact.MaxTargetSpeed`) por mais de 0,25 s | `Failed`, `TargetMoved` | normal | Sim |

O pulo é visto antes de o corpo sair do chão. Esperar por ele deixaria a mão presa ao objeto no quadro em que o personagem sobe.

A Interaction roda antes da locomoção e lê a marcha do quadro anterior. Por isso, quem está parado e dispara em sprint tem a volta normal: foi o que HM_106 mediu, com 13 cm/s no fim da interação. A volta urgente por velocidade não apareceu em nenhum teste.

A entrada do jogador só cancela uma interação já aceita. Na primeira avaliação ele ainda pode estar soltando a direção, e tem 0,40 s para isso.

Antes de `OnInteractionStarted`, `Failed` vira `Refused`, com o mesmo motivo. É o caso de um alvo que some enquanto o jogador solta a direção. No instante do pedido ainda não há o que cancelar: um personagem no ar também dá `Refused`, com `Falling`.

Fora do tick, valem as chamadas:

| Chamada | Resultado | Volta |
|---|---|---|
| `Cancel` | `Cancelled`, `PlayerCancelled`. Ignorada com `Locked`. Vale também para o pedido em espera | normal |
| `Interrupt` | `Cancelled`, `Interrupted`, mesmo com `Locked`. Descarta também o pedido em espera e apressa um braço que já voltava | urgente |
| `Release`, em contato | `Completed`. Fora do contato, nada | normal |
| Pedido novo que substitui | `Cancelled`, `Interrupted` | normal |
| Componente ou personagem saindo do jogo | `Cancelled`, `Interrupted`, também para o pedido em espera | urgente |

`Cancel` é a desistência do jogador. `Interrupt` é para o jogo: quem vai teleportar, trocar ou assumir o personagem. O laboratório a chama ao teleportar e ao trocar de personagem. Não a confunda com a propriedade `Interrupt` das opções, que é a política do pedido.

Enquanto o alvo está rápido demais, a mão não o persegue. Ela perde velocidade e para onde está. Se ele desacelerar antes de 0,25 s, o alcance continua; se não, a interação acaba.

### Por etapa

| Etapa | `Cancel` | O jogador anda | Pulo ou queda | O alvo some |
|---|---|---|---|---|
| `Evaluating` | Acaba. O olhar volta, se já estava no alvo | Num pedido novo, tem 0,40 s para soltar a direção; depois, `PlayerMoved`. Numa reavaliação, vale no mesmo quadro | Acaba | Acaba |
| `Approaching` | Freia até parar. O olhar volta | Vale no mesmo quadro. O olhar volta | O deslocamento acaba na hora. O olhar volta | Freia até parar. O olhar volta |
| `Aligning` | O olhar volta | Vale no mesmo quadro | O olhar volta | O olhar volta |
| `Preparing` | O tronco volta de onde estiver | O tronco volta com o corpo já andando | Volta urgente | O tronco volta |
| `Reaching`, `PreContact` | A mão volta do meio do caminho | A mão volta com o corpo já andando | Volta urgente | A mão volta do meio do caminho |
| `Contact`, `Holding` | Solta e recolhe | Solta e recolhe andando | Volta urgente | Solta e recolhe |
| `Retracting`, `Recovering` | O resultado já saiu. Só descarta um pedido em espera | O braço acompanha o corpo | O braço termina a volta | Sem efeito |

Sem o braço em uso, o olhar volta em `Timing.RecoveryTime`, ou em `Timing.UrgentCancelTime` se a causa é urgente.

O jogador nunca espera o braço. A locomoção não consulta a interação: a entrada chega ao CharacterMovement no mesmo quadro, e o braço volta por cima do movimento.

Isso é possível porque, no recolhimento, o alvo da mão passa do mundo para o referencial do corpo e acompanha o ombro. Quem sai andando leva o braço junto, em vez de deixá-lo preso ao objeto. Se a volta começa no meio da ida, a mão passa ao caminho novo com a posição e a velocidade que tinha, e não salta.

A exceção é o pedido `Locked`. De quando a interação começa até o resultado, a entrada de movimento do jogador é ignorada: na aproximação, por `MoveTo`; nas outras etapas, por `SetPlayerInputHeld`, da `HM Locomotion`. Um pedido `Locked` que ainda espera o braço anterior não retém nada. A entrada volta a valer quando a interação termina, mesmo que o personagem ainda esteja freando de um `MoveTo`. Pulo e queda continuam a encerrar um pedido `Locked`.

### Durante a ida e o contato

Outras quatro situações encerram o alcance por dentro:

| Situação | Resultado |
|---|---|
| O alvo saiu mais de 1,5 cm de onde estava e deixou de ser alcançável por mais de 0,25 s | `Failed`, `TargetMoved` |
| Na ida, duas conferências seguidas encontram o caminho obstruído (`BlockedChecksNeeded`, a 12 por segundo) | `Failed`, `PathObstructed` ou `ArmObstructed` |
| Com a mão no alvo, duas conferências seguidas encontram algo no lugar do braço ou do antebraço. A mão não conta | `Failed`, `ArmObstructed` |
| O braço foi solto sem que a Interaction pedisse | `Failed`, `Interrupted` |

A distância de 1,5 cm existe por causa do corpo, não do alvo. Um corpo que ainda assenta pode tornar a conta inalcançável por pouco. Com o alvo no lugar, a mão segue na solução anterior, e quem decide é o contato medido. O mesmo vale quando outro sistema toma o tronco ou a pelve no meio: a postura é refeita com o que sobrou e, se assim não alcança, a mão segue na anterior. Ver [14](14_BodyControlIntegration.md#outro-sistema-chega-no-meio).

## O tempo da volta

| Volta | Mão | Tronco e pelve |
|---|---|---|
| Depois de completar | `Timing.RetractScale` × duração da ida | + `Timing.RecoveryTime` |
| Cancelamento normal | O mesmo, limitado a `Timing.CancelTime` | + `Timing.RecoveryTime` |
| Urgente | O maior entre `Timing.UrgentCancelTime` e o que falta da curva a 260 cm/s | Junto com a mão |
| Urgente, com o braço já voltando | O mesmo, sem passar do tempo que faltava | Junto com a mão |
| Outro sistema tomou o braço | As regiões saem em `Timing.UrgentCancelTime`, sem trajetória | O mesmo |

As duas primeiras nunca duram menos de 0,15 s.

Antes de uma volta que não é urgente, até quatro caminhos são conferidos contra o mundo: o direto, o que passa por cima da borda pela frente, o da ida e o que passa por cima dela com recuo. Vale o primeiro livre. Numa volta que começa no meio, conta só o trecho já percorrido. Ver [10](10_HandTrajectory.md).

| Propriedade | Realistic | Responsive |
|---|---|---|
| `RetractScale` | 0,9 | 0,8 |
| `CancelTime` | 0,45 s | 0,28 s |
| `UrgentCancelTime` | 0,24 s | 0,12 s |
| `RecoveryTime` | 0,25 s | 0,15 s |

A mão termina a volta no lugar que a animação lhe dá naquele quadro, que pode ser o de uma passada. Não há pose de descanso fixa. No fim, as regiões são soltas em mais 0,10 s.

Tempo medido em HM_104 a HM_108 e HM_119, a partir do evento final, com o estilo de alcance *Realistic* nos dois perfis de locomoção:

| Volta | Até `Idle` | Até soltar a última região |
|---|---|---|
| Antes de o braço ser obtido (`Evaluating`, `Approaching`, `Aligning`) | No mesmo quadro | De 0 a 0,25 s, conforme o quanto o olhar já tinha virado |
| No começo de `Preparing`, antes de o tronco sair | 0,02 a 0,03 s | 0,02 a 0,03 s |
| Normal, de `Reaching` a `Holding` | 0,70 a 0,72 s | 0,77 a 0,78 s |
| Urgente, em `Reaching` (pulo, queda) | 0,25 s | 0,32 s |
| Urgente, em `Holding` (pulo) | 0,33 s | 0,40 s |
| Urgente, em `Holding` (personagem que renasce) | 0,37 s | 0,13 s: ao renascer, o executor cancela todas as regiões |
| Braço tomado por outro sistema | No mesmo quadro | 0,23 s |
| Depois de completar, sem troca de estilo no meio | 0,97 a 1,15 s | 1,03 a 1,22 s |

No estilo *Responsive*, nenhum cancelamento foi medido. Só há a volta depois de completar, em HM_113: 0,63 a 0,67 s até soltar tudo, contra 1,05 a 1,15 s do *Realistic* no mesmo teste.

## O que é devolvido

Toda interação em andamento termina numa única função, `Finish`. Ela faz sempre o mesmo, nesta ordem:

1. Grava o resultado, o motivo e o tempo.
2. Encerra o deslocamento que ela mesma pediu: na hora se o jogador andou ou se a causa é urgente; freando nos outros casos, inclusive em `Cancel`. Se ela não pediu nenhum, ou se o dela já acabou, um `MoveTo` de outro sistema continua. A entrada do jogador, se estava retida, é solta.
3. Devolve o corpo: só o olhar se o braço não saiu; braço, tronco, pelve e olhar se saiu.
4. Devolve a percepção ao ritmo normal.
5. Solta a reserva do ponto.
6. Avisa o alvo com `OnTouchEnded`, se havia contato.
7. Emite o evento final.

O corpo vem antes dos avisos porque um ouvinte pode destruir o alvo, ou o próprio personagem. A cópia do registro que o evento final leva é feita antes do passo 6: se quem ouve o alvo pede outra interação, o fim desta sai com o registro certo.

| O que foi tomado | Quem devolve |
|---|---|
| Ponto do alvo | `Finish`. A reserva de um personagem destruído também deixa de valer |
| Braço, tronco, pelve e cabeça | `UHMReachComponent`, no fim da volta |
| Rotação do CharacterMovement durante `MoveTo` | `UHMLocomotionComponent`, no fim do deslocamento |
| Entrada de movimento do jogador, num pedido `Locked` | `Finish` |

## Motivos

`Outcome` diz que tipo de fim foi:

| `Outcome` | Significado | Evento |
|---|---|---|
| `Completed` | Tocou e cumpriu a permanência, ou foi solto | `OnInteractionCompleted` |
| `Cancelled` | Alguém quis parar, ou algo mais importante aconteceu | `OnInteractionCancelled` |
| `Failed` | Foi aceito e não deu | `OnInteractionFailed` |
| `Refused` | Não chegou a ser aceito, ou esperou o braço por mais de 2 s | `OnInteractionFailed` |

`Reason` diz por quê:

| Motivo | Texto no HUD | Origem |
|---|---|---|
| `TooFar`, `TooClose`, `TooHigh`, `TooLow` | longe demais, perto demais, alto demais, baixo demais | Avaliação, ou os limites de distância do ponto |
| `BehindBody` | fora do giro confortável do tronco | Avaliação |
| `WrongSide` | lado errado da superfície | `MaxAngle` do ponto, ou avaliação de uma superfície de costas para o personagem |
| `WristLimit` | o punho não chega à orientação | Avaliação |
| `Unbalanced` | perderia o equilíbrio | Avaliação |
| `HandNotAllowed` | mão não permitida | O pedido e o ponto exigem mãos diferentes, ou só servia uma mão que não existe |
| `HandBusy` | mão ocupada | Outro sistema controla o braço que serviria, ou o pedido esperou o braço por mais de 2 s |
| `NoStance` | nenhuma posição de onde alcançar | Planejamento |
| `PathObstructed` | caminho obstruído | A reta até a posição, ou o caminho da mão |
| `ArmObstructed` | sem espaço para o braço | O antebraço, o cotovelo ou o braço bateriam, ou algo surgiu no lugar deles |
| `BodyObstructed` | a cabeça bateria em algo | O tronco levaria a cabeça a um obstáculo |
| `ApproachFailed` | a aproximação falhou | `MoveTo` recusou, ou não chegou em três tentativas |
| `TargetDisabled` | alvo desativado | O alvo ou o ponto |
| `MissingRequirement` | falta um requisito do alvo | O personagem não tem a etiqueta que o ponto exige em `RequiredTag` |
| `TargetReserved` | alvo em uso por outro personagem | Reserva |
| `TargetDestroyed` | alvo destruído | O objeto saiu do jogo |
| `TargetMoved` | o alvo se moveu | Saiu do alcance, correu demais, obrigou a mais de oito replanejamentos, ou o contato perdido não voltou em 0,6 s |
| `PlayerMoved` | o jogador se moveu | Entrada de movimento |
| `PlayerCancelled` | cancelado pelo jogador | `Cancel` |
| `Interrupted` | interrompido por outro sistema | Pedido novo, `Interrupt`, braço tomado, `MoveTo` cancelado por fora, fim do jogo |
| `Falling` | em queda | Fora do chão, ou pulo pedido |
| `TimedOut` | tempo esgotado | Alinhamento ou contato que não veio |
| `InvalidData` | dados inválidos | Ponto inexistente, valor não finito, ou corpo ainda não medido |

`Occluded` (alvo encoberto) e `OutOfView` (fora do campo de visão) aparecem só nos candidatos da percepção. Não encerram uma interação: um pedido com alvo explícito não confere a visão, só o caminho do braço.

## Os testes

| Teste | O que cobre |
|---|---|
| HM_104 | `Cancel` em cada etapa, da avaliação à recuperação |
| HM_105 | Sair andando em cada etapa, da aproximação à recuperação |
| HM_106 | Pulo com a mão a caminho e em contato, sprint na aproximação e em contato, piso que some |
| HM_107 | Alvo que some, foge ou é destruído |
| HM_108 | Troca de alvo, prioridades, pedido `Locked`, braço tomado por outro sistema |
| HM_111 | Vinte toques seguidos: nada se acumula |
| HM_119 | Mudanças no meio: placa no lugar do antebraço, personagem que renasce, controle corporal desligado, estilo e percepção trocados com a mão a caminho |

Além do resultado e do motivo, eles conferem que os eventos saíram em ordem, que os pés não foram arrastados, que a mão não saltou e que nada ficou preso depois do fim: nem reserva, nem região, nem etapa. Só HM_111 confere se o braço entra no cenário. Em HM_119 ele entra, e o número está em [12](12_ObstacleAwareness.md#com-a-mão-no-alvo).

Resultado: os sete testes foram aprovados nas três execuções do perfil de locomoção *Realistic* e na do *Responsive*. O atraso entre a causa e o evento final, a 60 quadros por segundo:

| Causa | Atraso |
|---|---|
| `Cancel`, pedido novo que substitui, personagem que renasce | No mesmo quadro |
| Entrada do jogador, pulo, alvo que some ou é destruído, braço tomado | 1 quadro (0,02 s) |
| Piso que some | 2 quadros (0,03 s) |
| Placa no lugar do antebraço | 0,12 s no *Realistic*, 0,13 s no *Responsive* |
| Alvo que foge | 0,40 s |
| Controle corporal desligado | 0,65 s |

No laboratório, a estação H tem um alvo com permanência de 3 s, um que some e um que foge. **F** toca e solta. **X** cancela, também um pedido em espera.

## Limites

- `Locked` retém só a entrada de movimento. O jogador ainda pode pular, e o pulo encerra a interação. Para impedi-lo, o jogo precisa bloquear o pulo.
- `InteractWith` devolver verdadeiro não garante que a interação comece: o pedido pode ter ficado em espera. Quem depende da resposta deve ouvir `OnInteractionStarted` e os eventos finais.
- O pedido é aceito um passo antes de o braço ser obtido. Se o controle corporal recusa o braço, a interação tenta a outra mão e, se o modo permite, outra posição. Sem saída, termina como `Failed`, com `HandBusy` ou com o motivo da procura, logo depois de `OnInteractionStarted`. Só acontece se alguém toma o braço entre a avaliação e o pedido, por exemplo quem ouve esse evento. As regras estão em [14](14_BodyControlIntegration.md#outro-sistema-já-estava-lá).
- Quando outro sistema toma o braço, não há volta a esperar. Uma interação pedida dentro de `OnTouchEnded` começa ali mesmo, e o `OnInteractionStarted` dela sai antes do evento final da anterior. Para receber os eventos em ordem, peça nos eventos de `HM Interaction`.
- Há um registro só. Quando um pedido novo começa, o anterior deixa de estar em `GetRecord`, e um pedido que saiu da espera nunca esteve. Guarde a cópia que vem no evento.
