# Obstáculos

Um alvo ao alcance do braço pode estar atrás de um vidro, sob uma prateleira ou do outro lado de uma coluna. Antes de mover a mão ou os pés, o sistema confere o movimento inteiro contra a geometria do nível. Se não há como fazê-lo, recusa e diz por quê.

As consultas passam por `FHMSpatialQueries`, com orçamento e contagem. A conta do braço é `HumanMotion::Reach::CheckReach`. Os volumes ficam em `FHMClearanceSettings`, na seção `Clearance` do perfil de alcance; os dois perfis usam os padrões.

## O que é conferido

| Parte | Forma | Quando | Motivo se bater |
|---|---|---|---|
| Visão | Uma linha, dos olhos ao ponto | Na percepção, antes de escolher. Ver [03_TargetSelection.md](03_TargetSelection.md) | `Occluded` |
| Cabeça | Esfera de `HeadRadius` (11 cm), de onde ela está até onde a postura a põe | Ao planejar | `BodyObstructed` |
| Mão | Esfera de `HandRadius` (5 cm), varrida pelo caminho | Ao planejar, durante a ida e ao escolher a volta | `PathObstructed` |
| Dedos esticados | Esfera de 1 cm (`FingerRadius`), varrida do centro da mão às pontas, nas mesmas poses do antebraço | Ao escolher o caminho da ida, já no lugar, e ao escolher a volta | Nenhum: não impedem, só fazem preferir outro caminho |
| Antebraço | Cápsula de `ForearmRadius` (4 cm), em várias poses do caminho | Ao planejar, durante a ida, em contato e ao escolher a volta | `ArmObstructed` |
| Braço | Cápsula de `UpperArmRadius` (5 cm), nas mesmas poses | Como o antebraço | `ArmObstructed` |
| Piso do destino | Uma linha para baixo, de 45 cm acima a 45 cm abaixo | Ao escolher onde ficar | `NoStance` |
| Corpo no destino | A cápsula do personagem, com `Approach.BodyClearance` (4 cm) a mais no raio | Ao escolher onde ficar | `NoStance` |
| Caminho dos pés | A cápsula varrida em linha reta, mais o piso em intervalos | Ao escolher onde ficar | `PathObstructed` |

O caminho da mão é dividido em `PathSamples` amostras (7, contando as pontas), sempre nos mesmos lugares da curva. Entre duas amostras a mão é varrida, então não pula uma placa fina. O braço não é varrido: é conferido parado em cada amostra e, no trecho em que o cotovelo ou o punho andam mais que três raios do antebraço (12 cm), também em poses intermediárias, até quatro conferências por trecho. Um objeto mais fino que o vão entre duas poses ainda pode escapar.

As duas pontas do movimento são a pose atual e a solução que a pose vai usar. No meio, o ombro, o giro do cotovelo em torno da linha ombro-punho e a orientação da mão são interpolados, e o punho segue o caminho escolhido. O limite de dobra do punho é o mesmo da pose ([10_HandTrajectory.md](10_HandTrajectory.md)). É uma previsão do movimento, e não uma reta do ombro ao alvo.

## Canais

| Canal | Propriedade | Para quê | Por quê |
|---|---|---|---|
| Visibility | `SightChannel` | Visão, mão, braço e cabeça | O que o braço não atravessa é o que se vê. Por padrão, cápsulas de personagens e paredes invisíveis ficam de fora |
| Pawn | `BodyChannel` | Piso, espaço e caminho | É o que detém a cápsula |

As duas propriedades estão no componente **HM Spatial Awareness**. O canal Camera não serve: objetos pequenos costumam ignorá-lo para a câmera não saltar.

O que isso exige do cenário:

- **Colisão simples.** As consultas não usam a complexa. Uma malha sem colisão simples é invisível para o sistema, e a mão a atravessa.
- **Resposta de bloqueio.** Volumes de gatilho e respostas de sobreposição são ignorados.
- **Os dois canais.** Um objeto que bloqueia só Pawn detém o corpo e deixa o braço passar. Um que bloqueia só Visibility faz o contrário.

O personagem e tudo o que está preso a ele, em qualquer nível, ficam fora de todas as consultas: a arma na mão não obstrui o braço.

## O objeto tocado

A mão precisa encostar no alvo, e a consulta não pode chamar isso de obstáculo. Mas tocar o tampo de uma mesa não dá direito a atravessá-lo. O ator do alvo tem regras próprias:

| Situação | O que vale para o ator do alvo |
|---|---|
| Visão | Não esconde o próprio ponto, a não ser que a superfície esteja a até 45° da vertical e dê as costas para os olhos |
| Mão, a até 10 cm do contato (2 raios) | Não bloqueia: a mão entra em alças e nichos |
| Mão, mais longe | Pode raspar nele. Atravessá-lo não: uma esfera com metade do raio ainda tem de passar |
| Dedos, com a mão a mais de 10 cm do contato | Raspar nele conta, como em qualquer outro objeto. Mais perto, não são conferidos |
| Últimos 35% do antebraço, com a mão a até 10 cm do contato | Não bloqueia. Contra os outros objetos, esse trecho é conferido com 70% da espessura |
| Resto do braço | Bloqueia como qualquer outro objeto |
| Cabeça | Bloqueia como qualquer outro objeto: a mão encosta nele, o rosto não |
| Corpo | Bloqueia a cápsula, se responde ao canal Pawn |

O que conta é o ator dono do componente de alvo ([02_InteractionTargets.md](02_InteractionTargets.md)). Num armário feito de um ator só, a porta e as laterais são o alvo. A parede em volta de um interruptor é outro ator: perto do contato, a esfera da mão passa por cima da superfície em vez de entrar nela, para a parede não barrar a chegada.

## Quem começa encostado

Um personagem parado junto a um móvel começaria todas as consultas dentro dele. Sair dali é permitido:

- A cápsula e a mão podem partir encostadas em algo, desde que saiam dele.
- Quem só vai se virar, sem sair do lugar, não passa pelas consultas de espaço e de caminho.
- Um braço que a animação já punha dentro de um objeto tem os primeiros 35% do caminho para sair. O mesmo vale para os dedos.
- O que já toca a cabeça em pé não conta contra a inclinação.

## Desvios da mão

O caminho natural vai direto ao alvo, um pouco por fora do corpo, e chega pela normal da superfície. Sobre uma mesa, ele conta com a borda perto do alvo, e não rente ao corpo. Se bate em algo, mesmo que só com os dedos, o sistema tenta outros, na ordem, e fica com o primeiro livre:

| Nº | Caminho | Quando ajuda |
|---|---|---|
| 0 | Natural | |
| 1 | Sobe por inteiro antes de avançar | Borda de mesa rente ao corpo |
| 2 | Mais alto | Objeto baixo no meio |
| 3 | Mais por fora | Obstáculo à frente do peito |
| 4 | Mais alto e por fora | Os dois juntos |
| 5 | Sobe rente ao corpo até a altura da chegada e só então avança | Algo entre a mão em repouso e o alvo: barra, borda, prateleira |
| 6 | Por dentro, à frente do tronco | Obstáculo do lado de fora |

`Clearance.MaxDetours` diz quantos são tentados além do natural. O padrão é 6, ou seja, todos. Um valor menor corta os últimos da lista, e um maior não acrescenta outros. O tamanho do desvio cresce com a altura do ombro e com a distância que a mão percorre. As exceções são o 1, que só muda a altura e o momento da subida, e o 5, que leva a mão a um ponto rente ao corpo.

O 1 só difere do natural quando a superfície olha para cima. Nos outros casos seria o mesmo caminho, e é pulado sem consultas. Por que ele não é a primeira escolha está em [10_HandTrajectory.md](10_HandTrajectory.md).

Dedos cedem, e por isso não recusam um alcance. Se em nenhum caminho eles passam, vale o primeiro em que a mão e o braço passam.

Se nenhum serve, o motivo devolvido é o do caminho natural. É o que explica a recusa a quem está jogando; o do último desvio não diria nada.

## Da recusa à outra posição

```mermaid
flowchart TD
    A[Alcança daqui] --> B{Cabeça e caminho livres,<br/>com a mão escolhida?}
    B -- sim --> OK[Move o braço]
    B -- não --> C{A outra mão alcança<br/>e tem caminho livre?}
    C -- sim --> OK
    C -- não --> D{O modo e o ponto<br/>deixam andar?}
    D -- não --> X[Recusa, com o motivo]
    D -- sim --> E[Procura outra posição]
    E --> F{Há piso, espaço,<br/>caminho reto e braço livre?}
    F -- sim --> G[Anda até lá e avalia de novo]
    F -- "não, em nenhuma" --> X
    G --> B
```

Quando o alvo está ao alcance e só a geometria impede, `FHMInteractionRecord::FirstClass` fica como `Blocked`, mesmo que depois se ache outra posição. Isso vale para o lugar de onde o pedido foi feito, e não para as paradas seguintes. Depois que a interação começou, a falta de saída termina em `Failed`, e não em `Refused`.

A procura avalia até `Approach.MaxCandidates` posições (48) e confere no mundo até `Approach.MaxValidated` (10), na ordem do custo previsto. Cada recusa muda essa ordem:

| O que falhou | O que a busca deixa para o fim |
|---|---|
| O corpo não coube, ou não há piso | A região entre as posições que não couberam e o alvo |
| Há algo no caminho dos pés | A mesma direção, até 45° de cada lado |
| O braço ou a mão bateram | O mesmo lado e a mesma distância, com a mesma mão |
| A cabeça bateu | O mesmo lado e a mesma distância, com as duas mãos |

A primeira posição livre não encerra a procura, porque as recusas mudam a ordem da fila, e não o que é melhor:

1. Ainda são conferidas até três posições que prometem custar ao menos 0,04 a menos, dentro do mesmo limite de `MaxValidated`.
2. Se alguma posição foi recusada por falta de espaço ou de piso, a busca tenta até três lugares mais perto do alvo, na mesma direção da escolhida.
3. Por fim, a escolhida é comparada com ficar no lugar atual, sem se virar ou só se virando, com cada mão permitida. Se daqui custa menos e o braço passa, o personagem não anda. A comparação vale também quando a escolhida já é virar no lugar. Essa comparação fica fora do limite de `MaxValidated`.

De longe, a conferência do braço usa só os três primeiros desvios (`StanceDetours`) e não olha os dedos. Depois de chegar, a conta é refeita do lugar onde o corpo parou, com todos os de `MaxDetours`.

Sem posição livre, o motivo é o mais frequente entre as posições recusadas pelo mundo ou, se nenhuma chegou a ser conferida, entre as que não alcançam. Quando a busca conclui que o melhor lugar é o atual, e é dele que o braço não passa, o motivo é o do lugar atual.

`PathObstructed` tem dois sentidos. Quando o motivo é o do lugar atual, é o caminho da mão. Quando vem da procura de posição, é o dos pés: ali, uma mão barrada conta como `ArmObstructed`, porque a outra ainda pode passar.

A busca também recusa, com `PathObstructed` e sem consultar o mundo, as posições cuja reta passaria por cima do próprio alvo. Nem todo alvo tem colisão, e a varredura da cápsula não veria nada ali. A regra está em [05_ApproachAndStancePlanning.md](05_ApproachAndStancePlanning.md).

## Obstáculo que surge no meio

### Com a mão a caminho

O trecho que falta é conferido de novo `Clearance.RecheckRate` vezes por segundo (12). Duas conferências seguidas com obstáculo encerram a interação: `Failed`, com `PathObstructed` ou `ArmObstructed`, e a mão volta.

- A conferência em andamento usa 80% dos raios e não olha os dedos. O caminho foi aceito com a folga inteira, e o balanço do corpo não pode derrubar um alcance rente.
- Uma resposta que faltou por orçamento não conta como obstáculo.
- Não há desvio no meio do movimento. A mão recolhe, e um novo pedido procura outro caminho.
- Com `RecheckRate` em zero, o obstáculo que surge não é visto.

Pela configuração, a desistência vem entre 0,08 e 0,17 s depois de o obstáculo aparecer, mais o arredondamento ao quadro. Medido em `HM_099`, caso *During*: 0,12 s, igual nas três execuções do *Realistic* e na do *Responsive*. Ao lado de uma medida, neste documento, esses nomes são os dos perfis de locomoção, e não os dos estilos de alcance.

### Com a mão no alvo

A mão encosta justamente no que a conferência chamaria de obstáculo. Por isso, em contato, ela não conta. A conferência segue na mesma frequência, só com o braço e o antebraço, na postura que a solução em vigor pede a partir de onde o corpo está. Não é a pose medida.

- Duas conferências seguidas com obstáculo encerram a interação: `Failed`, com `ArmObstructed`, e a mão volta.
- Valem os mesmos 80% dos raios. Os últimos 35% do antebraço ignoram o ator do alvo.
- Um alvo em movimento que leva o braço para cima de algo cai na mesma regra.
- Uma mão que chegou ao fim do caminho sem tocar é conferida do mesmo jeito.
- Com o contato perdido, nada é conferido. Isso dura no máximo 0,6 s: ou o contato volta, ou a interação falha com `TargetMoved`.

Tempo até soltar em `HM_119`, caso *Block_Holding*: 0,12 s no *Realistic* e 0,13 s no *Responsive*. A placa do teste tem 4 cm de espessura e nasce atravessada no antebraço, que leva 0,4 s para sair dela. Nesse tempo, até 5,4 cm do osso ficam dentro no *Realistic* e 5,9 cm no *Responsive*. É comprimento, e não profundidade. São as maiores entradas da bateria, e o teste não tem critério para elas.

### Na volta

A volta é conferida uma vez, no instante em que começa, com os raios inteiros e os dedos. Se ela começa no meio, conta só o trecho que a mão já percorreu. São até quatro caminhos, nesta ordem: direto, por cima da borda pela frente, o da ida e por cima da borda com recuo. Os três primeiros são conferidos 4 cm mais baixos que o previsto, porque na volta a mão passa um pouco abaixo dele. Vale o primeiro livre. Um caminho em que só os dedos raspam vale menos que um livre e mais que um obstruído. Com os quatro obstruídos, a mão vai por cima da borda, com recuo. A regra completa está em [10_HandTrajectory.md](10_HandTrajectory.md). Uma volta urgente não é conferida.

### Com o corpo a caminho

A aproximação não procura obstáculos novos. Quem os descobre é a cápsula, ao parar neles:

1. Sem avançar 1 cm em 0,5 s, o deslocamento termina como `EHMPreciseOutcome::Blocked`.
2. O personagem avalia de novo, de onde parou. Se já alcança dali, estende a mão. Senão, procura outra posição, e sem uma delas termina com o motivo da procura.
3. São no máximo três deslocamentos por pedido, sem contar os planos refeitos porque o alvo se moveu. Se o último também para, a interação termina com `ApproachFailed`.

`Approach.Timeout` (6 s) limita cada deslocamento, e o relógio recomeça a cada plano refeito. Esgotá-lo leva ao mesmo tratamento.

Tempo até desistir com o caminho fechado, em `HM_099`, caso *Approach*: 1,48 s no *Realistic* e 1,47 s no *Responsive*, desde que a barreira surge. O corpo anda quase 1 m até bater nela, aos 0,85 s, e desiste 0,6 s depois.

## Limites da aproximação

- **Só linha reta.** Não há navegação nem consulta à NavMesh. Uma parede entre o personagem e a posição escolhida elimina essa posição. Contornar uma coluna é possível quando existe outra posição com reta livre até ela, e não por uma curva em volta do obstáculo.
- **Distância.** 60 cm no modo `Assisted` (`Approach.AssistedDistance`), 320 cm no `Automatic` (`Approach.AutomaticDistance`). Em `Manual`, nada se move.
- **Piso contínuo.** Um vão, um degrau maior que o `MaxStepHeight` do personagem ou uma rampa íngreme demais no caminho elimina a posição. O destino pode estar em outra altura, e nesse caso o alcance é recalculado para o piso de lá.
- **Em pé.** O caminho é para a cápsula inteira. O personagem não se abaixa para passar, e agachado não se aproxima.
- **A folga é só do destino.** No caminho, a cápsula passa rente. Um vão pouco mais largo que ela é aceito.
- **O alvo também é obstáculo.** Se o objeto bloqueia Pawn, o corpo para antes dele, e a posição precisa deixar o ponto ao alcance.

## Orçamento

| Conferência | Limite de consultas |
|---|---|
| Percepção, por atualização | `Scoring.MaxQueries`, 4 |
| Caminhos de uma mão, do lugar | 300 |
| Trecho que falta, ou o braço em contato, em cada conferência | 300 |
| Escolha do caminho da volta | 300 |
| Uma procura de posição | 1.000 para o corpo e 1.000 para o braço |

Com o orçamento esgotado, a resposta é "não está livre", nunca um palpite otimista. `IsExhausted` diz que foi isso. Um caminho aceito teve a mão e o braço conferidos por inteiro; uma recusa pode, no limite, ser falta de orçamento, e o motivo devolvido não separa os dois casos. Quando isso acontece ao planejar, o log traz um aviso com o nome do ponto. Na conferência em andamento, a resposta que faltou não conta. Na escolha da volta, o caminho que não pôde ser conferido vale como obstruído. Se nenhum pôde, a mão vai por cima da borda.

O caso caro é a procura de posição num lugar apertado, em que muitas falham. Ela roda quando o lugar atual não serve, ou só serve com esforço acima de 0,55 (`HighEffort`); depois de um deslocamento que não resolveu; e quando o alvo se move durante a aproximação, com ao menos 0,25 s entre uma e outra. Nunca a cada quadro.

| Medida | Valor |
|---|---|
| Conferência de um alcance livre, do lugar | Não medido em separado: sem deslocamento, os resultados não guardam consultas nem tempo. Um plano inteiro no benchmark, com o caminho livre e um passo, faz uma conferência parecida, a partir do destino e sem contar os dedos: 24 consultas na mediana, 0,40 ms em média e 0,63 no pior de 24 |
| Conferência durante a ida | Não medido em separado. Ela roda dentro do tick do `HM Interaction`, que custou 0,015 ms em média e 0,18 no pior quadro, tocando em ciclo com o caminho livre. Nenhum planejamento caiu nessa medida: numa captura do Insights, o quadro que planeja custou 0,76 ms |
| Procura de posição sem nada em volta, até `Touch_D` | De 24 a 30 consultas e de 0,3 a 2,5 ms, em 103 planejamentos dos dois perfis. Mediana de 0,4 ms |
| Procura de posição em `Touch_I_200`, com uma base sob o alvo | *Realistic*: 38 consultas, 0,6 ms. *Responsive*: 239 consultas, 1,8 ms |
| Procura de posição na estação E, em `Touch_E_Column` | *Realistic*: 147 consultas, 1,3 a 3,0 ms. *Responsive*: 166 consultas, 2,2 ms |
| Procura de posição, pior caso de `HM_087` a `HM_119` | *Realistic*: 560 consultas e 4,2 ms. *Responsive*: 1.021 consultas e 4,0 ms |

Os tempos das procuras saíram com relógio sintético e outros programas abertos: servem de ordem de grandeza, e não de custo. Os resultados só guardam a última procura que leva o corpo a andar ou a virar. A de `Touch_E_Panel`, que terminou em recusa, não foi registrada, então o pior caso da estação pode ser outro. As 560 consultas e os 4,0 ms são de `Touch_J_Shelf`. Os 4,2 ms são de `Touch_J_Can`, com 206 consultas. As 1.021 são de um alvo em movimento de `HM_103`.

O HUD técnico mostra o último plano, em consultas e milissegundos. No Unreal Insights, o trecho é `HumanMotion::InteractionPlan`.

## Estação E

Resultado nos dois perfis de locomoção: três execuções do *Realistic*, iguais entre si, e uma do *Responsive*.

| Alvo | O que há | Esperado | Resultado |
|---|---|---|---|
| `Touch_E_Panel` | Um painel de 110 cm entre o personagem e o alvo | Recusa, por obstáculo ou por falta de posição: não há solução no modo `Assisted` | Recusado: `NoStance` no *Realistic*, `BodyObstructed` no *Responsive* |
| `Touch_E_Shelf` | Alvo na prateleira de baixo, com outra logo acima | Toca | Tocado, com erro médio de 0,3 cm. Direita no *Realistic*; esquerda no *Responsive*, com 1,7 cm do braço dentro de um objeto na volta |
| `Touch_E_Niche` | Alvo no fundo de um nicho, com a ponta dos dedos | Toca | Tocado, com erro de até 0,1 cm. Esquerda no *Realistic*, direita no *Responsive* |
| `Touch_E_Bar` | Barra no caminho do braço direito | Toca, por um desvio ou com a outra mão | Tocado com a esquerda, nos dois |
| `Touch_E_Wall` | Parede ao lado do cotovelo direito | Toca | Tocado. Esquerda no *Realistic*, direita no *Responsive* |
| `Touch_E_Column` | Coluna no caminho do corpo, alvo a 200 cm | Toca, no modo `Automatic` | Tocado com a direita, nos dois, depois de andar 181 cm no *Realistic* e 169 cm no *Responsive* |

Na estação I, `Touch_I_Narrow` fica no fim de um vão de 76 cm entre duas muretas.

A vista de aproximação (tecla **,**) mostra as posições do último planejamento: a escolhida em verde, as alcançáveis em azul, as recusadas pelo mundo em vermelho, com o motivo. As linhas verdes e vermelhas da mesma vista são só as da visão; as consultas do braço e do corpo não são desenhadas.

## Testes

| Teste | O que cobre |
|---|---|
| `HM_097` | Painel, prateleira e nicho |
| `HM_098` | Barra, parede e coluna |
| `HM_099` | Placa que surge antes do pedido, com a mão a caminho e com o corpo a caminho; depois some |
| `HM_109` | Aproximação, com o vão entre as muretas |
| `HM_119` | Placa que surge no lugar do antebraço, com a mão no alvo |
| `HumanMotion.Core.SpatialAwareness.Queries` | As consultas, contra geometria criada para o teste |
| `HumanMotion.Core.StancePlanner` | Busca de posição, com parede e com recusas |

## Limites

- **O braço ainda entra em objetos, por poucos quadros.** O critério dos testes é até 2 cm de osso dentro do cenário, somados do ombro às pontas dos dedos. É comprimento, e não profundidade. No *Responsive*, a medida chegou a 5,3 cm em `HM_117`, ao tocar a frente da caixa, e passou do limite na ida e na volta. O teste saiu como `QualityConcern`. Nos outros testes com esse critério, ela ficou em até 1,7 cm. No *Realistic*, nenhum passou de 1,9 cm a 60 quadros por segundo. A 120, dois passaram do limite por pouco: 2,04 cm em `HM_087` e 2,16 em `HM_117`.
- **Tronco, pelve e pernas não são conferidos na inclinação.** A cápsula cobre o corpo em pé; ao se inclinar, só a cabeça tem consulta própria. Uma quina na altura do peito, com a cabeça livre, pode ser atravessada pela malha.
- **A volta é conferida uma vez só.** Um objeto que surge depois de ela começar é atravessado. O mesmo acontece se os quatro caminhos estão obstruídos, ou se a volta é urgente.
- **A volta do meio do caminho olha um pouco à frente da mão.** O trecho já percorrido é arredondado até a amostra seguinte. Um objeto que surgiu logo adiante pode contar como obstáculo da volta.
- **Os dedos podem raspar.** Se nenhum desvio os livra, o alcance segue assim mesmo.
- **A cabeça só é conferida antes.** Um obstáculo que surge diante do rosto, com a mão a caminho ou em contato, não interrompe.
- **Outros personagens não detêm o braço.** Por padrão, as cápsulas ignoram Visibility. Elas detêm o corpo, pelo canal Pawn.
- **Obstáculos que se movem não são previstos.** Vale onde eles estão no instante da conferência.
- **Um só desvio por alcance.** O caminho é uma curva com um arco. Um labirinto em que a mão precisaria virar duas vezes é recusado.
- **A busca pode parar antes.** Depois de `Approach.MaxValidated` posições recusadas pelo mundo ela desiste, mesmo que houvesse um lugar livre.
