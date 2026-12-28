# O alcance e o controle corporal

O alcance não escreve na pose. Ele pede regiões do corpo ao `UHMBodyControlComponent`, como qualquer outro sistema, e as devolve no fim. Quem decide se ele pode, e com que peso, é o mesmo árbitro da fase 2, descrito em [../Phase2/08_BodyControlArchitecture.md](../Phase2/08_BodyControlArchitecture.md).

Assim existe uma única lista de prioridades. Uma lanterna, um escudo e um alcance disputam o braço pelas mesmas regras, e nenhum precisa conhecer o outro.

Este documento trata da disputa e da convivência. O que cada pedido leva à pose está em [06_FullBodyReaching.md](06_FullBodyReaching.md) e [09_GazeAndAnticipation.md](09_GazeAndAnticipation.md).

## O que o alcance pede

| Região | Modo | Peso | Entrada | Saída | Rótulo |
|---|---|---|---|---|---|
| `LeftArm` ou `RightArm` | `Override` | 1 | 0,10 s (`ControlBlend`) | `Timing.UrgentCancelTime` | Alcance |
| `Spine` | `Additive` | 1 | 0,10 s | `Timing.UrgentCancelTime` | Alcance |
| `Pelvis` | `Additive` | 1 | 0,10 s | `Timing.UrgentCancelTime` | Alcance |
| `Head` | `Override` | `Gaze.Weight` (0,85) | `Timing.GazeLead` + 0,10 s | `Timing.RecoveryTime` | Olhar |

Os quatro usam a prioridade `BodyPriority` do `UHMReachProfile`, 20 por padrão. Quem pede é o próprio `UHMReachComponent`: se ele for destruído, o árbitro devolve tudo sozinho.

O braço livre, as pernas e os pés não são pedidos. Continuam com a locomoção. Mas o pedido da pelve leva `bPlantFeet`: com o corpo parado, o nó de pose segura os pés onde estão enquanto a pelve se move. As condições estão em [06_FullBodyReaching.md](06_FullBodyReaching.md).

O tronco e a pelve são somados, e não substituídos, por dois motivos. A coluna contém os dois braços e a cabeça na hierarquia de disputa: pedi-la como `Override` tiraria o braço livre de quem o estivesse usando. E a inclinação do alcance se soma à respiração e ao balanço, em vez de congelá-los.

### Peso e progresso são duas coisas

| Valor | O que diz | Quem muda |
|---|---|---|
| Peso do pedido | Quanto o alcance manda na região | O árbitro, na disputa e nas transições |
| `EffectorAlpha` | Onde a mão está entre o lugar da animação (0) e o alvo (1) | O alcance, pela trajetória |
| `EffectorRotationAlpha` | Quanto a mão já girou para a orientação do alvo. Completa-se antes, em 76% do caminho | O alcance, pela trajetória |

O peso sobe em 0,10 s (`ControlBlend`), e a transição não aparece: em progresso 0, o alcance com peso 1 deixa a mão onde a animação a põe. O movimento vem do progresso. A mão sai depois de uma fração de `Timing.GazeLead`, de 0,45 a 1 conforme o esforço. São 0,09 a 0,20 s no estilo *Realistic*, em geral com o peso já inteiro. No *Responsive*, de 0,04 a 0,08 s, ela sai com o peso ainda subindo. No tronco e na pelve, o progresso já vem multiplicado no `TrunkTurn` e no `PelvisOffset`.

Misturar os dois daria uma mão que chega cedo demais por causa da transição, ou uma disputa resolvida pela metade por causa da trajetória.

### Vida dos pedidos

| Momento | Braço, tronco, pelve | Cabeça |
|---|---|---|
| Aproximação, a menos de 220 cm do alvo | — | Pedida |
| Alinhamento | — | Pedida |
| Começo do alcance | Pedidos | Pedida, se ainda não estava |
| Ida e contato | Alvo atualizado a cada quadro. Tronco ou pelve recusados no começo são pedidos de novo quando os limites mudam | Alvo atualizado a cada quadro |
| Recolhimento | Mantidos: o progresso volta a 0, e o alvo da mão acompanha o ombro | Solta, com transição própria |
| Fim da recuperação | Soltos em 0,10 s | Já solta |
| Outro sistema tomou o braço | Soltos em `Timing.UrgentCancelTime` | Solta no mesmo tempo |

Se o árbitro não der o braço na hora, o alcance não começa e solta o que tiver pedido. A cabeça é diferente. Diante de um `Override` com precedência, o pedido dela fica na fila e assume quando o outro sai. Diante de um `Exclusive` de prioridade igual ou maior, ele é recusado e repetido a cada 0,25 s (`GazeRetryTime`, no código) enquanto houver alvo.

## Quem vence

```mermaid
flowchart TD
    Root --> Pelvis
    Root --> LowerBody
    Root --> Spine
    LowerBody --> LeftLeg --> LeftFoot
    LowerBody --> RightLeg --> RightFoot
    Spine --> Chest
    Chest --> Head
    Chest --> LeftArm --> LeftHand
    Chest --> RightArm --> RightHand

    classDef reach fill:#d9822b,color:#ffffff,stroke:#8a4b10
    classDef add fill:#2b7dd9,color:#ffffff,stroke:#104b8a
    class RightArm,Head reach
    class Spine,Pelvis add
```

Um alcance com a mão direita: em laranja o que ele substitui, em azul o que ele soma. Duas regiões se sobrepõem quando uma contém a outra. Só regiões que se sobrepõem disputam.

As regras do árbitro, em resumo: vence a prioridade maior; no empate, o pedido mais antigo; quem perde sai com transição, espera e volta sozinho quando o outro termina.

### Outro sistema já estava lá

| Pedido existente | Prioridade | O que o alcance faz |
|---|---|---|
| `Override` ou `Exclusive` no braço que serviria, ou na mão dele | menor que 20 | Toma o braço. O outro espera e volta no fim |
| O mesmo | 20 ou mais | Considera a mão ocupada. Usa a outra, se a regra de mão deixa; senão, `HandBusy` |
| `Override` ou `Exclusive` em `Spine`, `Chest` ou `Root` | menor que 20 | Toma o braço, e o outro perde a região inteira até o fim |
| O mesmo | 20 ou mais | As duas mãos contam como ocupadas: `HandBusy` |
| `Override` no outro braço | qualquer | Convive |
| `Override` em `Pelvis` | qualquer | Convive. Os deslocamentos se somam |
| `Override` na cabeça | menor que 20 | Toma o olhar |
| O mesmo | 20 ou mais | Alcança sem olhar |
| Qualquer pedido em `LowerBody`, pernas ou pés | qualquer | Convive |
| `Additive` em qualquer região | qualquer | Convive. Os giros se somam |
| `Exclusive` em `Pelvis` | qualquer | Alcança sem a ajuda da pelve |
| `Exclusive` no outro braço | qualquer | Alcança sem a ajuda do tronco |
| `Exclusive` na cabeça | 20 ou mais | Alcança sem olhar e sem o tronco |

As três últimas linhas têm a mesma causa. Um `Exclusive` que vence a disputa silencia todo pedido somado que se sobreponha a ele, seja qual for a prioridade.

Quem está na fila também conta. Enquanto o alcance ainda segura o braço, na volta, um pedido de prioridade 20 ou mais à espera dele o ocupa para o toque seguinte: é esse pedido que fica com o braço quando ele for solto. A percepção já procura alvos para a outra mão.

A avaliação já conta com isso. `UHMReachComponent::GetLimits` tira da conta o tronco ou a pelve que um `Exclusive` segura. A percepção, a escolha da posição e o alcance usam esses mesmos limites. Quando eles mudam, a percepção reavalia os pontos por perto, e um alcance em andamento refaz a postura. Um alvo que precisa da parte que falta pede uma aproximação ou é recusado, com o motivo do alcance que sobrou.

A conta é cautelosa. Um `Exclusive` de prioridade menor que 20 no braço que serviria, em `Spine`, em `Chest` ou na cabeça também a deixa sem o tronco enquanto está valendo, embora o alcance vá tomar o lugar dele. **Para segurar algo na mão livre, use `Override`, e não `Exclusive`.**

### Outro sistema chega no meio

| Pedido novo | Prioridade | O que acontece |
|---|---|---|
| `Override` no braço em uso, na mão dele ou em região que o contém | até 20 | Espera (`Queued`). O alcance termina e o pedido assume |
| O mesmo | acima de 20 | A interação termina com `Cancelled` e `Interrupted`, e solta tudo |
| `Override` na cabeça | acima de 20 | O olhar cede. A mão continua |
| `Override` no outro braço | qualquer | Convive |
| `Exclusive` em `Pelvis` ou no outro braço | qualquer | A pelve ou o tronco deixa de ajudar, e a postura é refeita com o que sobrou. Se assim não alcança, a mão para antes do alvo |

A Interaction observa só o braço (`UHMReachComponent::IsInterrupted`). Perder o olhar, o tronco ou a pelve não a encerra na hora.

O alcance compara os limites do tronco e da pelve a cada quadro e refaz a postura quando eles mudam, mesmo com o alvo parado. Se a parte recusada no começo foi solta, ele a pede de novo (`RequestTrunk`), e a postura volta a contar com ela. Se o que sobrou basta, a mão segue. Se não basta, ela fica na solução anterior, que contava com a parte perdida, e para antes do alvo. A interação termina então com `TimedOut` ou, se já tocava e perde o contato, com `TargetMoved`.

A interrupção pelo árbitro vale também para um pedido `Locked`. A política de `FHMInteractionOptions::Interrupt` protege do jogador e de pedidos de interação de prioridade igual ou menor, não de outros sistemas do corpo. Quem precisa dessa proteção deve aumentar `BodyPriority`. As outras causas que encerram um pedido `Locked` estão em [05_ApproachAndStancePlanning.md](05_ApproachAndStancePlanning.md).

`FHMInteractionOptions::Priority` e `BodyPriority` são escalas diferentes. A primeira compara interações entre si, no `HM Interaction`. A segunda compara o alcance com os outros usuários do corpo, no árbitro.

## Escolher uma prioridade

| Para um sistema que | Use | Exemplo |
|---|---|---|
| Deve ceder ao alcance e voltar depois | `Override`, menos de 20 | A lanterna de demonstração, com 10 |
| Ocupa a mão de verdade | `Override`, 20 ou mais, antes do alcance | Escudo, ferramenta em uso |
| Precisa interromper um alcance | `Override`, mais de 20 | Reação a um golpe |
| Só acrescenta movimento | `Additive`, qualquer uma | Tremor, recuo |

```cpp
#include "BodyControl/HMBodyControlComponent.h"

// BodyControl é o UHMBodyControlComponent do personagem; ShieldHandle, um FHMBodyControlHandle da classe.
void AMyCharacter::RaiseShield()
{
	FHMBodyControlRequest Request;
	Request.Region = EHMBodyRegion::LeftArm;
	Request.Mode = EHMBodyControlMode::Override;
	Request.Priority = 30;
	Request.Requester = this;
	Request.Label = TEXT("Escudo");
	Request.Target.bUseEffector = true;
	Request.Target.EffectorLocation = FVector(40.0, -20.0, 120.0);   // cm a partir dos pés: frente, direita, cima
	BodyControl->RequestControl(Request, ShieldHandle);
}

void AMyCharacter::LowerShield()
{
	BodyControl->ReleaseControl(ShieldHandle);
}
```

Com o escudo erguido, os alcances usam a mão direita. Se o alvo só aceita a esquerda, o pedido é recusado com `HandBusy`. Se um alcance com a esquerda estava em andamento, ele é interrompido.

Em Blueprint, `RequestControl`, `ReleaseControl`, `SetControlPriority`, `SetControlTarget`, `GetControlStatus` e `GetRegionWeight` são nós de `HM Body Control`. O evento `OnControlEnded` avisa quando a região foi devolvida por inteiro.

Para ver a disputa no laboratório, erga a lanterna com **B** e toque um alvo com **F**. Se o alcance usa a mão direita, a lanterna cede e volta. O que é aceito ou cedido vai ao log em `Verbose`, na categoria `LogHumanMotion`; uma recusa aparece sem ligar nada.

## Convivência com a locomoção

| Movimento da fase 2 | Durante o alcance |
|---|---|
| Postura e inclinação | Continuam. São aplicadas antes, e a mão é resolvida por cima |
| Respiração e balanço de repouso | Continuam no tronco. A mão no alvo não balança com eles |
| Estabilização da cabeça | Continua. O olhar é aplicado depois e a substitui pelo peso |
| Transferência de peso | A da fase 2 vem com a passada. A do alcance está no deslocamento da pelve. Somam-se |
| Pés em degraus | Continuam. As pernas são resolvidas depois da pelve do alcance, com os pés segurados por `bPlantFeet` |
| Braço livre | Segue a animação. Desfaz 75% da inclinação do tronco, para continuar pendurado |
| Variações de repouso | Suspensas do pedido à devolução do corpo (`SetIdleBreaksHeld`). A que já toca é interrompida em `BreakInterruptTime`: 0,18 s no *Realistic* e 0,12 s no *Responsive* |
| Partida, parada e giro | O alcance só começa com o corpo assentado. No recolhimento, a mão volta para o lugar que a animação lhe dá naquele quadro, mesmo andando |

A mão não balança com a respiração porque é a última a ser resolvida. O ombro sobe e desce, o cotovelo absorve, e a palma fica no ponto. A cinemática inversa parte da pose que já inclui tudo o que veio antes.

O perfil *Original* desliga os efeitos da fase 2, e não os pedidos de região. O alcance não depende do perfil de locomoção. Os testes o conferem no *Realistic* e no *Responsive*; no *Original*, não esperam nada.

Agachado, `MoveTo` recusa a aproximação. O alcance no lugar não tem essa restrição no código, e não foi medido: nenhum teste o pede com o personagem agachado.

## Ordem de avaliação na pose

```mermaid
flowchart TD
    ABP["Animation Blueprint<br/>Motion Matching, trava dos pés"] --> G["1 · Pés parados<br/>o lugar de cada pé, com bPlantFeet"]
    G --> T["2 · Tronco da fase 2<br/>postura, inclinação, contrarrotação, peso, repouso, respiração"]
    T --> H["3 · Estabilização da cabeça"]
    H --> S["4 · Cópia das articulações<br/>o corpo sem os deslocamentos pedidos"]
    S --> P["5 · Pelve e tronco pedidos<br/>somados entre todos os pedidos"]
    P --> PR["6 · Giros de osso pedidos para a pelve"]
    PR --> L["7 · Pernas<br/>os pés voltam ao lugar"]
    L --> C["8 · Demais pedidos, do centro para as pontas<br/>coluna, cabeça, braços, mãos"]
    C --> F["Pose final"]
    S -.->|quadro seguinte| M["HM Reach<br/>mede o corpo"]
    F -.->|mesmo quadro| E["HM Reach<br/>mede o contato, que a Interaction lê no seguinte"]
```

| Decisão | Por quê |
|---|---|
| Fixar os pés no passo 1 | O pé preso é o da animação, antes de qualquer correção do nó. As articulações copiadas no passo 4 já trazem os pés presos |
| Copiar as articulações no passo 4 | Medido depois dos pedidos, o corpo já estaria inclinado, e o plano somaria a própria inclinação a cada quadro |
| Pelve antes das pernas | Os pés precisam ser devolvidos ao lugar depois de a pelve se mover |
| Tronco antes da cabeça | Os limites do olhar contam a partir do tórax, onde quer que ele esteja |
| Cabeça, braços, mãos | Cabeça e braços têm a mesma profundidade na hierarquia, e o desempate é a ordem de `EHMBodyRegion`. Não muda o resultado: o braço depende do tórax, e não do rosto. Quando ele é resolvido, tudo o que move o ombro já aconteceu |

No passo 5, `TrunkTurn` e `PelvisOffset` de todos os pedidos se somam, cada um pelo seu peso. O modo do pedido decide quem entra na lista, não como a pose muda: um `Override` vencedor no tronco também soma.

No passo 8, na mesma região, os pedidos `Override` vêm antes dos `Additive`, e depois vale a ordem de chegada. A ordem não segue a prioridade para não mudar no meio de uma transição, o que faria a pose saltar.

O avaliador usa a mesma repartição do tronco que o nó, `HumanMotion::BodyMechanics::GetTrunkShare`. O ombro que a conta prevê é o ombro que a pose terá, desde que o alcance tenha o tronco e a pelve com que a solução em vigor conta.

## Do árbitro à thread de animação

1. `UHMReachComponent` atualiza os alvos com `SetControlTarget`.
2. `UHMBodyControlComponent` avança as transições e resolve a disputa.
3. `UHMLocomotionComponent` copia os vencedores com peso para os dados do quadro, convertidos para o referencial da malha.
4. O CharacterMovement anda. A cópia é refeita, porque o mesmo ponto do mundo agora está em outro lugar visto da malha.
5. O nó lê a cópia e calcula a pose em outra thread. A cópia só tem valores: nenhum objeto do jogo é lido ali.

Os quatro primeiros passos são no mesmo quadro, na ordem descrita em [01_SpatialAwarenessArchitecture.md](01_SpatialAwarenessArchitecture.md).

O alvo da mão está no mundo durante a ida e o contato. No recolhimento, passa ao referencial do personagem, e a mão volta junto com ele.

## Desligar

| Ação | Efeito sobre o alcance |
|---|---|
| `hm.Locomotion.Feature BodyControl 0` | Leva a zero, na pose, o peso de todos os pedidos, numa rampa suavizada de 0,35 s (`ControlFadeTime`). Religado, o peso volta no mesmo tempo. O árbitro e a interação não sabem: o alcance segue, a mão não chega, e o resultado é `TimedOut`, ou `TargetMoved` se já havia contato (HM_119) |
| `CancelAll` no `HM Body Control` | Tira todas as regiões, com a transição mínima de 0,12 s. Uma interação com o braço em uso termina com `Interrupted` |
| Pós-processo sem o nó **HM Body Mechanics** | Sem a medida do corpo, a percepção não escolhe alvo, e um pedido com alvo explícito termina com `InvalidData` depois de 0,40 s |

## Limites

- **Um alvo que precisa do tronco ou da pelve não resiste à perda deles.** A postura é refeita, mas o personagem não dá um passo para compensar. A interação termina sem dizer quem a impediu.
- **O olhar não é garantido.** Só a recusa do braço impede o alcance de começar. O olhar recusado é pedido de novo a cada 0,25 s, e cada recusa escreve uma linha no log.
- **Uma mão por vez.** O alcance guarda um pedido de braço. Dois personagens podem tocar dois pontos do mesmo objeto; um personagem não usa as duas mãos.
- **Sem dedos.** O alcance não os move. Fechá-los exige `BoneRotations` num pedido `Additive` de outro sistema.
- **Os ossos `ik_hand` e `ik_foot` não são atualizados.** Um nó posterior que os leia verá a pose anterior.

## Medidas

| Medida | Valor |
|---|---|
| Oscilação da palma em contato, com respiração e balanço ligados | Menos de 0,01 cm em relação ao alvo depois de a mão se acomodar, por 1,3 s. É a permanência mais longa da bateria, de 1,5 s (HM_108). Nesse trecho, o ombro andou 1,3 cm no *Realistic* e 1,1 cm no *Responsive*. Antes, nos 0,2 s de acomodação, o erro desce de 0,7 cm no *Realistic* e 0,6 cm no *Responsive* até os 0,3 cm da folga. Com os efeitos desligados, não medido |
| Lanterna cedendo e voltando | Não medido: nenhum teste ergue a lanterna durante um alcance |
| Braço tomado no meio do contato (HM_108) | O evento sai 1 quadro (0,02 s) depois do pedido, e as regiões são soltas em mais 0,23 s. Maior salto da mão: 0,8 cm no *Realistic* e 0,9 cm no *Responsive* |
| Alcance com `Exclusive` no outro braço | Não medido: nenhum teste de movimento usa `Exclusive`. O árbitro tem testes de unidade |
