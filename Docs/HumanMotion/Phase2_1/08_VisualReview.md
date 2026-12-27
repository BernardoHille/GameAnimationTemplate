# Revisão visual da fase 2.1

Feita por agentes de IA, sobre quadros parados, em 26 e 27/12/2026. O proprietário ainda não viu os vídeos. Os números automáticos não substituem esta página: uma redução de deslizamento com postura pior é regressão.

## Método

O da fase 2, para que as notas se comparem:

1. Cada cena é gravada com a versão da fase 2 e com a versão final, nos mesmos comandos e com a mesma câmera.
2. Cada gravação vira uma pasta de quadros, a 30 por segundo, com o nome A ou B. O sorteio é outro para cada cena e cada revisor, e ele não sabe o que mudou.
3. Cada um dá nota de 1 a 10, diz qual prefere e aponta defeitos com o quadro em que aparecem.
4. O defeito é procurado na telemetria. O que se confirma é corrigido, e outro ciclo começa.

### Quem revisa

| Revisor | O que é | Situação |
|---|---|---|
| Agentes de IA | Comparam quadros parados. Não veem o movimento contínuo | Dois ciclos, três revisores em cada um, todos diferentes |
| O proprietário | A única revisão humana prevista | NOT TESTED até que ele veja os vídeos |

Nenhuma nota de IA é apresentada como opinião humana.

## Cenas

| Vídeo | Cena | O que olhar |
|---|---|---|
| 01 | Toques curtos, com a taxa de quadros na tela | Para entre um toque e outro? O corpo assenta sem tranco? |
| 02 | Inversão de 180° correndo e andando; virada de 90° | Qual pé segura; se o tronco se antecipa; se o pé raspa |
| 03 | Deslocamentos de 10 a 150 cm; para os lados, para trás e giro de 90° | Os passos têm o tamanho da distância? Os pés se juntam no fim sem deslizar? |
| 04 | Descida da escada, andando e correndo | A pelve cai a cada passo? O joelho recebe o peso, sem estalar? |
| 05 | *Realistic* e *Responsive*, no mesmo trajeto | Os dois continuam diferentes? |
| 06 | Pés de perto numa inversão e numa parada, a 0,25 | O pé solto dá um passo curto ou escorrega? |
| 22 | Limites conhecidos: mesa baixa, inversão e rampa | O que continua errado, mostrado de propósito |

## Resultado por ciclo

Média das notas dos três revisores, e o que cada um preferiu.

### Ciclo 1

| Cena | Fase 2 | Fase 2.1 | Preferido |
|---|---:|---:|---|
| Toques curtos | 4,7 | 6,2 | Fase 2.1, 3 de 3 |
| Inversão de 180° correndo | 7,5 | 7,5 | Empate, 3 de 3 |
| Inversão de 180° andando | 7,8 | 7,8 | Empate, 3 de 3 |
| Virada de 90° | 7,5 | 7,5 | Empate, 3 de 3 |
| Descida de escada andando | 6,2 | 5,5 | **Fase 2**, 3 de 3 |
| Descida de escada correndo | 5,8 | 5,3 | **Fase 2**, 3 de 3 |

A fase 2.1 tinha piorado a descida. Os três revisores viram a mesma coisa: o joelho estalava para a posição reta em um quadro, com o pé ainda no ar. A causa e a correção estão em [05_StairsAndGroundAdaptation.md](05_StairsAndGroundAdaptation.md#o-joelho-que-desce-não-estala).

### Ciclo 2: a descida, depois da correção

Três revisores novos, as mesmas perguntas.

| Cena | Fase 2 | Fase 2.1 | Preferido |
|---|---:|---:|---|
| Descida de escada andando | 6,2 | 6,8 | Fase 2.1 em 2, empate em 1 |
| Descida de escada correndo | 5,5 | 5,8 | Fase 2.1 em 2, fase 2 em 1 |

Ninguém apontou o joelho na versão nova. A vantagem é pequena, e com três revisores não passa de indício. O que se pode afirmar é que a piora do ciclo 1 sumiu.

### Deslocamentos precisos

Não existiam na fase 2. Têm nota, mas não comparação:

| Cena | Média | Defeitos apontados |
|---|---:|---|
| Deslocamentos à frente, de 10 a 150 cm | 4,2 | De 10 a 30 cm, um passo inteiro que depois se desfaz. O pé de apoio recua rente ao chão. No fim dos 150 cm, os dois pés ficam sem apoio por um instante |
| Para os lados, para trás e giro de 90° | 5,5 | As pernas cruzam em tesoura num passo lateral curto. Os dois pés se movem ao mesmo tempo para desfazer o cruzamento |

São as piores notas da fase. O personagem para no ponto pedido, mas o passo não tem o tamanho da distância.

## Defeitos apontados

| Defeito | Causa | Resposta |
|---|---|---|
| Joelho que estala na descida | O pé podia descer 26 cm atrás do degrau, e a perna batia no fim do curso | **Corrigido**: a descida desacelera perto da perna reta, e a pelve cede antes |
| Passo que se desfaz nos deslocamentos curtos | Não há animação de passo de 10 a 40 cm. A partida é a de uma passada inteira | Limitação de assets. Ver [04_MicroLocomotion.md](04_MicroLocomotion.md) |
| Nos toques curtos, o passo sai em dois quadros, e um pé escorrega ao parar | O mesmo: a parada mais curta disponível ainda é longa demais | Melhorou em relação à fase 2. O resto é limitação de assets |
| Um pé que se ajeita depois de parado | Vem das animações de parada. Aparece igual na fase 2 | Mantido |
| Na escada, a canela de trás sobe demais, e ele desce de dois em dois degraus | Não há animação de escada: é a caminhada no plano, com os pés ajustados | Limitação de assets |
| Correndo na escada, o pé faz a rolagem sem tocar o degrau | O mesmo. O pé só procura o piso até onde a perna alcança sem travar | Limitação de assets |

## Limite do método

- Quadros parados não mostram ritmo. Um movimento que hesita pode parecer correto em cada quadro.
- As notas da fase 2 não devem ser subtraídas das desta fase: os revisores e as cenas são outros.
- O vídeo 02 mostra 90 e 180°, os dois ângulos que têm animação. As viradas de 120 a 150°, onde ficam os piores números, precisam de uma cena própria ou da tabela de [03_PivotAndDirectionReversal.md](03_PivotAndDirectionReversal.md) ao lado.
