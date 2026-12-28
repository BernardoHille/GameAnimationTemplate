# Contato e alinhamento

Contato, aqui, é uma medida: a distância entre um ponto da mão e um ponto do alvo, lida na pose final do personagem. Não é o que a conta previa, nem uma colisão física.

A medida é do `UHMReachComponent`. O `UHMInteractionComponent` a usa para decidir se o toque aconteceu, quanto dura e quando foi perdido.

## Referencial de contato da mão

O osso da mão fica no punho, e os eixos dele mudam de um esqueleto para outro. O contato usa um referencial próprio, tirado da pose de referência do esqueleto.

| Eixo | Direção | De onde sai |
|---|---|---|
| X | Para onde os dedos apontam | Do osso da mão ao primeiro osso do dedo médio |
| Y | Para o lado | Completa os outros dois |
| Z | Para fora da palma | Perpendicular aos dedos e à linha do indicador ao mínimo |

Os nomes dos ossos e os deslocamentos estão em `FHMHandContactSetup`, nas propriedades `LeftHand` e `RightHand` do componente.

| Propriedade | Mão direita |
|---|---|
| `HandBone` | `hand_r` |
| `MiddleFingerBone` | `middle_01_r` |
| `IndexFingerBone` | `index_01_r` |
| `LittleFingerBone` | `pinky_01_r` |
| `PalmOffset` | (7,5; 0; 2,3) cm |
| `FingertipOffset` | (17; 0; 0,8) cm |

A esquerda usa os mesmos nomes com `_l`. Os deslocamentos vão do osso à pele e acompanham a escala da malha.

O ponto escolhe entre a palma (`Palm`) e a ponta dos dedos (`Fingertips`), em `FHMInteractionPoint::Contact`. A ponta dos dedos não é a posição real dos dedos na pose: é um ponto fixo à frente da mão, com os dedos estendidos.

Se falta algum desses ossos, a mão não é usada e o log traz um aviso.

## Alinhamento com a superfície

O ponto do alvo tem um transform. O eixo Z é a normal da superfície, para fora, e o X, a direção dos dedos.

| `bUseNormal` | `bUseFingers` | O que é pedido à mão |
|---|---|---|
| Verdadeiro | Falso | Palma contra a superfície. Os dedos ficam na direção mais fácil para o punho. É o padrão |
| Verdadeiro | Verdadeiro | Palma contra a superfície e dedos na direção pedida |
| Falso | Falso | Nenhuma orientação. A mão segue o antebraço, em meia pronação |
| Falso | Verdadeiro | Só a direção dos dedos |

Com a ponta dos dedos e `bUseNormal`, a mão não fica paralela à superfície: inclina-se de 15 a 70° em direção a ela.

O punho tem limites em `FHMReachLimits`: 65° para o lado da palma (`MaxWristFlexion`), 70° para o do dorso (`MaxWristExtension`) e 28° para os lados (`MaxWristDeviation`). Se a orientação pedida passa deles, a mão chega ao mais próximo possível. Até 10° de diferença o alvo ainda conta como alcançável. Acima de 10°, o motivo é `WristLimit`, ou `WrongSide`, se a superfície está de costas para o personagem.

### Folga da pele

A mão para um pouco antes da superfície, a `Contact.SurfaceMargin` (0,3 cm) dela, na direção da normal. Sem isso, a malha da mão e a do objeto ocupariam o mesmo plano e uma apareceria através da outra. Sem normal, não há folga.

O alvo do punho é calculado a partir da orientação que a mão tem naquele quadro, já suavizada. Enquanto a mão ainda gira, a palma já está sobre o ponto.

## Como o erro é medido

```mermaid
sequenceDiagram
    participant I as HM Interaction
    participant R as HM Reach
    participant A as Animação
    I->>R: alvo do quadro
    R->>A: pedido da pose
    A->>A: avalia todos os ossos
    A->>R: pose final pronta
    R->>R: compara a mão com o alvo
    Note over I,R: quadro seguinte
    I->>R: lê FHMReachStatus
```

A leitura acontece quando a malha avisa que os transforms do quadro estão prontos, depois de toda a animação e do pós-processamento. Uma articulação no limite, uma perna que fez a pelve ceder ou outro sistema que mexeu no braço aparecem no erro.

| Campo de `FHMReachStatus` | O que é |
|---|---|
| `ContactPoint` | Onde está a palma, ou a ponta dos dedos, no mundo |
| `LocationError` | Distância dele ao ponto do alvo, em cm |
| `AngleError` | Ângulo entre a palma e a superfície, em graus. Zero se o ponto não usa normal. Com a ponta dos dedos, inclui a inclinação de 15 a 70° |
| `bTouching` | A mão está em contato |

O erro é medido até o ponto do alvo, sem descontar a folga. Com normal, o menor valor esperado é a própria `SurfaceMargin`: 0,3 cm, e não zero.

A mão é comparada com o alvo lido no começo do mesmo quadro. A interação usa o resultado no quadro seguinte.

## Quando há contato

`bTouching` é verdadeiro quando as três condições valem:

1. a mão não está recolhendo;
2. a mão percorreu ao menos 99,5% do caminho;
3. `LocationError` está dentro da tolerância.

Um alvo que foge a mais de `Contact.MaxTargetSpeed` não conta como tocado, mesmo que passe perto da mão.

A tolerância é `FHMInteractionPoint::Tolerance`, se for maior que zero, ou `Contact.Tolerance` do perfil (2 cm).

Enquanto o caminho não termina, o primeiro toque exige metade dela: 1 cm, com o valor do perfil. A tolerância inteira vale com o caminho terminado ou com a mão já em contato. Sem essa diferença, o toque sairia com a mão ainda descendo.

`AngleError` **não** é critério. Ele é medido e registrado, mas uma palma torta no lugar certo conta como contato. Quem limita o ângulo é o avaliador, antes de a mão sair.

A etapa sai de `bTouching`:

| Etapa | `bTouching` | Quando |
|---|---|---|
| `Reaching` | Falso | A mão a caminho |
| `PreContact` | Falso | Dentro da distância de pré-contato, no fim do caminho sem contato, ou depois de perder o alvo |
| `Contact` | Verdadeiro | Do toque até 0,10 s depois do fim do caminho |
| `Holding` | Verdadeiro | Depois disso |

Os 0,10 s contam do fim do caminho, com ou sem contato. Uma mão que perde o alvo e volta a ele mais tarde passa direto a `Holding`.

No primeiro quadro em que a interação lê o contato, dispara `OnTouched`, no alvo, e em seguida `OnContact`, no componente de interação. O registro que `OnContact` entrega traz `State` em `Contact`. Se quem ouve `OnTouched` encerra a interação ali mesmo, `OnContact` não sai.

## Permanência

O tempo em contato vem da primeira destas fontes que estiver definida:

| Ordem | Fonte | Valor |
|---|---|---|
| 1 | `FHMInteractionOptions::bHoldUntilReleased` | Até `Release` |
| 2 | `FHMInteractionOptions::HoldTime` | Zero ou mais |
| 3 | `FHMInteractionPoint::HoldTime` | Zero ou mais. Zero é um toque só |
| 4 | `Timing.HoldTime` do perfil | 0,6 s no *Realistic* e 0,35 s no *Responsive* |

O tempo só conta nos quadros em contato, a partir do primeiro. `Release` termina a permanência como concluída. `Cancel` a termina como cancelada, mas não tem efeito sobre um pedido `Locked` nem sobre um ponto com `bCancellable` falso. `Interrupt` a termina em qualquer caso, com a volta urgente: é para quem teleporta, troca ou assume o personagem.

Num pedido `Locked`, a entrada de movimento do jogador fica retida até o fim do toque. Ele não sai andando com a mão no objeto.

Durante a permanência a mão continua a seguir o alvo, com a postura refeita quando ele se move.

Um botão que fica pressionado enquanto a mão está nele, em C++:

```cpp
#include "Interaction/HMInteractionComponent.h"

void HoldSelected(UHMInteractionComponent& Interaction, const FHMInteractionPointRef& Point)
{
	FHMInteractionOptions Options = Interaction.Defaults;
	Options.bHoldUntilReleased = true;
	Interaction.InteractWith(Point, Options);
}
```

Em Blueprint, o caminho é o mesmo: `InteractWith` com `Hold Until Released` ligado e, para soltar, `Release`. No alvo, `OnTouched` e `OnTouchEnded` avisam o começo e o fim do toque, com o ponto, o personagem e a mão.

## Perda de contato

O contato pode falhar por um instante, porque o alvo acelerou ou o corpo ainda assenta. O sistema espera antes de concluir algo.

```mermaid
stateDiagram-v2
    [*] --> Tocando
    Tocando --> Fora: erro acima da tolerância
    Fora --> Tocando: voltou antes de LostContactTime
    Fora --> Perdido: passou LostContactTime
    Perdido --> Tocando: voltou a tempo
    Perdido --> [*]: TargetMoved
```

| Tempo seguido fora da tolerância | O que acontece |
|---|---|
| Até `Contact.LostContactTime` (0,25 s) | Nada. O tempo de permanência só para de contar |
| Mais que isso | `OnContactLost` e `OnTouchEnded`. `NumContactLosses` aumenta. A mão continua tentando |
| Mais de 0,6 s (duas vezes `LostContactTime` mais 0,1 s) | A interação falha com `TargetMoved` e a mão recolhe |

Se a mão volta ao alvo depois da perda, `OnContact` e `OnTouched` disparam de novo, e a permanência continua de onde estava. Quem conta toques pelo evento precisa considerar isso.

Há outras saídas durante o contato:

| Causa | Motivo |
|---|---|
| O alvo passou de `Contact.MaxTargetSpeed` (75 cm/s) por mais de `LostContactTime`. Enquanto isso a mão para, e o contato já não conta | `TargetMoved` |
| O alvo saiu do lugar da partida e está fora de alcance por mais de `LostContactTime` | `TargetMoved` |
| O alvo foi desligado ou destruído | `TargetDisabled`, `TargetDestroyed` |
| O ponto foi removido do alvo | `InvalidData` |
| O personagem perdeu a etiqueta de `RequiredTag`, ou o ponto passou a outro personagem | `MissingRequirement`, `TargetReserved` |
| Algo surgiu no lugar do braço ou do antebraço, em duas conferências seguidas. Ver [12_ObstacleAwareness.md](12_ObstacleAwareness.md) | `ArmObstructed` |
| O jogador andou ou cancelou. Não vale para um pedido `Locked` | `PlayerMoved`, `PlayerCancelled` |
| O jogador pulou ou o piso sumiu. O pulo solta a mão no quadro em que é pedido | `Falling` |
| Outro sistema tomou o braço, outro pedido o substituiu, ou alguém chamou `Interrupt` | `Interrupted` |

Se a mão chega ao fim do caminho e nunca entra na tolerância, a interação termina com `TimedOut` 1 s depois do tempo previsto.

## O que fica registrado

`GetRecord` devolve um `FHMInteractionRecord` com o resultado do último pedido.

| Campo | Conteúdo |
|---|---|
| `bTouched` | Houve contato |
| `TimeToContact` | Do pedido ao primeiro contato, em s, com a aproximação |
| `MeanError`, `MaxError` | Erro de posição durante a permanência, em cm |
| `MeanAngle`, `MaxAngle` | Erro de ângulo durante a permanência, em graus |
| `NumContactLosses` | Quantas vezes o contato foi perdido |

As médias começam no segundo quadro de contato. O primeiro ainda é da chegada. Quadros fora da tolerância não entram nelas: a perda aparece em `NumContactLosses`, não em `MaxError`.

Um toque com tempo zero termina no primeiro quadro. Nesse caso os quatro erros ficam em zero, porque não houve permanência a medir.

## O que foi medido

Bateria final, versão 07acacd: relógio sintético de 60 quadros por segundo, locomoção *Realistic* e três execuções de cada teste, salvo indicação. Os erros são os que o executor dos testes calcula quadro a quadro, do segundo quadro de contato em diante.

| Medida | Valor |
|---|---|
| Erro de posição, alvo parado | 0,31 cm na média dos toques e 0,57 cm no máximo, em 357 toques concluídos. O maior de todos, 1,20 cm, é de HM_119 (`Control_Holding`), em que o teste desliga o controle corporal com a mão no alvo |
| Erro de ângulo, alvo parado | 0,03° na média dos toques e 4,4° no máximo, em 351 toques concluídos com normal. Só `B_90`, de HM_088, passou de 0,1° |
| Erro de posição por velocidade do alvo | Média de 0,31 cm nas quatro velocidades. Máximo de 0,45 cm a 5 cm/s, 0,48 a 15, 0,49 a 30 e 0,49 a 60 (3 toques em cada). O alvo inverte o sentido: a velocidade média em contato foi 4, 15, 19 e 51 cm/s |
| Repetição | Entre 0,33 e 0,36 cm nos vinte toques: 0,03 cm de variação, com a mesma faixa nas três execuções |
| Perdas de contato com alvo parado | Nenhuma em 393 toques. As 3 registradas são de `Control_Holding`, uma por execução |

Os testes não confiam só nesse registro. Eles medem o contato quadro a quadro, com duas regras a mais:

- Com o alvo parado, o punho tem de estar a uma palma dele, medida nos ossos da pose final. Com a ponta dos dedos, vale o comprimento até ela. A diferença aceita é de 2 cm.
- A mão que sai do alvo depois de tocar conta como erro de contato, pela distância a que ficou dele. Só escapa a perda que o próprio teste provoca.

Os limites são próprios dos testes, e não os do perfil:

| Critério | Alvo parado | Alvo em movimento |
|---|---|---|
| Erro de posição | 2 cm | 3 cm |
| Meta de precisão. Passar dela é ressalva de qualidade, não reprovação | 1 cm | 2 cm |
| Erro de ângulo | 10° | 10° |

Nos testes de toque, outras duas medidas acompanham o braço da preparação até o corpo ser devolvido. Passar do limite é ressalva de qualidade:

| Critério | Limite |
|---|---|
| Quanto do braço fica dentro da geometria, do ombro às pontas dos dedos | 2 cm |
| Dobra do punho, entre o antebraço e os dedos | 75° |

Com a locomoção *Realistic*, os testes com esses critérios ficaram em até 1,9 cm e 72°. Com a *Responsive*, em uma execução, só HM_117 passou dos 2 cm e recebeu `QualityConcern`. O valor está em [06_FullBodyReaching.md](06_FullBodyReaching.md).

No laboratório, a vista "essencial" da tecla **,** desenha o ponto com a normal, a palma medida e o erro em cm e graus. A palma fica verde em contato e amarela fora dele.

## Limites

- **Os dedos não se fecham.** A mão encosta aberta, como a animação a deixa. Não há pegada, e um puxador é tocado, não segurado.
- **O contato não move nada.** Nenhuma força é aplicada ao objeto. Quem reage ao toque é o próprio objeto, por `OnTouched`.
- **A mão é um ponto.** O erro não diz se um dedo atravessa uma quina. A conferência de obstáculos usa uma esfera em volta da mão, não a malha. Os dedos esticados só pesam na escolha do caminho.
- **A superfície é a que o ponto declara.** Se o transform do ponto está errado, a mão encosta no lugar errado com erro pequeno. O sistema não procura a superfície real.
- **Só um personagem por ponto.** O ponto fica reservado da aceitação do pedido até o resultado, e já está livre enquanto o braço volta. Um segundo pedido nesse intervalo recebe `TargetReserved`.
