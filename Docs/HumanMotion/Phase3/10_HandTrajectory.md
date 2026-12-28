# Trajetória da mão

A mão não segue uma animação gravada. O caminho é calculado no início de cada alcance, e o avanço sobre ele, a cada quadro. As contas estão em `HMReachMotion.h`, sem depender do mundo nem de um personagem, e quem as usa é o `UHMReachComponent`.

O caminho responde a duas perguntas separadas: **por onde** a mão passa e **quando** ela está em cada ponto.

## Por onde: a curva

A posição da mão em cada instante é

> mistura entre a mão da animação e o alvo, na fração *s*, mais um desvio que depende de *s*

O desvio é zero no começo e no fim. Isso tem duas consequências:

- no começo a mão acompanha a animação que segue tocando, e não há salto na partida;
- no fim a mão está no alvo, mesmo que ele tenha se movido.

A mão da animação vai com o tronco: quem se abaixa para alcançar a leva para baixo. Isso só vale na partida, quando o braço ainda pende do ombro. Passado o primeiro quarto do caminho (`CarryEnd`), o deslocamento que o tronco e a pelve dariam à mão está compensado por inteiro, e ela segue o caminho que foi conferido. Sem isso, ela passaria por dentro da borda da mesa.

O desvio vem de `FHandPath`. É uma linha quebrada de quatro pontos, com os cantos arredondados.

```mermaid
flowchart LR
    A[Mão da animação] --> B[Ponto de passagem]
    B --> C[Ponto sobre a normal]
    C -->|reta| D[Alvo]
```

| Trecho | O que define |
|---|---|
| Ponto de passagem | A curvatura natural e o afastamento do corpo. A curva passa por dentro dele, sem tocá-lo |
| Ponto sobre a normal | De onde a mão se alinha com a superfície |
| Reta final | A mão chega de frente à superfície, e não raspando nela |

A reta final tem 0,75 da distância de pré-contato (`PreContactDistance`, 6 cm). Num percurso curto, essa distância fica limitada à metade do caminho. Sem normal no ponto, não há reta final: a mão chega pela direção em que vinha.

### Curvatura

O braço humano não vai em linha reta de um ponto a outro. `PathArc` diz quanto a curva se afasta da reta, em fração da distância: 0,14 no *Realistic* e 0,11 no *Responsive*. O afastamento é para fora do corpo e para cima, e o ponto mais afastado fica perto de 45% do caminho. A partir de 60 cm (`LongestArcSpan`) ele não cresce mais: num alcance longo o corpo inteiro avança, e a mão segue quase reta.

Seis situações pedem mais afastamento:

| Situação | O que muda no ponto de passagem |
|---|---|
| A mão vai para o lado oposto ao do braço | Avança 0,35 cm à frente do tronco por cm de cruzamento |
| A mão sobe ou desce | Avança 0,15 cm por cm de desnível. Ao descer, vai também 0,15 cm por cm para fora |
| Mão pendente, alvo numa superfície virada para cima | Fica mais alto, para os dedos passarem por cima da borda. Quanto, e se a mão sobe antes de avançar, depende do caminho: ver a seguir |
| A mão vai até a altura do ombro, ou volta de lá | Passa à frente do ombro por metade do comprimento do braço (`FrontClearance`). Quem acabou de andar pode ter a mão atrás do corpo, e a reta passaria por lá |
| O caminho passa perto do ombro da própria mão | Vai para fora e para a frente, até a mão ficar a 45% do comprimento do braço dele. O desvio não passa de 1,1 vez o braço |
| O caminho atravessaria o tronco ou a cabeça | Vai para a frente deles |

A quarta entra aos poucos, para alvos entre 85% e 105% da altura do ombro. Na quinta, o ombro conta em movimento, do lugar de repouso ao da postura final. Se a mão começa ou termina mais perto dele que 45% do braço, vale essa distância. Na última, o tronco e a cabeça contam em pé. O desvio do ombro nunca é para trás. Nenhuma das duas leva o ponto de passagem para dentro da superfície do alvo: param 3 cm à frente dela.

### A subida sobre a borda

É a situação que mais muda o gesto. Com o braço solto, os dedos ficam abaixo do punho e podem bater na borda da mesa. A altura que livra uma borda rente ao corpo depende da altura em que o punho termina (`GetTableLift`):

| Altura do punho no alvo | Altura inteira do ponto de passagem, acima dele |
|---|---|
| Até 0,6 da altura do ombro | 0,185 da altura do ombro |
| De 0,6 a 0,8 | Cai aos poucos |
| 0,8 ou mais | 55% do valor cheio |

Quem apoia a mão na altura do cotovelo já a traz na horizontal, com o antebraço. Nada pende, e basta passar rente. A subida também diminui se a mão não parte pendente ou se a superfície é inclinada, e nunca é maior que a distância lateral até o alvo.

Nem todo tampo tem a borda rente ao corpo. Subir por inteiro antes de avançar ergue o cotovelo como uma asa, e por isso só se faz quando é preciso:

| Caminho | Quanto sobe | Quando sobe |
|---|---|---|
| Natural, direto ao alvo | 40% da altura inteira (`DirectLift`) | Enquanto avança, com o ponto mais alto perto de 45% do caminho |
| Desvios | A altura inteira | Antes de avançar, logo no começo do caminho |

Quem decide é a conferência do mundo: o caminho direto vale se a mão, o braço e os dedos passam por ele.

Quem sobe antes também recua: 1 cm por cm que ainda falta subir (`LiftRetreat`), até 26 cm (`MaxLiftRetreat`). Os dedos se erguem para a frente, em direção à borda, e o recuo abre lugar para eles. O limite existe por causa de uma prateleira à altura do ombro: falta subir muito, e sem ele a mão daria a volta por trás do corpo. Pelo mesmo motivo, o recuo desaparece aos poucos entre 85% e 105% da altura do ombro (`RetreatFadeStart` e `RetreatFadeEnd`).

### Desvios

Se algo está no caminho natural, o alcance tenta alternativas, nesta ordem. O número é o parâmetro `Detour` de `MakeReachPath`.

| `Detour` | Caminho |
|---|---|
| 0 | Natural. Sobre um tampo, direto ao alvo |
| 1 | Por cima de uma borda rente ao corpo |
| 2 | Mais alto |
| 3 | Mais por fora |
| 4 | Mais alto e por fora |
| 5 | Recolhido junto ao corpo antes de avançar |
| 6 | Por dentro, à frente do tronco |

O 1 é o natural com a subida inteira e antecipada. Ele só difere do 0 quando a superfície olha para cima. Um candidato com o mesmo afastamento do anterior é pulado, sem gastar consultas.

Quantos são tentados depende de `Clearance.MaxDetours`. O padrão é 6, ou seja, todos. Ao conferir de longe uma posição para onde andar, são só os três primeiros (`StanceDetours`). Os afastamentos da superfície, do ombro e do tronco valem também nos desvios.

A procura para no primeiro caminho em que passam a mão, o braço e os dedos esticados. Se em nenhum os dedos passam, vale o primeiro em que só eles raspam. Se todos estão obstruídos, o motivo informado é o do caminho natural.

Cada caminho é dividido em `Clearance.PathSamples` (7) pontos. A mão é varrida de um ao outro. O antebraço e o braço são conferidos em cada ponto e, nos trechos longos, também entre eles. Os detalhes estão em [12_ObstacleAwareness.md](12_ObstacleAwareness.md).

## Quando: o perfil temporal

O avanço segue a curva de jerk mínimo, que começa e termina com velocidade e aceleração nulas. Pessoas não a seguem de forma simétrica: aceleram depressa e gastam mais tempo chegando. `VelocityPeak` move o pico de velocidade do avanço para 40% da duração. A saída fica mais curta, e a chegada, mais longa.

A classe `FTransition` cuida da continuidade. Se o alvo do movimento muda no meio, a posição, a velocidade e a aceleração continuam de onde estavam. É isso que permite cancelar ou recolher a qualquer instante sem tranco. O resultado não depende da taxa de quadros.

A orientação da mão tem ritmo próprio. Começa a girar quando a mão percorreu 4% do caminho e termina aos 76%. Assim a palma já está virada para a superfície na chegada. A conferência de obstáculos usa a mesma conta (`GetHandTurn`).

Entre duas orientações quase opostas há dois lados por onde girar, e o mais curto pode trocar de um quadro para o outro. O nó de pose guarda o lado em que a mão já girava e continua por ele, mesmo que passe de 180° (`TurnToward`, em `HMBodyMechanicsSolver.cpp`). A escolha só é refeita com a mão de volta à orientação da animação.

No meio do caminho o antebraço ainda não está onde vai ficar, e a mão que já aponta para o alvo poderia dobrar demais o punho. Por isso há um limite (`GetWristRange`): a dobra que o contato pede mais 3°, e nunca menos de 40°. Passando dele, a mão cede aos poucos e vai com o antebraço. Se a animação já dobra mais o punho, vale a dobra dela.

### Duração

> duração = `ReachBase` + `ReachPerMeter` × metros + `ReachPerEffort` × esforço, entre `MinReachTime` e `MaxReachTime`

| Propriedade de `FHMReachTiming` | *Realistic* | *Responsive* |
|---|---|---|
| `ReachBase` | 0,42 s | 0,26 s |
| `ReachPerMeter` | 0,45 s por metro | 0,32 s por metro |
| `ReachPerEffort` | 0,40 s | 0,22 s |
| `MinReachTime` | 0,45 s | 0,30 s |
| `MaxReachTime` | 1,5 s | 0,95 s |
| `VelocityPeak` | 0,40 | 0,40 |

A distância é a que a mão percorre pela curva, e não a reta. O esforço entra porque um alcance que dobra o corpo é mais lento que um da mesma distância feito só com o braço.

Exemplo da fórmula, com 50 cm de percurso e esforço 0,22: 0,73 s no *Realistic* e 0,47 s no *Responsive*. O alcance ainda tem antes a antecipação descrita em [09_GazeAndAnticipation.md](09_GazeAndAnticipation.md).

A duração é fixada na partida. Um alvo que se afasta durante o alcance não a aumenta: a mão vai mais depressa.

## Alvo móvel

O alvo é lido a cada quadro, com a velocidade medida nele. O alcance trata duas mudanças de modo diferente.

| Mudança | Tratamento |
|---|---|
| Movimento que a velocidade explica | A mão acompanha sem atraso |
| Salto | Entra por uma mola crítica com `Contact.FollowFrequency` (16 rad/s no *Realistic*, 22 no *Responsive*) |

Com uma mola só, a mão ficaria sempre um pouco atrás de um alvo em movimento constante. Sem mola nenhuma, um salto do alvo seria um salto da mão.

A chegada continua sobre a normal, porque o desvio é recalculado contra a reta do quadro atual. Quando a postura do corpo é refeita está em [06_FullBodyReaching.md](06_FullBodyReaching.md).

Um alvo mais rápido que `Contact.MaxTargetSpeed` (75 cm/s) não é perseguido. A mão perde a velocidade com que o seguia, com constante de tempo de 0,06 s, e para onde está, sem contato (`StopFollowing`). Se o alvo desacelera logo, a mão volta a segui-lo.

A interação desiste, com `TargetMoved`, nestes casos:

- o alvo passa dessa velocidade por mais de `Contact.LostContactTime` (0,25 s) seguidos, em qualquer etapa até o fim do contato;
- durante a ida ou o contato, o alvo deixou o lugar da partida em mais de 1,5 cm e está fora de alcance por mais de `LostContactTime`;
- o contato se perdeu e não voltou em 0,6 s. Ver [11_ContactAndAlignment.md](11_ContactAndAlignment.md);
- durante a aproximação, o alvo obrigou a refazer o plano mais de oito vezes. Ver [13_StateMachineAndCancellation.md](13_StateMachineAndCancellation.md).

## Conferência durante a ida e o contato

O caminho é conferido de novo `Clearance.RecheckRate` vezes por segundo (12), só no trecho que falta. São precisas duas conferências seguidas com obstáculo para desistir. Os volumes usam 80% do raio, para o balanço do corpo não derrubar um alcance que passava rente. Os dedos não entram nessa conferência.

Depois que a mão chega, a conferência continua, mas só com o braço e o antebraço. Eles são conferidos na postura que a solução em vigor pede, a partir de onde o corpo está, e não na pose medida. A mão não conta: ela encosta justamente no que a conferência chamaria de obstáculo. O que surge no lugar do braço encerra a interação com `ArmObstructed`.

Quem desiste recolhe a mão. O sistema não procura outro caminho no meio do gesto.

## Recolhimento

A volta tem um caminho próprio (`MakeRetractPath`). Não é a ida ao contrário.

| Aspecto | Ida | Volta |
|---|---|---|
| Curvatura | Para cima e para fora | Para baixo, com metade do afastamento, e junto ao corpo |
| Contato com a superfície | Chega pela normal | Sai primeiro pela normal |
| Referencial do alvo | Mundo | Corpo |
| Pico de velocidade do avanço | 40% | 50%, partindo do contato |

Num tampo horizontal, a mão também passa por cima da borda antes de descer. A altura inteira é menor que na ida: 0,24 da altura do punho em repouso, com a mesma redução nos tampos altos. Há três formas de fazer isso:

| Volta | Quanto se ergue | Quando desce |
|---|---|---|
| Direta | 70% da altura inteira (`DirectReturnLift`) | Enquanto recua |
| Por cima da borda, pela frente | A altura inteira | Junto ao corpo, ainda a 20% do braço à frente do ombro (`ReturnClearance`) |
| Por cima da borda, com recuo | A altura inteira | Só depois de recuar o que os dedos pedem, até 26 cm, mesmo que passe para trás do ombro |

A direta se ergue mais que a ida direta porque os dedos vêm atrás do punho e já pendem ao passar pela quina. Fora de um tampo, a direta e a com recuo são iguais.

Com a mão atrás do ombro e perto dele, o cotovelo só cabe levantado. Por isso o recuo fica para quando nada mais passa. Antes de existir a volta pela frente, quem soltava um corrimão erguia o cotovelo até 4 cm abaixo do ombro, como uma marionete. Agora ele fica 20 cm abaixo, como na ida.

Os afastamentos do ombro, do tronco e da cabeça valem também na volta, com uma diferença: a mão que passaria perto do ombro desvia só para a frente. Desviada para o lado, como na ida, ela abria o braço quase esticado, porque quem se inclina ainda está com o ombro à frente quando a solta. Numa varredura de 540 posições de soltura perto do corpo, a volta pela frente se abria mais de 12 cm em 71 delas, até 43 cm; agora, em nenhuma. O desvio para o lado só volta quando a mão já está para fora do ombro: começa a 29% do braço (`AsideStart`) e é inteiro a 39% (`AsideFull`).

Se o ponto não declara normal, a mão primeiro recua na horizontal, em direção ao ombro, porque o alvo pode estar no fundo de um vão.

A troca de referencial importa para quem sai andando. O braço volta com o corpo, em vez de ficar preso ao objeto, e acompanha o ombro da animação. Quem sai correndo ou pula leva o tronco para longe dos próprios pés, e a mão vai junto.

Interrompida no meio, a mão ainda está fora da reta, pelo caminho da ida. Ela passa ao caminho da volta com a posição e a velocidade que tinha. A diferença entre os dois se apaga por uma mola crítica: sobram menos de 2% dela depois de 40% do tempo de volta.

### Por onde voltar

Antes de a mão voltar, os caminhos são conferidos contra o mundo, com os raios inteiros e os dedos esticados (`PlanReturn`). Numa volta que começa no meio, conta só o trecho que a mão já percorreu. São quatro, nesta ordem: a volta direta, a por cima da borda pela frente, o caminho da ida e a por cima da borda com recuo. As duas primeiras não erguem o cotovelo.

A mão de verdade passa até uns 3 cm abaixo da prevista na volta, porque o tronco se ergue depois dela. Por isso os três primeiros são conferidos 4 cm mais baixos (`ReturnSag`): um caminho rente à borda não conta como livre.

| O que a conferência encontra | A mão volta por |
|---|---|
| Algum está livre | O primeiro livre. Os seguintes não são conferidos |
| Nenhum livre, mas em algum só os dedos raspam | O primeiro em que só eles raspam |
| Todos obstruídos | Por cima da borda com recuo, que é o que menos entra nela |

No fundo de um nicho, sai-se por onde se entrou. Uma volta urgente não é conferida: vai sempre por cima da borda, com recuo. Depois de começar, nenhuma volta é conferida de novo.

### Quanto dura

| Como terminou | Duração da volta |
|---|---|
| Concluída | Duração da ida × `RetractScale` (0,9 no *Realistic*, 0,8 no *Responsive*) |
| Cancelada ou falhou | A mesma conta, até no máximo `CancelTime` (0,45 s e 0,28 s) |
| Urgente | `UrgentCancelTime` (0,24 s e 0,12 s), ou o tempo de percorrer o que falta da curva à média de 260 cm/s, o que for maior |

As duas primeiras nunca ficam abaixo de 0,15 s. São urgentes a queda, o pulo, a saída do jogador que já corria em *sprint* ou acima de 420 cm/s, `Interrupt` e a saída do personagem do jogo. Um braço que já voltava e é apressado por `Interrupt` não passa a demorar mais: vale o tempo que faltava, com o mínimo de 0,15 s.

Se outro sistema toma o braço, não há recolhimento: o braço é solto na hora, com a transição de `UrgentCancelTime`.

Os 260 cm/s são a velocidade média da volta, e não o pico. Existem porque um braço estendido, voltando só no tempo do perfil, pareceria um chicote.

Só há um alcance por vez. `BeginReach` recusa outro enquanto o braço está em uso, inclusive na volta. Um novo pedido de interação feito durante a volta espera o braço terminar. Se ele não termina em 2 s, o pedido é descartado, e `OnInteractionFailed` avisa com `Refused` e `HandBusy`. As causas de cancelamento estão em [13_StateMachineAndCancellation.md](13_StateMachineAndCancellation.md).

## O que foi medido

Bateria final, versão 07acacd: relógio sintético de 60 quadros por segundo, locomoção *Realistic* e três execuções de cada teste, salvo indicação. *Realistic* e *Responsive*, na tabela, são estilos de alcance.

| Medida | Valor |
|---|---|
| Duração da ida, por distância e perfil | De `Preparing` ao contato, no *Realistic*: 0,88 s a 30 cm, 1,03 s a 45 cm e 1,12 s a 60 cm (HM_115). Só a mão: 0,72, 0,82 e 0,90 s. No *Responsive*, 0,58 s a 45 cm (HM_113); 30 e 60 cm não foram medidos |
| Pico de velocidade da mão | No *Realistic*, 157 cm/s na ida e 158 na volta, na mediana; 213 e 218 no máximo (345 toques concluídos, sem HM_103 e HM_105). No *Responsive*, 241 e 279 na mediana (6 toques). Quem desiste pulando ou andando chega a 489 cm/s na volta, e a 629 com a locomoção *Responsive* |
| Instante do pico | 33% do tempo entre a partida da mão e o contato, na ida (de 26 a 47%), e 55% da volta (de 36 a 69%), na mediana dos mesmos 345 toques. O [relatório](PHASE_3_COMPLETION_REPORT.md) dá 36% porque conta só os toques no lugar, o punho em relação à pelve e o tempo desde que ele andou 1 cm |
| Diferença entre o caminho previsto e o percorrido | Não medido: os testes não gravam o caminho previsto |
| Tempo do cancelamento até o corpo livre | 0,70 a 0,72 s no comum e 0,25 s no urgente, até `IsBusy` falso. O controle corporal sai 0,07 s depois. Um pulo com a mão já no alvo leva 0,33 s. Quem estava parado e arranca em *sprint* tem a volta comum, de 0,70 s (HM_106). O motivo está em [13_StateMachineAndCancellation.md](13_StateMachineAndCancellation.md) |

O pico medido não cai nos 40% e 50% do avanço. O punho é medido em relação à pelve, e a conta inclui o desvio da curva e o movimento do tronco. O peso de cada um não foi separado.

Os testes são HM_103 (alvo em movimento), HM_104 a HM_106 (cancelar em cada etapa, sair andando, pulo, *sprint* e queda), HM_107 (alvo que some, foge ou é destruído), HM_113 (os dois estilos) e HM_119 (placa no lugar do antebraço, personagem que renasce e estilo trocado no meio). As contas são testadas em `HumanMotion.Core.ReachMotion`.

No laboratório, a vista "essencial" da tecla **,** desenha o caminho previsto da ida em ciano e o percorrido em violeta. As estações `Reach.Moving.5`, `.15`, `.30`, `.60` e `.Circle` têm alvos em movimento.

## Limites

- **A curva da ida é uma só por alcance.** O caminho não é refeito no meio se algo aparece. O alcance é interrompido.
- **A volta é escolhida uma vez.** Só há quatro caminhos possíveis: a direta, a da ida e as duas que passam por cima da borda. Com os quatro obstruídos, a mão vai por cima da borda, com recuo, e pode atravessar o que estiver no caminho.
- **Não há variação entre repetições.** O mesmo alvo, do mesmo lugar, dá o mesmo gesto. A diferença vem só da animação de repouso.
- **Os dedos não têm trajetória.** Ficam como a animação os deixa. A escolha do caminho os supõe esticados.
- **Não há peso.** A mão nunca carrega nada, e o tempo não depende de uma carga.
- **A mão persegue o alvo de agora.** Não calcula onde ele estará quando ela chegar.
