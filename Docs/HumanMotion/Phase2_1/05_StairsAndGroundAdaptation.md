# Escadas, rampas e adaptação ao piso

A fase 2 mediu a escada só andando. Na descida, os revisores preferiram o original, por meio ponto. Esta fase mede a escada correndo, em sprint, em diagonal, com paradas e meias-voltas, e acrescenta degraus de 10 e 25 cm e uma rampa de 30°.

**Não há animação de escada no template.** O personagem sobe e desce com a passada do piso plano, e os pés e a pelve são corrigidos por cima. O que depende do ritmo da passada não se resolve aqui.

## O que mudou

### De onde parte a busca do piso

O Foot Placement do template procura o piso a partir de 75 cm acima do pé, e aceita o que encontrar abaixo disso. O personagem, porém, só sobe degraus de até 45 cm. Ao lado de uma mesa de 80 cm, um pé erguido na passada tinha a busca começando acima do tampo: **o pé subia na mesa**.

O defeito existe no original. Apareceu em HM_118, da fase 3, com o personagem ao lado de um móvel.

| | Original | *Realistic* e *Responsive* |
|---|---:|---:|
| Início da busca, acima do pé | 75 cm | **50 cm** |
| Maior degrau que a cápsula sobe | 45 cm | 45 cm |

Partindo de dentro do móvel, a busca o ignora, e vale o piso. Os 50 cm ainda cobrem qualquer degrau que o personagem consiga subir, com 5 cm de folga. O perfil *Original* não foi tocado: nele o pé ainda sobe na mesa.

Um tampo entre 45 e 50 cm acima do pé ainda pode ser confundido com um degrau.

### Uma tábua não é um degrau

Os números acima são da busca do template. A do nó de pose próprio é outra, e tinha um engano parecido: a tábua de baixo de uma estante, a 40 cm do chão, era lida como um degrau de 40 cm. No passo curto diante da estante, o joelho subia e o pé entrava nela.

Agora, um desnível de mais de 26 cm só é um degrau se for maciço (`IsOverhang`, em `HMLocomotionComponent.cpp`). A busca parte de 8 cm abaixo da superfície e desce 15 cm. Se não encontra nada, há um vão, e o pé fica no piso em que está. Degraus de até 26 cm nunca são conferidos.

Um degrau de mais de 26 cm também passa a contar como tábua se for vazado, ou se a colisão dele for a própria malha, sem volume. No laboratório, os degraus vão de 10 a 25 cm.

### O pé para diante de uma parede

A cápsula para a uns 30 cm de uma parede, mas a última passada da animação leva o pé mais longe. Ao parar diante de um pedestal, a ponta do pé o atravessava por quatro quadros, a 30 por segundo, e voltava rente ao chão. A busca do piso não via o pedestal: ela parte de 68 cm acima do piso, já dentro dele.

Agora, quando há algo a menos de 90 cm do corpo, um traço horizontal vai do corpo até a ponta do pé, na altura dela (`GetWallOverlap`, em `HMLocomotionComponent.cpp`). O que passaria da primeira face é descontado do passo, com 1 cm de folga e até 35 cm. O joelho dobra mais, e o pé pousa rente ao obstáculo.

A lateral de um degrau não é parede: se há um topo até 45 cm acima do ponto atingido, quem cuida do pé é a altura do piso. Nos 11 testes de escada e rampa, os números antes e depois desta mudança saíram iguais.

O corpo, as mãos e os braços continuam sem essa conferência durante a caminhada.

### O pé alcança o degrau de baixo

Parado na beira de um degrau, um dos pés tem o piso até 25 cm abaixo da cápsula. O nó só o baixava 10 cm, e ele ficava no ar. O limite (`MaxReach`) passou a 26 cm nos dois perfis. No *Responsive* ainda sobra um caso, descrito em [Resultado](#resultado).

### O joelho que desce não estala

Com 26 cm de alcance, um pé que ainda procura o degrau de baixo leva a perna até o fim do curso. Perto da perna reta, o último centímetro sozinho vale quase vinte graus de joelho. Descendo, a perna batia no limite e ficava rígida, com a sola ainda no ar. Na revisão cega, os três avaliadores preferiram a fase 2 nas duas cenas de descida por causa disso.

Duas mudanças, nos dois perfis:

| O que mudou | Antes | Agora |
|---|---|---|
| Extensão da perna em que a pelve começa a ceder (`DropReach`) | 98% | 96,5% |
| Descida do pé perto da perna reta (`GetReachableDescent`) | Até o limite, sem freio | Desacelera a partir de 95% do comprimento e para em 98,5% |

O pé que a animação já deixou mais esticado do que isso fica onde está: o limite nunca ergue um pé. O preço é o pé chegar ao degrau um pouco mais tarde.

### O pé solto é erguido

As correções da trava e da mola, descritas em [03_PivotAndDirectionReversal.md](03_PivotAndDirectionReversal.md), também agem em degraus e rampas. A rigidez da pelve continua em 170, como na fase 2, porque baixar mais aumentava o deslizamento.

### O pé que volta a apoiar não salta

Quem para na escada acerta os pés uma última vez. Ao fim desse passo, a trava do template prende de novo o pé na altura do corpo, que ali está um degrau acima, e a pose sobe quase 17 cm em 0,2 s. O nó trazia o pé de volta pela mola da descida, que é lenta de propósito: ele saltava 11 cm no ar e levava um terço de segundo para pousar no mesmo lugar. Foi a conferência independente das cenas que o viu.

A elevação já cedia quando a pose erguia sozinha um pé apoiado que estava acima do piso. Agora ela cede também quando o piso está abaixo (`GetYieldedLift`), e nunca passa dele. Na mesma parada, a bola do pé oscila 0,7 cm.

### O pé sobre a quina

Com o pé apoiado, ou o corpo parado, só a ponta ou só o calcanhar pode ficar sobre a quina de um degrau. Há duas saídas: o pé anda até sair dela, ou sobe no degrau. Na fase 2, entre 9 e 12 cm, as duas se misturavam, e o pé parava no ar, a meia altura.

Agora é uma coisa ou outra (`GetFootAdjustment`, em `HMBodyMechanicsSolver.cpp`):

| Quanto do pé está sobre a quina | O que o pé faz |
|---|---|
| Até 10 cm (`MaxSlideStart`) | Sai da quina andando, com a sola no chão |
| De 10 a 13 cm (`MaxSlide`) | Continua a sair, se já estava saindo. Senão, sobe |
| Mais de 13 cm | Está mesmo sobre o degrau, e sobe |

Os dois limites são diferentes para o pé não mudar de ideia a cada quadro. A conta é testada em `HumanMotion.Core.BodyMechanics.FootAdjustment`.

## Resultado

Relógio sintético de 60 quadros por segundo. *Realistic*, antes:

<!-- tabela 05.1 -->

| Teste | Movimento | Situação | Deslizamento p95 (cm/s) | Por apoio, mediana (cm) | Deslizamento grave (cm) | Penetração p95 (cm) | Queda da pelve, pico (cm/s) |
|---|---|---|---:|---:|---:|---:|---:|
| HM_076 | Escada correndo | ressalva | 32,9 | 1,3 | 28,3 | 1,6 | 309 |
| HM_077 | Escada em sprint | aprovado | 28,0 | 1,1 | 33,1 | 1,7 | 350 |
| HM_078 | Paradas no meio da escada | ressalva | 13,5 | 1,5 | 9,0 | 7,5 | 164 |
| HM_079 | Meia-volta no meio da escada | ressalva | 23,7 | 1,4 | 17,3 | 1,5 | 270 |
| HM_080 | Escada em diagonal | aprovado | 15,8 | 2,1 | 8,3 | 1,3 | 170 |
| HM_081 | Rampa em sprint | aprovado | 17,4 | 0,8 | 1,0 | 2,3 | 252 |
| HM_082 | Meia-volta e parada na rampa | aprovado | 15,1 | 1,4 | 3,4 | 1,1 | 222 |
| HM_083 | Rampa em diagonal | aprovado | 23,9 | 2,2 | 11,1 | 1,0 | 141 |
| HM_084 | Rampa de 30 graus | ressalva | 54,0 | 4,8 | 108,8 | 1,0 | 240 |
| HM_085 | Escada de degraus altos | aprovado | 20,3 | 1,6 | 26,5 | 1,3 | 223 |
| HM_086 | Escada de degraus baixos | aprovado | 10,3 | 1,3 | 2,0 | 1,1 | 119 |

*Realistic*, depois:

<!-- tabela 05.2 -->

| Teste | Movimento | Situação | Deslizamento p95 (cm/s) | Por apoio, mediana (cm) | Deslizamento grave (cm) | Penetração p95 (cm) | Queda da pelve, pico (cm/s) |
|---|---|---|---:|---:|---:|---:|---:|
| HM_076 | Escada correndo | aprovado | 29,6 | 1,3 | 25,5 | 1,6 | 306 |
| HM_077 | Escada em sprint | aprovado | 28,1 | 1,1 | 32,8 | 1,7 | 346 |
| HM_078 | Paradas no meio da escada | ressalva | 13,5 | 1,5 | 9,0 | 7,5 | 168 |
| HM_079 | Meia-volta no meio da escada | aprovado | 22,0 | 1,4 | 15,1 | 1,5 | 280 |
| HM_080 | Escada em diagonal | aprovado | 15,8 | 2,1 | 8,3 | 1,3 | 200 |
| HM_081 | Rampa em sprint | aprovado | 17,4 | 0,8 | 1,0 | 2,3 | 252 |
| HM_082 | Meia-volta e parada na rampa | aprovado | 15,1 | 1,4 | 3,4 | 1,1 | 222 |
| HM_083 | Rampa em diagonal | aprovado | 23,6 | 2,1 | 11,1 | 0,9 | 141 |
| HM_084 | Rampa de 30 graus | ressalva | 54,9 | 4,8 | 111,2 | 1,0 | 240 |
| HM_085 | Escada de degraus altos | aprovado | 20,3 | 1,6 | 27,0 | 1,2 | 234 |
| HM_086 | Escada de degraus baixos | aprovado | 8,8 | 1,3 | 1,4 | 1,0 | 119 |

- **Queda da pelve, pico**: a maior velocidade de descida da pelve entre dois quadros. O teste olha a velocidade vertical nos dois sentidos, com limite de 300 cm/s andando, 600 correndo e 720 em sprint. HM_082 e HM_083 não a julgam.
- **Penetração p95**: quanto o pé entra no piso. O limite é 3 cm.
- **Por apoio**: mediana do pior pé. O limite é 3 cm.

No *Realistic*, nove dos onze testes são aprovados, e HM_078 e HM_084 ficam com ressalva. A queda da pelve não melhorou: foi de 170 para 200 cm/s em HM_080, de 270 para 280 em HM_079 e de 223 para 234 em HM_085. Nos outros, mudou menos de 5 cm/s. Os nove testes que a julgam seguem dentro do limite.

Quatro testes já estavam fora de algum limite antes das correções. Dois passaram a cumpri-lo, por pouco:

| Teste | Medida | Antes | Depois | Limite |
|---|---|---:|---:|---:|
| HM_076, escada correndo | Deslizamento p95 | 32,9 cm/s | 29,6 cm/s | 30 cm/s |
| HM_079, meia-volta no meio da escada | Arrasto por apoio, p95 | 7,6 cm | 5,7 cm | 6 cm |
| HM_078, paradas no meio da escada | Penetração p95 | 7,5 cm | 7,5 cm | 3 cm |
| HM_084, rampa de 30° | Deslizamento p95 | 54,0 cm/s | 54,9 cm/s | 30 cm/s |
| HM_084, rampa de 30° | Deslocamento por apoio | 4,8 cm | 4,8 cm | 3 cm |

Em HM_078 o personagem para e fica no degrau, sem escorregar. O que passa do limite é um pé só: na parada da descida, o esquerdo assenta no primeiro segundo e, daí até o fim dos 2,5 s, aparece de 7,2 a 7,6 cm abaixo do piso.

**É erro da medida, e não do pé.** Os dois pés estão no mesmo degrau, a 72 cm, com os ossos na mesma altura (no fim da parada, a diferença é menor que 0,1 cm), e o direito mede zero. A telemetria traça o piso num ponto só, sob a bola do pé, e estende a inclinação dele até o calcanhar. Nessa parada a bola do pé esquerdo está em cima do chanfro de meio centímetro da quina, inclinado cerca de 25°: 18 cm atrás, no calcanhar, essa inclinação vale os 7,4 cm. O traço foi refeito no editor, no mesmo ponto, e deu o chanfro. A métrica não foi mudada, para continuar comparável com a das fases anteriores; HM_078 segue com ressalva.

Para HM_084 nenhuma mudança foi feita. Na versão final, HM_078 e HM_084 continuam com ressalva no *Realistic*, com quase os mesmos valores.

**No *Responsive*, HM_084 é falha funcional**: na descida, a pelve chega a 309 cm/s, e o limite é 300. O original também passa dele, com 302. O teste também excede o deslizamento p95, com 54,0 cm/s, e o deslocamento por apoio, com 4,8 cm. HM_085 fica com ressalva no *Responsive*: deslizamento p95 de 72,8 cm/s e 4,0 cm por apoio. Os outros nove são aprovados, HM_078 entre eles.

Essa aprovação esconde um defeito. Na parada da descida de HM_078, no *Responsive*, o pé esquerdo encosta no degrau de baixo e depois sobe: com o corpo parado e contato 1, a sola fica de 9 a 11,3 cm acima do piso medido sob ela, de 1,2 s até o fim. Nenhum critério do teste acusa isso, e a causa não foi investigada. No *Original*, a sola fica de 18 a 20 cm acima; no *Realistic*, um pé faz o mesmo por 0,3 s enquanto assenta, com até 9,5 cm, e depois encosta.

### Rampa e escada andando, todas as configurações

Pico de queda da pelve (cm/s) / deslizamento grave (cm) / quadros em que um pé em apoio está com a sola alta (%). Na fase 2:

<!-- tabela 05.3 -->

| Teste | Movimento | `A_Original` | `C_Realistic` | `D_Responsive` |
|---|---|---:|---:|---:|
| HM_019 | Subir rampa de 15 graus | 80 / 13,3 / 0,0 | 137 / 0,0 / 0,0 | 115 / 0,5 / 0,0 |
| HM_022 | Subir escada | 80 / 5,0 / 0,1 | 74 / 1,1 / 2,8 | 80 / 3,3 / 3,1 |
| HM_023 | Descer escada | 231 / 24,1 / 13,4 | 162 / 5,8 / 14,2 | 205 / 23,5 / 9,6 |

Na versão final, com as referências de velocidade controlada:

<!-- tabela 05.4 -->

| Teste | Movimento | `A_Original` | `B_Disabled` | `C_Realistic` | `D_Responsive` | `E_RealisticFast` | `F_OriginalSlow` |
|---|---|---:|---:|---:|---:|---:|---:|
| HM_019 | Subir rampa de 15 graus | 80 / 13,3 / 0,0 | 80 / 13,3 / 0,0 | 137 / 0,0 / 0,0 | 115 / 0,5 / 0,0 | 85 / 0,6 / 0,0 | 97 / 22,7 / 0,1 |
| HM_022 | Subir escada | 80 / 5,0 / 0,1 | 80 / 5,0 / 0,1 | 74 / 1,1 / 2,9 | 80 / 3,3 / 3,1 | 81 / 0,0 / 4,1 | 72 / 14,3 / 0,0 |
| HM_023 | Descer escada | 231 / 24,1 / 13,4 | 231 / 24,1 / 13,4 | 167 / 5,1 / 12,1 | 246 / 23,2 / 8,1 | 202 / 16,9 / 13,4 | 164 / 14,1 / 12,4 |

O pico desta tabela é calculado entre quadros vizinhos do teste inteiro. A fase 2 publicou 223 e 157 cm/s para a descida, numa medição própria da revisão visual. A ordem é a mesma; os valores não devem ser misturados.

## Postura antes do deslizamento

Reduzir o deslizamento com uma postura pior conta como regressão. Por isso a escada só é dada como melhor se a **revisão visual** também disser, e não apenas a tabela. Ver [08_VisualReview.md](08_VisualReview.md).

O que se deve olhar:

- a pelve desce em rampa ou cai a cada passo?
- o joelho da frente dobra ao receber o peso?
- o corpo olha para os degraus ou segue reto como no plano?

## O que falta: animações

| Prioridade | Animação | Por quê |
|---|---|---|
| 1 | Descer escada andando, um degrau por passo, com partida e parada nos dois pés | É a única cena em que o original foi preferido na fase 2 |
| 2 | Subir escada andando, um degrau por passo, com partida e parada | O passo do plano vence mais de um degrau |
| 3 | Descer escada correndo | A pelve cai a 306 cm/s correndo (HM_076), contra 168 a 200 andando na mesma escada (HM_078, HM_079 e HM_080) |
| 4 | Parar no degrau, com um pé em cada nível | Hoje os dois pés acabam no mesmo degrau (HM_078) |

Duas poses de descida bastam para uma primeira melhora: o apoio do pé da frente com o joelho flexionado, e a passagem com o peso ainda na perna de trás. São **limitação de assets**.

## Testes

| Teste | O que cobre |
|---|---|
| HM_076, HM_077 | Escada de 18 cm, correndo e em sprint |
| HM_078 | Parada de 2,5 s no meio da escada, na descida, andando, e na subida, correndo |
| HM_079 | Meia-volta sobre os degraus |
| HM_080 | Escada em diagonal, a 20° do eixo |
| HM_081, HM_082, HM_083 | Rampa de 15° em sprint, com meia-volta e parada, e em diagonal |
| HM_084 | Rampa de 30° |
| HM_085, HM_086 | Degraus de 25 e de 10 cm |

O comando para repetir é o de [03_PivotAndDirectionReversal.md](03_PivotAndDirectionReversal.md): a mesma pasta cobre HM_051 a HM_086.

## Desligar

A busca de 50 cm e a trava dos pés saem com `hm.Locomotion.Feature FootStabilization 0`; a rigidez da pelve, com `hm.Locomotion.Feature PelvisAdjustment 0`. Os valores estão em `FLOOR_SEARCH` e `PELVIS_SPRING`, de `Tools/Unreal/build_locomotion.py`.
