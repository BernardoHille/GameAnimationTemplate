# Escolha da mão

A mão que toca é a que chega ao alvo com menos custo. O alvo e o jogador podem preferir ou exigir uma delas, e uma mão ocupada fica de fora.

A conta está em `HumanMotion::Reach::SolveHands`. A combinação das regras está em `HumanMotion::Perception::CombineHandRules`.

## Quem opina

| Fonte | Onde se configura | O que faz |
|---|---|---|
| Ponto do objeto | `FHMInteractionPoint::Hand` | Exige ou prefere uma mão |
| Pedido | `FHMInteractionOptions::Hand` | O mesmo, para uma interação |
| Personagem | `DominantHand` e `DominantBias`, no `UHMReachProfile` | Desempata a favor da mão dominante |
| Controle corporal | Pedidos vivos no `UHMBodyControlComponent` | Tira da escolha um braço ocupado |

Os pedidos do jogador usam `UHMInteractionComponent::Defaults`. O padrão do ponto e o do pedido é `Any`.

## Regras

| `EHMHandRule` | Efeito |
|---|---|
| `Any` | Vale a de menor custo |
| `PreferLeft`, `PreferRight` | Vantagem no custo. A outra mão ainda pode ganhar |
| `OnlyLeft`, `OnlyRight` | A outra mão nem é avaliada |

O ponto e o pedido têm cada um a sua regra. As duas viram uma só assim:

| Ponto | Pedido | Resultado |
|---|---|---|
| `Only…` | `Only…` da outra mão | Recusado com `HandNotAllowed` |
| `Only…` | Qualquer outra | Vale a do ponto |
| `Any` ou `Prefer…` | `Any` | Vale a do ponto |
| `Any` ou `Prefer…` | `Prefer…` ou `Only…` | Vale a do pedido |

A exigência do objeto ganha de tudo: um puxador que só serve à mão direita continua assim. Fora disso, quem pede ganha.

## O custo de cada mão

`SolveHands` avalia cada mão permitida e livre, e fica com a de menor custo:

| Parcela | Valor |
|---|---|
| Alvo alcançável do lugar | `Effort`, de 0 a 1 |
| Alvo não alcançável do lugar | 1 + posição da classe na lista + `TurnNeeded` / 180 + `StepNeeded` / 1000 |
| Punho além da linha média, para o lado da outra mão | + 0,35 (`CrossingWeight`) por comprimento de braço |
| Mão dominante | − `DominantBias` |
| Mão preferida pela regra | − 2 × `DominantBias` |

A segunda linha garante que a mão que alcança do lugar ganha da que não alcança, qualquer que seja a preferência. Entre duas que não alcançam, ganha a que exige mover menos o corpo.

Em empate exato, fica a direita.

## Mão dominante

`DominantBias` vale 0,06 na escala do esforço, e a propriedade aceita de 0 a 0,5. É uma vantagem pequena: decide os alvos bem à frente do corpo, onde os dois braços se esforçam quase igual, e perde nos laterais. Em HM_111, vinte toques seguidos no mesmo alvo, em três execuções do *Realistic*, a direita dominante fez 45 dos 60. A esquerda fez os 15 em que o alvo estava mais para o lado dela, de 7,97° em diante. No *Responsive*, em que o corpo parado fica mais virado e o alvo estava de 15° a 17° à esquerda, ela fez os vinte.

Com `DominantHand` em `Right`, um alvo a 30° ou mais à esquerda, alcançado do lugar, ainda é tocado com a esquerda. Depois de um giro o alvo fica à frente, e o lado de onde ele veio já não decide: os três casos com o alvo a mais de 120° à esquerda foram tocados com a direita no *Realistic* e com a esquerda no *Responsive*.

Para um personagem canhoto, mude `DominantHand` no perfil de alcance. `Tools/Unreal/build_interaction.py` reescreve o perfil inteiro: `DominantHand`, `DominantBias`, `BodyPriority` e as seções `Limits`, `Timing`, `Contact`, `Gaze`, `Scoring`, `Approach` e `Clearance`. O que não está em `PROFILES`, no script, volta ao padrão da classe. Um valor mudado só no asset se perde na próxima execução: leve-o para o script, como `dominant_hand`, `dominant_bias` ou `body_priority`.

## Mão ocupada

Um braço conta como ocupado quando outro sistema tem um pedido no `UHMBodyControlComponent` que cumpre todas estas condições:

- a região se sobrepõe ao braço: o próprio braço, a mão dele (`LeftHand` ou `RightHand`), ou uma que o contenha, como `Chest`, `Spine` e `Root`;
- não é `Additive`;
- tem prioridade igual ou maior que `BodyPriority` (20);
- está valendo, ou é `Exclusive`, mesmo que ainda espere a vez;
- não está saindo.

O peso não entra na conta. O braço está ocupado desde o instante do pedido, antes de a transição começar. A mesma conta vale para qualquer sistema: `IsRegionFree`, no `UHMBodyControlComponent`.

Se só uma das mãos está ocupada, a outra é usada. Se a regra só permite a ocupada, a interação é recusada com `HandBusy`.

Um pedido de prioridade menor não ocupa a mão. O alcance passa na frente, e o pedido volta a valer quando o braço é devolvido. É o caso da demonstração da tecla **B**, que ergue o braço direito com prioridade 10.

Para tomar o braço no meio do alcance, outro sistema precisa de prioridade maior que `BodyPriority`; no empate, fica quem pediu antes. A interação termina então como `Cancelled`, com o motivo `Interrupted`, e o corpo é solto com a transição curta de `UrgentCancelTime`. O alcance não continua com a outra mão.

### Ocupar uma mão pelo jogo

Quem segura um objeto reserva o braço com um pedido de prioridade 20 ou maior:

```cpp
#include "BodyControl/HMBodyControlComponent.h"

FHMBodyControlHandle HoldRightArm(UHMBodyControlComponent& BodyControl, UObject& Requester)
{
	FHMBodyControlRequest Request;
	Request.Region = EHMBodyRegion::RightArm;
	Request.Mode = EHMBodyControlMode::Override;
	Request.Priority = 20;
	Request.Requester = &Requester;
	Request.Label = TEXT("Segurando");
	Request.Target.bUseEffector = true;
	Request.Target.EffectorLocation = FVector(35.0, 20.0, 115.0);

	FHMBodyControlHandle Handle;
	BodyControl.RequestControl(Request, Handle);
	return Handle;
}
```

Um pedido só em `LeftHand` ou `RightHand` também ocupa o braço: o alcance não pode levar uma mão que não é dele. Peça o braço quando o ombro e o cotovelo também são seus.

`ReleaseControl` devolve o braço. As duas funções podem ser chamadas em Blueprint. Os modos e as prioridades estão em [../Phase2/08_BodyControlArchitecture.md](../Phase2/08_BodyControlArchitecture.md).

## Quando a escolha acontece

```mermaid
flowchart TD
    A["Percepção avalia os candidatos com a mão do jogador"] --> B["Pedido: regra do ponto + regra do pedido"]
    B -- incompatíveis --> X["Recusado: HandNotAllowed"]
    B --> C["SolveHands avalia as duas mãos"]
    C -- nenhuma livre --> Y["HandBusy"]
    C -- alcança --> D{"Caminho da mão escolhida livre?"}
    D -- sim --> E["Alcance com ela até o fim"]
    D -- não --> F{"A outra alcança e tem caminho livre?"}
    F -- sim --> G["Alcance com a outra até o fim"]
    F -- não --> H["Procura outra posição, se o modo permite"]
    C -- não alcança --> H
    H -- chegou --> C
```

- **A regra é fixada no pedido.** Mudar a mão do jogador durante uma interação só afeta a seguinte.
- **A mão é escolhida de novo a cada chegada.** O planejador de posição usa a mesma preferência (`GetHandCost`), mas quem decide é a avaliação feita com o corpo já parado.
- **Durante o alcance a mão não muda.** Se o alvo sai do alcance dela, a interação termina com `TargetMoved`, ainda que a outra o alcançasse.
- **Um obstáculo pode trocar a mão.** A que ficou em segundo lugar entra se o caminho da primeira está fechado. Com regra `Only…` não há segunda.

O registro do pedido guarda a mão usada em `FHMInteractionRecord::Hand`. O objeto a recebe em `OnTouched`, do `UHMInteractionTargetComponent`.

## Troca de mão pelo jogador

No laboratório, a tecla **.** (ponto) alterna entre *automática*, *só a esquerda* e *só a direita*. O painel mostra a regra ao lado do modo de aproximação. As regras `Prefer…` não estão na tecla; peça-as por código ou Blueprint:

| Função ou propriedade | Uso |
|---|---|
| `SetHand(EHMHandRule)` | Muda a mão dos próximos pedidos do jogador |
| `Defaults` | A mesma regra, com as outras opções do pedido |
| `InteractWith(Target, Options)` | Um pedido com a própria regra, sem mudar a do jogador |
| `GetRecord()` | Mão usada, classe inicial, resultado e motivo |

```cpp
#include "Interaction/HMInteractionComponent.h"

bool TouchWithLeftHand(UHMInteractionComponent& Interaction, const FHMInteractionPointRef& Target)
{
	FHMInteractionOptions Options = Interaction.Defaults;
	Options.Hand = EHMHandRule::OnlyLeft;
	return Interaction.InteractWith(Target, Options);
}
```

`InteractWith` devolve falso quando recusa na hora. O motivo fica em `GetRecord().Reason`, exceto quando o pedido nem começou: sem alvo, com o mesmo alvo da interação em andamento, ou sem prioridade para substituir a atual ou a que espera. Ganha a prioridade maior. No empate, o pedido novo só substitui um que é `Anytime`.

Verdadeiro também pode ser só um pedido em espera. Se o braço ainda volta do alcance anterior, ele aguarda até 2 s, com `HasPending` verdadeiro. Se o braço não volta a tempo, sai `OnInteractionFailed`, com `Refused` e `HandBusy` no registro do evento. `GetRecord` continua com o da interação anterior. Se outro pedido toma o lugar dele, ou se alguém o cancela, sai `OnInteractionCancelled`. As regras da espera estão em [13_StateMachineAndCancellation.md](13_StateMachineAndCancellation.md).

## Conferir

| Onde | O que cobre |
|---|---|
| `HumanMotion.Core.Reach.HandChoice` | Lado do alvo, dominante, preferência, exigência e mão ocupada |
| `HumanMotion.Core.Perception.HandRules` | Combinação das duas regras |
| `HumanMotion.Core.BodyControl.RegionFree` | Quando uma região conta como ocupada |
| HM_090 e HM_091 | Mão do lado do alvo, a 45° |
| HM_092 e HM_093 | Mão do lado do alvo, a 30°, com o corpo partindo virado |
| HM_098 | Barra no caminho do braço direito: desvia ou troca de mão |
| HM_108 | Outro sistema toma o braço durante o contato |
| HM_112 | Mão pedida, por exigência e por preferência, e um alvo à direita pedido com a esquerda |

Casos com a mão esperada: no *Realistic*, 27 de 27, que são nove casos em três execuções. No *Responsive*, 8 de 9, em uma execução. HM_090 a HM_093 conferem um caso cada, e HM_112, cinco.

O que falhou foi `Prefer_Right`, em HM_112, tocado com a esquerda. No *Responsive*, o corpo estava 11,6° mais virado, com o alvo a 18,5° para a esquerda, e a preferência pela direita perdeu para o custo. Pela regra isso é permitido, mas o teste exige a mão pedida: HM_112 está reprovado nesse perfil.

No laboratório, a estação C põe alvos em volta do corpo, a cada 45°. Na estação E, a barra atrapalha só o braço direito.

## Limites

- **Uma mão por interação e uma interação por vez.** Não há toque com as duas mãos, nem uma mão que segura enquanto a outra alcança por este sistema.
- **O que a mão carrega não é conhecido.** Uma lanterna presa à mão por código que não pede o braço ao controle corporal não a ocupa.
- **A mão dominante é do perfil, não do personagem.** Dois personagens com o mesmo `UHMReachProfile` têm a mesma.
- **Uma mão sem ossos configurados não é usada.** `LeftHand` e `RightHand`, no `UHMReachComponent`, precisam dos nomes dos ossos do esqueleto.
