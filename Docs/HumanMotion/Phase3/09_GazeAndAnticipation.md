# Olhar e antecipação

Ao tocar um objeto, uma pessoa olha para ele antes de mover a mão, e o tronco começa a ir antes do braço. O `UHMReachComponent` reproduz essa ordem com atrasos curtos entre as partes do corpo. Os valores estão no perfil de alcance, em `FHMReachTiming` e `FHMGazeSettings`.

## A ordem de partida

```mermaid
sequenceDiagram
    participant O as Olhar
    participant T as Tronco e pelve
    participant M as Mão
    Note over O,M: Preparing
    O->>O: começa a virar para o alvo
    T->>T: começa depois de TrunkDelay
    Note over O,M: Reaching
    M->>M: começa depois de HandDelay
    Note over T,M: tronco e mão terminam juntos
```

| Parte | Quando começa |
|---|---|
| Olhar | No início do alcance, ou antes dele, se houve aproximação |
| Tronco e pelve | Depois de (`GazeLead` − `TrunkLead`) × fator |
| Mão | Depois de `GazeLead` × fator |

O fator depende do esforço. Vai de 0,45 (`MinLeadScale`), num toque sem esforço, a 1, a partir de esforço 0,5. Um toque ao lado do corpo não pede preparação. Um alcance que dobra o corpo, sim.

Com os valores padrão, a conta dá:

| Perfil | `GazeLead` | `TrunkLead` | Tronco sai em | Mão sai em |
|---|---|---|---|---|
| *Realistic*, sem esforço | 0,20 s | 0,10 s | 0,045 s | 0,09 s |
| *Realistic*, esforço 0,5 ou mais | 0,20 s | 0,10 s | 0,10 s | 0,20 s |
| *Responsive*, sem esforço | 0,08 s | 0,05 s | 0,014 s | 0,036 s |
| *Responsive*, esforço 0,5 ou mais | 0,08 s | 0,05 s | 0,03 s | 0,08 s |

São resultados da fórmula, não medições em jogo. A etapa `Preparing` vai do início até a mão sair.

O tronco sai antes e termina junto com a mão. O tempo dele é o da mão mais a diferença entre as duas partidas. Se o tronco terminasse antes, o ombro pararia enquanto o braço ainda se estica.

O atraso não é arredondado para o quadro. O que passou dele já conta como movimento, e a partida não depende da taxa de quadros.

## Quando o olhar começa

| Situação | O olhar começa |
|---|---|
| Aproximação | A menos de 220 cm do alvo (`GazeDistance`). De mais longe, só travaria o pescoço durante a caminhada |
| Alinhamento | Sempre, se ainda não começou |
| Alcance sem aproximação | No início de `Preparing` |

Numa aproximação, o rosto já está no alvo muito antes de a mão sair. `GazeLead` só define a ordem quando o toque é feito do lugar.

O olhar parte da última direção medida do rosto, e não de frente. Ela é medida a cada quadro, também andando. O peso do olhar entra em `GazeLead` + 0,10 s.

Enquanto o olhar dura, o ponto é atualizado a cada quadro e acompanha um alvo que se move. Se o alvo passa de `Contact.MaxTargetSpeed` durante o alcance, o rosto fica voltado para onde ele estava.

## Como o rosto se vira

Duas molas críticas, uma para o lado e outra para cima e para baixo, levam a direção do rosto até o alvo.

| Propriedade de `FHMGazeSettings` | *Realistic* | *Responsive* | Efeito |
|---|---|---|---|
| `Weight` | 0,85 | 0,85 | Quanto do giro necessário a cabeça faz |
| `Frequency` | 9 rad/s | 13 rad/s | Rapidez da mola |
| `MaxSpeed` | 240 °/s | 340 °/s | Teto da velocidade da direção pedida ao rosto |
| `MaxYaw` | 62° | 62° | Limite para os lados |
| `MaxPitchUp` | 38° | 38° | Limite para cima |
| `MaxPitchDown` | 48° | 48° | Limite para baixo |

Com peso 0,85, o rosto não crava no alvo: resta um pouco da animação.

O alvo do olhar é mantido na distância real. Quando o tronco se inclina e leva a cabeça para a frente, o rosto continua apontado para o objeto. Com uma direção fixa, passaria a apontar para o lado dele.

## Limites por parte do corpo

| Parte | Limite | Observação |
|---|---|---|
| Olhos | Não se movem | Nenhum osso ou curva dos olhos é controlado. O olhar é a direção do rosto |
| Pescoço e cabeça | `MaxYaw`, `MaxPitchUp` e `MaxPitchDown`, em relação ao tórax | São um limite só, para os dois juntos. O pescoço faz 40% do giro (`NeckShare`) e a cabeça, 60% |
| Tronco | Não gira por causa do olhar | Gira pelo alcance, dentro de `MaxTwist`, `MaxForwardLean`, `MaxBackwardLean` e `MaxSideLean` |

O limite é contado a partir do tórax, onde quer que o tronco o tenha posto. Um tronco que já girou para o alvo dá ao rosto mais alcance em relação aos pés.

Um alvo além do limite não solta o olhar. O rosto para no limite, do lado do alvo.

A mola persegue o alvo até 30° além de `MaxYaw` (`GazeSlack`), contados da frente do corpo. A sobra é para o tórax que ainda vai virar. Quem prende o rosto ao limite em relação ao tórax é o nó de pose.

Um alvo que passa pelas costas não leva o rosto de um ombro ao outro. Enquanto está a menos de 40° do ponto bem atrás do corpo (`GazeBehind`), o rosto fica do lado para onde já olhava. Quando o alvo sai dessa faixa pelo outro lado, a cabeça dá a volta pela frente.

A cabeça também não acompanha toda a inclinação lateral do tórax. Ela se apruma em 70% (`GazeUprightShare`), como faz quem se inclina para o lado e mantém o horizonte.

## Quando o olhar solta

| Situação | O que acontece |
|---|---|
| Contato e permanência | O rosto continua no alvo |
| Interação concluída, cancelada ou que falhou | Começa a soltar junto com a mão e leva 0,8 da duração da volta mais `RecoveryTime` |
| Cancelamento urgente (queda, salto, *sprint* já em curso, mais de 420 cm/s ou `Interrupt`) | Solta no tempo da mão, sem `RecoveryTime` |
| Fim durante a aproximação ou o alinhamento | Solta em `RecoveryTime`, ou em `UrgentCancelTime` se for urgente |
| Outro sistema toma o braço | Solta em `UrgentCancelTime` |

`RecoveryTime` é 0,25 s no *Realistic* e 0,15 s no *Responsive*. O tronco também leva esse tempo a mais que a mão para voltar, exceto na saída urgente. A etapa `Recovering` cobre o intervalo entre a mão e o tronco chegarem.

Enquanto o peso some, o rosto permanece na última direção, presa ao corpo. Quem sai andando não vira a cabeça para trás para manter o objeto à vista.

## Convivência com outros sistemas

O olhar é um pedido da região `Head`, com o rótulo "Olhar" e a prioridade `BodyPriority` do perfil. Se outro sistema já controla a cabeça com precedência, o alcance segue sem o olhar. O contato não depende dele.

Diante de um `Override`, o pedido espera na fila e assume quando o outro sai. Diante de um `Exclusive` de prioridade igual ou maior, ele é recusado. O pedido é repetido a cada 0,25 s (`GazeRetryTime`, no código) enquanto houver alvo, e o olhar entra na primeira tentativa depois de a cabeça ser solta. Cada recusa escreve uma linha no log.

A cabeça também é estabilizada pela mecânica corporal da fase 2. O olhar é aplicado depois e a substitui pelo peso.

## O que foi medido

Bateria final, versão 07acacd: relógio sintético de 60 quadros por segundo, locomoção *Realistic* e três execuções de cada teste, salvo indicação. *Realistic* e *Responsive*, na tabela, são estilos de alcance.

| Medida | Valor |
|---|---|
| Antecedência do olhar | 0,15 a 0,23 s no *Realistic*, com mediana de 0,22 s (288 toques sem aproximação), e 0,08 s no *Responsive* (3 toques de HM_113, também sem ela). É a duração de `Preparing`: vai do pedido do olhar à partida da mão. A etapa é gravada quadro a quadro, e por isso passa um pouco dos 0,20 s da conta. O instante em que a cabeça começa a girar não é gravado |
| Antecedência do tronco | Não é gravada pelos testes. Lida nos ossos, descontado o movimento que o corpo já tinha, nos toques no lugar que pedem 10° ou mais ao tronco: ele sai antes da mão em 168 de 168 no *Realistic* (mediana de 0,09 s) e em 40 de 49 no *Responsive*. A partida é contada a 10% do pico de velocidade |
| Ângulo entre o rosto e o alvo no contato | Não medido: os testes não gravam para onde o rosto aponta. O giro da cabeça sobre o peito, nos três eixos juntos, chegou a 70° |
| Velocidade máxima do rosto | 142 °/s na mediana e 353 °/s no máximo, em relação ao peito e da preparação ao fim da volta (456 pedidos). O pico do começo não foi separado |

A cabeça pode passar de `MaxSpeed`: esse teto vale para a direção pedida. O peso do olhar, que entra e sai aos poucos, e o giro do tórax também mudam o ângulo entre a cabeça e o peito. Os testes aceitam até 600 °/s.

No laboratório, a vista "corpo" da tecla **,** desenha para onde o rosto aponta na pose final e a linha até o alvo. A tecla **Q** troca o estilo de alcance, e **T** muda a velocidade do tempo, o que ajuda a ver a ordem de partida.

## Limites

- **Sem olhos.** Num alvo além do limite do pescoço, uma pessoa completaria o giro com os olhos. Aqui o rosto para no limite.
- **Sem limite próprio por vértebra.** Pescoço e cabeça dividem o giro em proporção fixa, qualquer que seja o ângulo.
- **O olhar não faz o corpo se virar.** Um alvo atrás do personagem não puxa o tronco. Quem decide virar o corpo é a escolha da posição, descrita em [05_ApproachAndStancePlanning.md](05_ApproachAndStancePlanning.md).
- **O olhar não confere a visão.** Se algo tapa o alvo durante a ação, o rosto continua voltado para ele. A visão só é conferida na escolha do alvo.
- **Não há olhar fora da interação.** Um alvo apenas selecionado não atrai o rosto.
