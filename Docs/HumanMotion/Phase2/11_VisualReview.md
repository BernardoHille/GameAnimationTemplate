# Revisão visual

## Como foi feita

- As mesmas cenas gravadas com o personagem original e com o HumanMotion: mesmos comandos, mesmo ponto de partida, mesma câmera, mesma luz, passo de tempo fixo.
- Avaliação **às cegas**: revisores independentes recebem folhas de quadros rotuladas A e B, com a ordem sorteada em cada cena. Eles não sabem qual é qual, nem que um dos dois foi modificado.
- Cada revisor dá uma nota de 0 a 10 por cena, aponta defeitos pelo número do quadro e diz qual prefere.
- Quem implementou não vota.

**Limite do método.** Os revisores são agentes de IA que comparam quadros parados, não um público jogando. As notas servem para achar defeitos e comparar versões, não como medida absoluta de qualidade. A avaliação final é do proprietário, no laboratório.

As entradas são sintéticas, injetadas nas ações de Enhanced Input.

## Ciclo 1: artefatos e regressões

Três revisores, sete cenas, cada cena vista por um deles.

| Cena | Original | Realistic | Preferido |
|---|---:|---:|---|
| Corrida reta | 5,5 | 7,5 | Realistic |
| Caminhada reta | 6,5 | 7,5 | Realistic |
| Frenagem | 6 | 7 | Realistic |
| Sprint | 6 | 6,5 | Realistic |
| Descida de escada | 5,5 | 5,5 | Empate |
| Virada de 135° | 6,5 | 6 | Original |
| Círculo | 7,5 | 7 | Original |

O que foi apontado, e o que se fez:

| Defeito no Realistic | Causa | Resposta |
|---|---|---|
| Círculo: tronco quase em pé, inclinação pouco visível | O limite era 7°, e a pelve só se deslocava 0,35 cm por grau | Limite de 12° e 0,7 cm por grau |
| Partidas da caminhada e do sprint inclinam demais, cedo demais | As animações de partida já inclinam o corpo; o ajuste somava outra inclinação | A parcela longitudinal caiu a um quarto, com limite de 2° à frente |
| Escada: queda seca sobre a perna esticada | Um pé apoiado subia junto quando a trava do template já o tinha corrigido | A elevação cede na mesma medida |
| Virada de 135°: hesita agachado, com as pernas abertas, na segunda virada | A busca não recomeçava ao receber um comando novo durante a virada anterior | A busca recomeça do zero |
| Os pés saíam do quadro na virada e no círculo | Câmera: estava sem inclinação, o que só foi descoberto na gravação final | Mais distância. A inclinação foi corrigida nos vídeos entregues |
| Paradas da corrida e do sprint terminam com joelhos e tronco flexionados | Conteúdo da animação de parada, igual no original | Mantido. A postura já remove parte do excesso |

## Ciclo 2: parâmetros, continuidade e contato

Oito revisores, nove cenas. Cada cena foi vista por dois deles, com os rótulos A e B trocados entre um e outro. A nota é a média dos dois.

| Cena | Original | Realistic | Preferido |
|---|---:|---:|---|
| Virada de 135° | 6 | 7,3 | Realistic, nos dois |
| Subida de escada | 4,5 | 5,5 | Realistic, nos dois |
| Caminhada reta | 6,5 | 7,3 | Realistic, nos dois |
| Corrida reta | 6,3 | 6,8 | Dividido |
| Movimento em oito | 6,5 | 6,8 | Dividido |
| Sprint | 6,8 | 6,9 | Dividido |
| Círculo | 6,8 | 6,8 | Dividido |
| Frenagem | 6,5 | 6,4 | Dividido |
| Descida de escada | 6 | 5,3 | Original, nos dois |

A virada, que era o pior resultado do ciclo 1, passou a ser preferida pelos dois revisores.

| Defeito no Realistic | Causa | Resposta |
|---|---|---|
| Descida de escada: queda brusca da bacia a cada passo, seguida de subida | A mola da pelve, enrijecida para a subida, seguia o pé que desce. Pico medido de 204 cm/s, com passo mais lento que o do original | Rigidez de 300 para 170: pico de 158 cm/s, contra 223 do original |
| Frenagem do sprint com pouco abaixamento do quadril | Os revisores divergem: um a preferiu por não exagerar o agachamento, o outro achou leve demais | Mantido |
| Corrida: parada em um só apoio, com pouca inércia visível | A animação de parada escolhida depende do pé; a distância medida vai de 48 a 116 cm | Mantido |
| Círculo: tronco volta a ficar quase ereto entre os apoios | A animação de ciclo é de corrida reta; a inclinação é o que o ajuste acrescenta | Mantido. Falta animação de curva: ver `13_AssetRequirements.md` |

O segundo ciclo também revelou um defeito de ferramenta: depois da primeira gravação, o editor continuava com passo de tempo fixo. Os testes feitos em seguida corriam a 30 passos por segundo e foram descartados. A gravação foi corrigida, e o executor recusa testes nesse estado.

## Ciclo 3: comparação independente e validação

Oito revisores novos, onze cenas, o mesmo método do ciclo 2: cada cena vista por dois, com os rótulos trocados.

| Cena | Original | Realistic | Preferido |
|---|---:|---:|---|
| Caminhada reta | 6,3 | 7,5 | Realistic, nos dois |
| Corrida reta | 6,3 | 7,5 | Realistic, nos dois |
| Frenagem | 5,8 | 7,3 | Realistic, nos dois |
| Círculo | 6,5 | 7,3 | Realistic, nos dois |
| Movimento em oito | 6,5 | 7,3 | Realistic, nos dois |
| Sprint | 6,3 | 7 | Realistic, nos dois |
| Virada de 135° | 6,3 | 7 | Realistic, nos dois |
| Descida de rampa | 5,8 | 6,8 | Realistic, nos dois |
| Subida de escada | 4,3 | 5 | Realistic, nos dois |
| Subida de rampa | 6,5 | 6,5 | Dividido |
| Descida de escada | 6 | 5,5 | Original, nos dois |

O que os revisores mais citaram a favor do Realistic: inclinação proporcional na partida, frenagem com o quadril atrás do pé que segura, tronco estável nas curvas. Contra: a segunda virada de 135° usa apoios demais, e a passada do sprint é menor.

### Descida de escada

É a única cena em que o original continua preferido, por meio ponto. A causa é a passada: sem animação de escada, o personagem desce com o passo longo de piso plano e vence mais de um degrau por vez. Foram medidas cinco combinações de rigidez e rebaixamento da pelve:

| Combinação | Pico de queda da pelve | Deslizamento grave |
|---|---:|---:|
| Original | 223 cm/s | 24 cm |
| Rigidez 300 (antes) | 204 cm/s | 5 cm |
| **Rigidez 170 (adotada)** | 157 cm/s | 6 cm |
| Rigidez 100 | 135 cm/s | 9 cm |
| Rigidez 170, sem rebaixamento próprio | 193 cm/s | 9 cm |
| Rigidez 100, sem rebaixamento próprio | 165 cm/s | 10 cm |

Nenhum ajuste de pelve encurta o passo. A solução é animação de escada ou *stride warping*: ver `13_AssetRequirements.md`.

## Gravação dos vídeos entregues

Ao montar os vídeos, apareceram dois defeitos das gravações, que existiam também nos três ciclos e atingiam os dois personagens por igual:

- A câmera não inclinava: um controlador criado pela engine zerava o ângulo a cada quadro. Os pés saíam do quadro em algumas cenas.
- A iluminação global guarda quadros anteriores e deixava um resíduo claro atrás dos pés, que parecia arrasto.

As trinta cenas foram regravadas com o código final, a câmera corrigida e essa iluminação desligada só durante a gravação. As notas dos ciclos não foram refeitas.

As cenas de repouso, respiração, braço direito e sequência combinada foram conferidas só pelo autor, em folhas de quadros, sem defeito encontrado.
