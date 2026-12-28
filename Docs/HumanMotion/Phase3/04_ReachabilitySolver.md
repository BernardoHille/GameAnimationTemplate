# Avaliador de alcance

O avaliador recebe as medidas do corpo e um ponto, e responde como o corpo inteiro se dispõe para a mão chegar lá. Se não dá para chegar sem tirar os pés do lugar, ele diz por quê e quanto falta virar ou andar.

O código está em `HMReachSolver.h` e `HMReachSolver.cpp`, no espaço de nomes `HumanMotion::Reach`. São só contas: ele não consulta o mundo, não conhece componentes e não guarda estado. Por isso a mesma função serve à percepção, ao planejador de posição, ao alcance em andamento e aos testes.

## O que entra

| Dado | Tipo | De onde vem |
|---|---|---|
| Corpo | `FHMBodyGeometry` | `UHMReachComponent` mede as articulações na pose, depois que a locomoção ajusta o tronco e antes dos pedidos de controle corporal e do ajuste das pernas |
| Alvo | `FHMReachGoal` | Posição, normal da superfície, direção dos dedos e tipo de contato (`Palm` ou `Fingertips`) |
| Mão | `EHMHand` | Quem chama. `SolveHands` testa as duas; ver [07_HandSelection.md](07_HandSelection.md) |
| Limites | `FHMReachLimits` | Seção `Limits` do `UHMReachProfile` em vigor |
| Opções | `FQuery` | `StepDistance`, a solução anterior e se vale procurar um reposicionamento |

O corpo e o alvo ficam no referencial do corpo: origem no piso, entre os pés; X para a frente, Y para a direita, Z para cima; em centímetros. `HumanMotion::Reach::Transform` leva um corpo ou um alvo de um referencial a outro.

Uma normal zero significa que serve qualquer orientação da mão. Dedos zero significa que eles apontam para onde for natural ao antebraço.

O personagem é medido parado e durante um alcance. Andando, vale a última medida feita parado, porque o alcance só começa depois da parada.

## O que sai

`FHMBodyReachSolution` traz a decisão e a postura:

| Campo | Significado |
|---|---|
| `Class`, `Reason` | Classe do alcance e, se não der para tocar do lugar, o motivo |
| `Hand` | Mão avaliada |
| `TrunkTurn` | Giro total do tronco, em graus: X = inclinação para a direita, Y = para a frente, Z = giro para a direita |
| `PelvisOffset` | Deslocamento da pelve com os pés no lugar, em cm |
| `Shoulder`, `Elbow`, `Wrist` | Articulações previstas com a mão no alvo |
| `ElbowDirection` | Para onde o cotovelo aponta, a partir da linha ombro-punho |
| `HandRotation`, `WristError` | Orientação da mão, já dentro dos limites do punho, e o que faltou da pedida |
| `Extension` | Distância do ombro ao punho, em fração do braço reto |
| `Effort` | 0 = braço relaxado, 1 = o máximo que os limites permitem |
| `CenterOfMass`, `BalanceMargin` | Ver [08_WeightShiftAndBalance.md](08_WeightShiftAndBalance.md) |
| `TurnNeeded`, `StepNeeded` | Giro (positivo = direita) e distância que poriam o alvo ao alcance |

`StepNeeded` não tem sinal. Perto demais do alvo, o passo é para trás, e o campo não diz isso.

## Classes

| Classe | Texto no HUD | Condição |
|---|---|---|
| `DirectReach` | só o braço | Giro do tronco até 6° (`DirectTrunk`) e pelve até 1,5 cm (`DirectPelvis`) |
| `UpperBodyReach` | braço e tronco | Pelve até 4 cm (`UpperBodyPelvis`) |
| `FullBodyReach` | corpo inteiro | Qualquer outra postura possível com os pés no lugar |
| `RequiresTurn` | precisa virar o corpo | Um giro no lugar resolve |
| `RequiresStep` | precisa de um passo | Falta até `FQuery::StepDistance`. Pode exigir giro também |
| `RequiresApproach` | precisa se aproximar | Falta mais que isso |
| `Blocked` | obstruído | Nunca sai do avaliador. `UHMInteractionComponent` a grava em `FHMInteractionRecord::FirstClass` quando o alvo é alcançável de onde o personagem estava no pedido, mas nenhuma mão que o alcança conseguiu começar |
| `OutOfReach` | fora de alcance | Nem virar nem andar resolve |
| `InvalidTarget` | alvo inválido | Corpo, braço, alvo ou limites ausentes ou não numéricos |

`IsReachable()` cobre as três primeiras. `IsReachableAfterMoving()` cobre de `RequiresTurn` a `RequiresApproach`.

A classe só rotula o resultado. A postura vem de uma busca contínua, a mesma para as três primeiras, então atravessar a fronteira entre duas delas não produz salto.

## Motivos

O avaliador emite estes motivos:

| Motivo | Quando |
|---|---|
| `None` | O alvo é alcançável do lugar |
| `InvalidData` | Dado ausente ou não numérico |
| `TooClose` | O alvo está dentro do corpo, colado ao ombro, ou a postura faria o braço atravessar o próprio corpo |
| `BehindBody` | É preciso virar o corpo, com ou sem passo. Com `bFindReposition` falso, só quando o alvo está atrás do corpo |
| `WrongSide` | O punho não fecha, e a superfície dá as costas para o ombro |
| `WristLimit` | O punho não fecha por outra razão |
| `Unbalanced` | Só o equilíbrio impede, e um passo resolve |
| `TooFar` | Andar na direção do alvo resolve, sem virar. Com `bFindReposition` falso, é também o motivo do que não é `TooClose`, `BehindBody` nem punho |
| `TooHigh`, `TooLow` | Nenhum reposicionamento resolve, e a causa não é o punho. Acima da altura do ombro é o primeiro; abaixo, o segundo |
| `HandBusy`, `HandNotAllowed` | Só de `SolveHands`: não sobrou mão para avaliar |

Os outros valores de `EHMReachReason` vêm de quem usa o avaliador. `BodyObstructed`, `ArmObstructed` e `PathObstructed` saem da conferência do caminho no mundo. `Occluded` e `OutOfView` saem só da percepção. `NoStance` sai da procura de posição. Os demais, sobre o alvo, o jogador e o andamento, saem de `UHMInteractionComponent`; `TargetDisabled`, `MissingRequirement` e `TargetReserved` saem também da percepção.

Um ponto também pode ter os próprios limites (`MinDistance`, `MaxDistance` e `MaxAngle`). `HumanMotion::Perception::ApplyPointLimits` os aplica depois do avaliador. Uma solução alcançável, `RequiresTurn` ou `RequiresStep` pode virar `RequiresStep` ou `RequiresApproach`, com o motivo `TooClose`, `TooFar` ou `WrongSide`.

## Fluxo

```mermaid
flowchart TD
    A["Corpo, alvo, mão, limites"] --> B{"Dados válidos?"}
    B -- não --> I["InvalidTarget"]
    B -- sim --> C{"Dentro do corpo, colado ao ombro ou atrás?"}
    C -- não --> D["Busca da postura de menor esforço"]
    D --> E["Aplica os limites e confere"]
    E --> F{"Postura possível?"}
    F -- sim --> G["DirectReach, UpperBodyReach ou FullBodyReach"]
    F -- não --> H{"bFindReposition?"}
    C -- sim --> H
    H -- não --> O["OutOfReach e o motivo local"]
    H -- sim --> R["Procura o menor giro ou passo"]
    R -- achou --> S["RequiresTurn, RequiresStep ou RequiresApproach"]
    R -- não achou --> T["OutOfReach: TooHigh, TooLow ou punho"]
```

O alvo conta como atrás quando o ângulo a partir da pelve passa de `MaxTwist` mais 75° para o lado da mão (`OutwardAngle`) ou de `MaxTwist` mais 42° para o outro (`InwardAngle`). Nesse caso não há postura a procurar.

## Como o menor esforço é buscado

A busca tem seis variáveis: os três giros do tronco e os três deslocamentos da pelve. O braço não é variável: ombro, cotovelo e punho são refeitos a cada passo a partir do tronco daquele passo.

Cada movimento tem um custo. A busca procura a postura com a menor soma dos quadrados, por Gauss-Newton, em até 26 passos (`MaxIterations`). Os limites não são custos: entram na conta só quando o passo os atravessa.

| Movimento | Custa 1 em | Efeito |
|---|---|---|
| Inclinar para o lado | 7° (`RollCost`) | Quase um último recurso |
| Girar | 16° (`YawCost`) | Barato: um alvo lateral se alcança girando |
| Inclinar para a frente | 22° (`PitchCost`) | O mais barato |
| Pelve para a frente ou para trás | 7 cm (`ShiftForwardCost`) | |
| Pelve para o lado | 5 cm (`ShiftSideCost`) | Contado a partir do deslocamento de peso desejado |
| Descer a pelve | 6 cm (`DropCost`), até 16 cm (`LowDropCost`) em alvos baixos | Agachar fica mais barato perto do piso, e a coluna não faz tudo sozinha |
| Tirar o centro de massa do lugar | 6 cm (`MassCost`) | Produz o contrapeso |

Três custos tratam do braço: esticá-lo além de `ComfortableExtension`, abri-lo mais de 45° para fora do tórax (`SectorAngle`) e cruzá-lo à frente do corpo. São eles que chamam o tronco. Com o braço confortável, o tronco fica parado.

Duas preferências completam a postura. Ao flexionar o quadril, os joelhos cedem e a pelve recua (`DropPerBend` e `BackPerBend`). Num alvo bem acima do ombro, o tronco se estende até 4° para trás (`HighTargetLean`).

As constantes desta seção ficam em `HMReachSolver.cpp` e não dependem do perfil.

## Repartição entre as partes

### Tronco e pelve

`HumanMotion::BodyMechanics::GetTrunkShare` divide `TrunkTurn` entre a pelve e as vértebras. O avaliador e o nó de pose chamam a mesma função, então o ombro previsto é o ombro que a pose terá. Com as cinco vértebras do esqueleto do personagem:

| Eixo | Pelve | Vértebra 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| Inclinar para o lado | 0,20 | 0,20 | 0,18 | 0,16 | 0,14 | 0,12 |
| Inclinar para a frente | 0,50 | 0,16 | 0,13 | 0,10 | 0,07 | 0,04 |
| Girar | 0,25 | 0,06 | 0,105 | 0,15 | 0,195 | 0,24 |

A flexão se concentra no quadril e na lombar; o giro, no tórax.

`TrunkInfluence` regula quanto o tronco ajuda além do necessário. Em 1, ele começa a ajudar quando o braço passa de `ComfortableExtension`. Em 0, só quando o braço chega a `MaxExtension`. `PelvisInfluence` faz o mesmo com a pelve; em 0 ela custa três vezes mais (`IdlePelvisFactor`), mas não fica proibida, porque ainda resolve o que nada mais resolve.

### Clavícula

O ombro avança em direção ao punho conforme o braço estica, até `MaxClavicle`. `ClavicleInfluence` mistura dois comportamentos: em 0, a clavícula só ajuda perto do fim do alcance; em 1, começa a acompanhar com 60% de extensão. Para baixo ela quase não gira (`ClavicleDepression`).

### Braço e mão

O cotovelo sai dos comprimentos reais dos dois ossos. A direção dele varia de forma contínua com a altura, a distância e o cruzamento do braço: para baixo e para fora à frente do corpo, para trás com o braço baixo, para fora com o braço alto. Ela nunca fica paralela ao braço, onde deixaria de existir e o cotovelo inverteria.

Quando o alvo tem normal ou pede a direção dos dedos, o cotovelo e a mão são escolhidos juntos, pelo conforto da soma:

| Parte | Confortável | Limite |
|---|---|---|
| Cotovelo fora do lugar natural, para dentro | Custa 1 a 40° (`InwardSwingCost`) | 50° (`MaxInwardSwing`) |
| Cotovelo fora do lugar natural, para fora | Custa 1 a 60° (`OutwardSwingCost`) | 100° (`MaxOutwardSwing`) |
| Antebraço em pronação | 70° (`ComfortablePronation`) | 95° (`MaxPronation`) |
| Antebraço em supinação | 60° (`ComfortableSupination`) | 90° (`MaxSupination`) |
| Punho | Até 65% do limite dele (`ComfortableWrist`) | O de `FHMReachLimits` |

Passado o conforto, o custo sobe; passado o limite, fica tão alto que quase nada o compensa. O antebraço colado ao tronco também custa. Dedos que o alvo não prende seguem o antebraço, com uma leve preferência por apontar para cima e para a frente.

Com até 10° de erro no punho, o alvo ainda conta como alcançável (`MaxWristError`). O toque com a ponta dos dedos inclina a mão de 15° a 70° (`MinTilt` e `MaxTilt`), porque deitada na superfície a palma a atravessaria.

Sem normal e sem dedos pedidos, a mão segue o antebraço em meia pronação, a 45° (`FreePronation`).

## Limites

Ficam em `FHMReachLimits`. As distâncias do braço e da perna são frações do membro, então valem para personagens de tamanhos diferentes.

| Propriedade | Padrão | O que limita |
|---|---|---|
| `ComfortableExtension` | 0,80 | Extensão até a qual o tronco não precisa ajudar |
| `MaxExtension` | 0,95 | Extensão máxima do braço |
| `MinExtension` | 0,34 | Mais perto do ombro que isto, o cotovelo dobraria demais |
| `MaxClavicle` | 14° | Giro da clavícula |
| `MaxWristFlexion` | 65° | Punho para o lado da palma |
| `MaxWristExtension` | 70° | Punho para o lado do dorso |
| `MaxWristDeviation` | 28° | Punho para os lados |
| `MaxCrossing` | 0,45 | Quanto a mão passa da linha média, em fração do braço |
| `MaxTwist` | 42° | Giro do tronco |
| `MaxForwardLean` | 62° | Inclinação para a frente |
| `MaxBackwardLean` | 6° | Inclinação para trás |
| `MaxSideLean` | 14° | Inclinação para o lado |
| `MaxPelvisDrop` | 0,56 | Descida da pelve, em fração da perna |
| `MaxPelvisShift` | 14 cm | Deslocamento horizontal da pelve |
| `MinBalanceMargin` | 1,5 cm | Folga do centro de massa até a borda do apoio |

Os perfis *Realistic* e *Responsive* usam estes mesmos valores. Na seção `Limits`, o *Responsive* só reduz três influências: `TrunkInfluence` e `PelvisInfluence`, de 1 para 0,7, e `WeightShift`, de 5 para 3 cm.

Dois limites não estão no perfil: a perna estica no máximo até 98,5% (`MaxLegExtension`), ou até onde já estava, e o punho não fica mais que 10% do braço atrás do ombro (`MaxBehind`).

Depois da busca, `FinishPosture` traz a postura para dentro dos limites, refaz o braço e confere tudo de novo. Braço, pernas e cruzamento têm 0,02 cm de tolerância (`CheckTolerance`); o equilíbrio e os 10° do punho não têm nenhuma. A decisão sai dessa conferência, não da busca.

## Margem contra a singularidade do cotovelo

Com o braço quase reto, um deslocamento mínimo do alvo muda muito o ângulo do cotovelo, e o plano do braço deixa de existir. A proteção tem duas camadas:

1. **No avaliador**, o braço não passa de `MaxExtension`. O que falta, o tronco e a pelve cobrem.
2. **No nó de pose**, `GetSoftReach` freia o alcance a partir de cerca de 95,5% do braço e nunca passa de 98,5% (`ArmReach` e `ArmSoftStart`, em `AnimNode_HMBodyMechanics.cpp`).

A segunda existe para pedidos que não passam pelo avaliador. `MaxExtension` vai de 0,7 a 0,95 no painel de detalhes, sempre abaixo do ponto em que o nó começa a frear: num pedido do avaliador ela quase não atua. Na pose, a extensão medida em contato passa um pouco de `MaxExtension`: chegou a 0,956 com o alvo parado e a 0,975 com o alvo em movimento, quando ele foge da mão (HM_103). Quem escrever por código um valor acima de cerca de 0,955 verá a mão parar antes de um alvo dado como alcançável.

## Os ossos não esticam

O avaliador posiciona o cotovelo com os comprimentos medidos. Quando o alvo está longe demais, o punho fica no ponto mais próximo a que o braço chega; o osso não muda de tamanho. No nó de pose, a solução de dois ossos roda com o esticamento desligado, tanto nos braços quanto nas pernas.

- Maior variação de comprimento de um osso do braço durante os alcances: 0,0001 cm, em 456 pedidos de HM_087 a HM_119. O limite dos testes é 0,2 cm.
- Erro da palma em contato: 0,30 cm em média, 0,37 cm no P95 e 1,20 cm no máximo, em 11.740 quadros de 414 toques. O máximo é de um caso em que o teste desliga o controle corporal com a mão no alvo (HM_119). Nos toques concluídos, o pior foi 0,59 cm, com o alvo em movimento (HM_103).

## Esforço

`Effort` junta duas parcelas. A do corpo mede quanto cada movimento do tronco e da pelve usa do próprio limite, com peso maior para o que estiver mais perto dele. A do braço mede a extensão e a elevação. Sozinho, o braço soma no máximo 0,28.

Outras partes do sistema usam o número. A interação procura um lugar melhor quando o esforço passa de 0,55 (`HighEffort`) e o modo permite andar. O planejador prefere posições com esforço perto de `PreferredEffort` (0,22). A duração do alcance cresce com ele (`ReachPerEffort`).

## Reposicionamento

Se a postura não existe, o avaliador imagina o corpo em outro lugar e repete a busca. Ele põe o alvo à frente do ombro, não do nariz, e tenta nesta ordem:

1. Virar no lugar, se o alvo está a mais de 35° (`StraightAngle`).
2. Andar na direção do alvo, até duas distâncias diferentes.
3. Virar no lugar por um ângulo menor.

Quando uma tentativa serve, cinco divisões ao meio (`RefineSteps`) reduzem o giro ou o passo até perto do mínimo. O resultado leva uma folga de 5° (`TurnSlack`) ou 4 cm (`StepSlack`), porque parar na borda exata do alcance perderia o alvo.

Esta é a parte cara: são até oito avaliações além da primeira. Quando o alvo pede uma orientação, cada avaliação repete a busca para escolher de novo o cotovelo e a mão, porque o ombro andou: até quatro vezes na primeira e uma nas outras. Enquanto o punho não fecha, até seis em qualquer delas. `FQuery::bFindReposition` falso as dispensa, e a classe passa a ser `OutOfReach`.

| Caso | Custo |
|---|---|
| Uma mão, alvo alcançável do lugar | Não medido em separado: `Solve` não tem contador. O tick inteiro do `HM Reach`, onde ela roda durante o alcance, custou 0,015 ms em média, com P95 de 0,04 e máximo de 0,33, tocando em ciclo |
| Uma mão, com reposicionamento | Não medido em separado, pelo mesmo motivo. A atualização inteira da percepção, que faz até duas avaliações com essa busca, custou 0,10 ms em média, com P95 de 0,15 e máximo de 0,34, no mesmo ciclo |

`TurnNeeded` e `StepNeeded` são estimativas para quem decide se vale a pena ir. Não consideram piso, paredes nem espaço para o corpo. O lugar em que o personagem de fato para é escolhido pelo planejador de posição, que confere tudo isso: ver [05_ApproachAndStancePlanning.md](05_ApproachAndStancePlanning.md).

## Durante o alcance

A condução do corpo até o alvo está em [06_FullBodyReaching.md](06_FullBodyReaching.md). Como o alvo pode se mover e o corpo balança, `UHMReachComponent` avalia de novo quando o alvo ou o ombro se deslocam mais de 0,25 cm (`ResolveDistance`) ou quando a orientação do alvo muda. A mão é sempre a mesma, não há busca de reposicionamento, e a solução anterior serve de ponto de partida.

Para o tronco e a pelve, o ponto de partida muda o número de passos, não o resultado. A exceção é a borda do alcance, onde vários limites apertados ao mesmo tempo deixam mais de uma postura possível.

Para o cotovelo e a direção dos dedos, a solução anterior pesa. Eles ficam do lado em que estão até outra escolha ser claramente melhor: 15% (`HoldRatio`) e mais 1,0 de custo (`HoldAdvantage`). Sem isso, o balanço do corpo faria a mão apoiada trocar de lado entre duas escolhas quase iguais.

Se a nova avaliação falha, o corpo segue na última postura válida e `FHMReachStatus::Lost` guarda o motivo. Tronco, pelve, ombro e cotovelo seguem a solução por uma mola (`SolutionFrequency`), que amortece as diferenças.

## Usar em C++

`Evaluate` recebe o alvo no mundo e já aplica o perfil, a mão dominante e as mãos ocupadas:

```cpp
#include "GameFramework/Actor.h"
#include "HumanMotionLog.h"
#include "Interaction/HMReachComponent.h"

void ExplainReach(const AActor& Character, const FVector& Location, const FVector& Normal)
{
	const UHMReachComponent* Reach = Character.FindComponentByClass<UHMReachComponent>();
	if (!Reach || !Reach->HasBody())
	{
		return;
	}
	FHMReachGoal Goal;
	Goal.Location = Location;
	Goal.Normal = Normal;
	Goal.Contact = EHMHandContact::Fingertips;

	const FHMBodyReachSolution Solution = Reach->Evaluate(Goal, EHMHandRule::Any);
	if (Solution.IsReachable())
	{
		UE_LOG(LogHumanMotion, Display, TEXT("%s, esforço %.2f"), *HumanMotion::Reach::ToString(Solution.Class), Solution.Effort);
	}
	else
	{
		UE_LOG(LogHumanMotion, Display, TEXT("%s: %s"), *HumanMotion::Reach::ToString(Solution.Class), *HumanMotion::Reach::ToString(Solution.Reason));
	}
}
```

`Evaluate` não verifica obstáculos. `EvaluateFrom` faz a mesma conta com o corpo em outro lugar.

Em Blueprint não há como chamar o avaliador. `UHMInteractionComponent::Explain` devolve em texto a avaliação de um ponto, de onde o corpo vai parar e com os limites do ponto aplicados. A regra de mão é a de `Defaults`, que `SetHand` muda, combinada com a do ponto. `GetRecord` traz `FirstClass`, `Reason` e `Hand` do último pedido.

## Conferir

- **Testes**: grupo `HumanMotion.Core.Reach`, sem PIE. `Consistency` varre posições, normais e mãos, refaz o corpo a partir de cada solução e mede ossos, limites, contato e equilíbrio. `Continuity` move o alvo de 0,5 em 0,5 cm e verifica que tronco, pelve e cotovelo não saltam. `Symmetry` compara os dois lados e a partida com solução anterior. `Held` confere que a mão apoiada numa parede ou num teto não vira os dedos com o balanço do corpo. `Forearm` confere que o giro do antebraço nunca chega a 130° e passa de 105° em menos de 2% dos alvos alcançados.
- **No laboratório**: estação B (alturas de 20 a 190 cm) e estação D (distâncias de 30 a 300 cm). O painel de interação mostra classe, motivo, mão, esforço e margem de equilíbrio.
- **Desenho**: a tecla **,** alterna as vistas. A vista *aproximação* desenha os alcances confortável e máximo de cada braço; a *corpo*, o braço previsto e o centro de massa.

## Limites conhecidos

- **Obstáculos não entram na busca.** O avaliador escolhe a postura de menor esforço e só depois alguém confere se ela cabe no mundo. Se não couber, ele não procura outra postura do mesmo lugar: o sistema tenta desvios da mão, a outra mão ou outra posição.
- **Uma mão por vez.** Não há solução para as duas mãos no mesmo objeto.
- **Os pés não se mexem.** Não há passo parcial, joelho no chão nem ponta dos pés para ganhar altura.
- **`TooHigh` e `TooLow` são aproximados.** Quando nenhum reposicionamento serve e o punho não é a causa, o motivo depende só da altura do alvo, mesmo que o que falte seja equilíbrio ou espaço para o braço.
- **Sem reposicionamento, o motivo perde detalhe.** Com `bFindReposition` falso, o que seria `Unbalanced`, ou se resolveria com um giro menor, sai como `TooFar`. `BehindBody` fica só para o alvo atrás do corpo.
- **O corpo é medido, a roupa não.** Tronco, cabeça e pernas são volumes simples tirados das articulações. Roupa e acessórios largos podem ser atravessados.
