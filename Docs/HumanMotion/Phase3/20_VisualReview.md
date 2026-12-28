# Revisão visual

Um número bom não garante um movimento bom. Cada versão candidata foi gravada, olhada quadro a quadro, corrigida e gravada de novo. Aqui está o que se viu, o que mudou e o que ficou.

## Como foi feita

- **As cenas.** São 70, em `L_HM_AnimationLab`: 14 de locomoção e 56 de interação. O personagem é conduzido por Enhanced Input, com passo de tempo fixo. Os alvos são pedidos pelas mesmas funções que as teclas chamam.
- **As câmeras.** De lado, de frente, em três quartos, por cima e por trás, mais planos próximos da mão, dos pés e da pelve. Nos planos próximos há câmera lenta.
- **Os revisores.** Agentes de IA que recebem as gravações, montam folhas de quadros e abrem os quadros que quiserem. Cada defeito precisa do número dos quadros e do que se vê neles. Quem implementou não dá o veredito.
- **O veredito.** *Natural*, *aceitável* (só defeitos leves, ou um médio que não estraga a ação) ou *defeito*.

**Limite do método.** Os revisores comparam quadros parados. Não jogam, não sentem o ritmo e não substituem uma pessoa. **A avaliação humana é a do proprietário, no laboratório, e ainda não foi feita.**

Diferente da fase 2, a comparação não foi às cegas: não existe um "original" que alcance alvos. Para a locomoção, o antes e o depois estão nos vídeos.

## Ciclo 1: primeiros toques

Uma olhada do próprio autor, com a primeira versão que tocava um alvo: mesa a 15 cm da borda, dez alturas e oito direções. Não houve veredito por cena.

| Defeito visto | Causa | Resposta |
|---|---|---|
| Fica esperando diante do alvo e não começa | O alinhamento exigia corpo e cápsula na mesma direção. O template deixa o corpo parado torcido até certo ângulo | Basta o corpo parar de girar |
| Cotovelo dá uma volta com o tronco muito inclinado | O ombro ultrapassa a mão, e a dobra troca de lado | A dobra é um ângulo em volta da linha ombro-mão, e gira sempre pelo mesmo lado |
| Pés giram no lugar no meio do alcance | O corpo ainda trocava da animação de virada para a de repouso | Durante o alcance, a sola fica onde pousou |
| A cabeça encosta no cenário ao se inclinar | Ninguém a conferia | É conferida no planejamento, e a posição é trocada |
| O pé esquerdo sobe na mesa ao lado, a 80 cm do chão | O template procura o piso a partir de 75 cm acima do pé | Nos dois perfis novos, a partir de 50 cm |

## Ciclo 2: as 70 cenas

Cinco revisores, cada um com um grupo de cenas. Resultado: 15 naturais, 31 aceitáveis e 24 com defeito.

| Grupo | Cenas | Natural | Aceitável | Defeito |
|---|---:|---:|---:|---:|
| Locomoção | 13 | 3 | 4 | 6 |
| Mesa, alturas e mãos | 16 | 5 | 7 | 4 |
| Distâncias, lados e aproximação | 17 | 2 | 6 | 9 |
| Obstáculos, seleção, alvos móveis e cancelamento | 15 | 3 | 10 | 2 |
| Cenas naturais e visualização | 9 | 2 | 4 | 3 |
| **Total** | 70 | 15 | 31 | 24 |

Os defeitos do movimento, e o que se fez com cada um:

| Defeito | Onde | Causa | Resposta |
|---|---|---|---|
| Cotovelo em asa: sobe para o lado até quase a altura do ombro | dist60 a dist300, movel30, circulo_movel, estreito, coluna, estilos_toque, espacial_aprox | O caminho que sobe a altura inteira antes de avançar era usado mesmo sem borda no caminho | O caminho natural sobe 40% da altura enquanto avança. O outro só entra quando a conferência do mundo o exige |
| Braçada até a prateleira, com a mão passando por trás da cabeça | prateleira, natural_b | O recuo que abre lugar para os dedos valia também para alvos à altura do ombro | O recuo desaparece perto dessa altura, e a mão passa à frente do ombro |
| O corpo atravessa o pedestal, e a cabeça estala de um lado ao outro | lado180, ladoL135 | A posição escolhida ficava do outro lado do alvo, e o suporte dele não tem colisão que a conferência veja. O olhar seguia pelo lado mais curto, e trocava de ombro quando o alvo passava pelas costas | Um trajeto que passa por onde o alvo está é recusado, e virar no lugar custa menos que dar a volta. O olhar volta pela frente |
| O toque na lata e no interruptor não acontece | natural_a, natural_b | Erro do roteiro da gravação, e não do personagem: o pedido seguinte chegava no instante em que ele ia tocar | Cada pedido espera o fim do toque anterior |
| Parado, um pé flutua acima do degrau | para_escada | O nó só baixava o pé 10 cm, e o degrau estava 18 cm abaixo | O limite passou a 26 cm |
| Calcanhar enterrado no degrau de cima, ponta no ar | desce_andando, desce_correndo | Entre 9 e 12 cm sobre a quina, sair dela e subir nela se misturavam | Uma coisa ou outra, com histerese. Ver [Fase 2.1, 05](../Phase2_1/05_StairsAndGroundAdaptation.md) |
| O pé de apoio recua ao parar | dist60 a dist300, aprox100, coluna | A animação de parada termina uma passada que a distância não comporta | Mantido: falta animação de passo curto. Ver [Fase 2.1, 04](../Phase2_1/04_MicroLocomotion.md) |
| Desvio da mão para o lado oposto ao do alvo | mao_direita, mao_esquerda | O mesmo caminho que subia antes de avançar | Com o caminho natural, não se vê mais |
| Giro brusco do punho na volta | perto_parede, alto130 | O giro pedido passava de meia volta enquanto o antebraço descia, e a mão trocava de lado | O giro segue sempre pelo mesmo lado |
| Mão que atravessa o balcão ou a mureta ao andar | natural_a, estreito | É o balanço dos braços da animação de caminhada, que não conhece o cenário | Mantido: ver [21_KnownLimitations.md](21_KnownLimitations.md) |
| Pés que trocam de lugar rente ao chão em passos de 10 a 30 cm | toques, micro, micro_lados, pes_baixo | Não há animação de passo curto no conjunto do template | Mantido: ver [Fase 2.1, 04](../Phase2_1/04_MicroLocomotion.md) |
| Tornozelo dobrado além do possível, com o pé plano | alto20 | O agachamento é só da pelve: os calcanhares não se erguem | Mantido neste ciclo, e corrigido no seguinte |
| Dedos esticados que entram na borda de um disco fino | mao_direita, mao_esquerda | Os dedos não se dobram: estão fora do escopo | Mantido, e documentado |

Cerca de um terço das observações era de enquadramento: placa na frente, corpo que tapa a mão, pé cortado. As câmeras dessas cenas foram trocadas, porque o que não se vê não foi revisado.

## Entre o ciclo 2 e o 3

As correções foram regravadas em lotes pequenos e olhadas pelo autor. Dois defeitos novos apareceram assim:

| Defeito | Causa | Resposta |
|---|---|---|
| Joelho alto e pé dentro da estante, no passo curto diante dela | A tábua de baixo, a 40 cm do chão, era lida como um degrau | Um desnível de mais de 26 cm com um vão embaixo é uma tábua |
| Na volta, a mão raspa na quina do pedestal | O tronco se ergue depois da mão, e ela passa 3 cm abaixo do previsto | O caminho da volta é conferido 4 cm mais baixo |

## Ciclo 3: depois das correções

As 70 cenas foram regravadas, e outros revisores as viram. Cada um recebeu também a lista de defeitos do ciclo 2, mas só depois de dar o próprio veredito.

| Grupo | Cenas | Natural | Aceitável | Defeito |
|---|---:|---:|---:|---:|
| Locomoção | 13 | 6 | 5 | 2 |
| Mesa, alturas e mãos | 16 | 2 | 13 | 1 |
| Distâncias, lados e aproximação | 17 | 4 | 7 | 6 |
| Obstáculos, seleção, alvos móveis e cancelamento | 15 | 10 | 5 | 0 |
| Cenas naturais e visualização | 9 | 4 | 4 | 1 |
| **Total** | 70 | 26 | 34 | 10 |

De 24 cenas com defeito para 10. Três das dez tinham a mesma causa, que ainda dava para corrigir: agachado para um alvo baixo, o tornozelo dobrava mais do que o de uma pessoa, porque o pé ficava inteiro no chão. Agora o calcanhar sobe e a bola do pé fica no lugar. Algumas câmeras também foram trocadas.

### Segunda passada

Quinze cenas regravadas depois disso, com dois revisores que não sabiam o que tinha mudado:

| Cena | Antes | Depois | Por quê |
|---|---|---|---|
| alto40, peso_baixo, pes_baixo | defeito | natural | O calcanhar sobe |
| alto60, mao_livre | aceitável | natural | |
| dist300, coluna | defeito | aceitável | O passo longo demais na parada continua, mas a câmera nova mostra a ação |
| alto20, estreito, selecao, sai_andando | aceitável | aceitável | |
| aprox200 | defeito | defeito | O pé atravessa o bloco na parada. **Corrigido em seguida**, ver abaixo |
| natural_b | defeito | defeito | A câmera nova mostra os quatro toques, e mostrou também a mão que atravessa a estante e o corrimão |
| prateleira | aceitável | defeito | O mesmo balanço de braço, visível com a câmera nova |
| espacial_aprox | aceitável | defeito | Passada a mais na chegada, visível com a câmera nova |

Com essas quinze no lugar das primeiras, o total fica em 31 naturais, 32 aceitáveis e 7 com defeito. Duas cenas pioraram porque passaram a mostrar o que antes a câmera escondia.

### O que veio depois

| Defeito | Causa | Resposta |
|---|---|---|
| O pé atravessa o bloco, ou entra na parede do interruptor, ao parar | A busca do piso parte de cima e não vê uma parede alta | Um traço na altura da ponta do pé encurta o passo. Ver [Fase 2.1, 05](../Phase2_1/05_StairsAndGroundAdaptation.md) |

O autor conferiu essa correção quadro a quadro em aprox200 e natural_b.

## Ciclo 4: a versão candidata, por quem não a conhecia

Com a bateria do alcance já em 99 de 99, tudo foi gravado de novo em 1920x1080 e 60 quadros por segundo. Sete revisores novos viram as cenas sem saber dos ciclos anteriores nem do que tinha mudado. Três compararam às cegas a locomoção com a da fase 2 (ver [Fase 2.1, 08](../Phase2_1/08_VisualReview.md)). Os outros quatro deram veredito a 59 cenas: 20 naturais, 36 aceitáveis e 3 com defeito.

Três defeitos tinham conserto, e nenhum critério dos testes os media. O do braço que se abre apareceu depois, quando outros dois revisores conferiram os primeiros consertos:

| Defeito visto | Onde | Causa | Resposta |
|---|---|---|---|
| O joelho trava reto ao descer | desce_andando, desce_correndo | A perna ia até o fim do curso atrás do degrau de baixo | A descida desacelera perto da perna reta. Ver [Fase 2.1, 05](../Phase2_1/05_StairsAndGroundAdaptation.md) |
| O cotovelo sobe até o ombro ao soltar o corrimão | natural_b | O recuo levava a mão para trás do ombro, onde o cotovelo só cabe levantado | Volta por cima da borda sem recuar. Ver [10_HandTrajectory.md](10_HandTrajectory.md) |
| O braço se abre para o lado ao soltar | movel30 | A mão desviava do próprio ombro para o lado | Na volta, desvia para a frente |
| Parado na escada, o pé salta e volta ao mesmo degrau | para_escada | A trava do template prende o pé um degrau acima, e a correção vinha com atraso | A elevação cede no mesmo quadro |

### A conferência do que mudou

As gravações antes e depois foram comparadas quadro a quadro, e doze cenas eram diferentes. Dois revisores novos viram as doze, sem saber o que tinha sido corrigido. Onde discordaram, vale aqui o veredito mais severo.

| Cena | Ciclo 4 | Versão final | O que ainda se vê |
|---|---|---|---|
| movel5, movel60 | natural | natural | |
| movel30 | natural | natural | A conferência intermediária a rebaixou para aceitável, pelo braço que se abria ao soltar. Corrigido |
| estreito | aceitável | natural | A mureta esconde os pés |
| para_escada | defeito | aceitável | O pé que desceu volta ao degrau de cima para parar, e o calcanhar encosta no espelho |
| natural_a | aceitável | aceitável | Meia parada no caminho; a mão roça o balcão no balanço |
| aprox100, prateleira | aceitável e natural | aceitável | O pé de apoio escorrega cerca de um palmo na chegada |
| perto_parede | aceitável | aceitável | Cotovelo aberto, a poucos centímetros da parede |
| mesa15, circulo_movel | aceitável | aceitável | Tronco inclinado mais do que uma pessoa inclinaria |
| natural_b | defeito | defeito | As mãos atravessam o corrimão no balanço da caminhada |

Com essas doze no lugar das primeiras, o total das 59 fica em **20 naturais, 37 aceitáveis e 2 com defeito**: natural_b e aprox200, em que os dois pés ficam sem apoio na última passada. As duas vêm das animações de caminhada, e não do alcance.

### O que fica

| Defeito | Cenas | Situação |
|---|---|---|
| Passos de poucos centímetros com uma passada inteira, e o pé de apoio que desliza | micro, micro_lados | Falta animação de passo curto |
| Passo longo demais na parada, com um pé que volta para trás | aprox100, espacial_aprox, prateleira, natural_b e, mais leve, dist90, dist300 e coluna | Falta animação de parada em distâncias curtas |
| A mão atravessa a estante, o corrimão ou o balcão no balanço da caminhada | prateleira, natural_a, natural_b | O balanço dos braços não conhece o cenário |
| O pé de apoio fica no ar por alguns quadros ao descer, e volta um degrau para parar | desce_andando, desce_correndo, para_escada | Falta animação de escada |
| Cotovelo aberto perto de uma parede ou num alvo alto | perto_parede, alto130 | É o desvio que cabe ali |

## Como repetir

O laboratório grava qualquer cena à mão: a tecla **P** liga e desliga a sequência de imagens, **V** troca a câmera e **T** muda a velocidade do tempo. As imagens ficam em `Saved/HumanMotion/Videos`, numa pasta por gravação.
