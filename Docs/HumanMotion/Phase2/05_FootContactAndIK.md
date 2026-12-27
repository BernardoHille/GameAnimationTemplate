# Contato dos pés e cinemática inversa

O deslizamento do original não vinha de falta de IK. O template já tem uma trava de pé, e ela quase nunca fechava nos momentos difíceis.

## Causas encontradas

### 1. A trava só fecha com contato quase perfeito

O nó Foot Placement trava o pé quando a curva de contato indica velocidade abaixo de `SpeedThreshold`, que no template é 1. A curva chega como `(1 - contato) * 100`, então só um contato acima de 0,99 trava.

Quando duas animações se misturam, o contato resultante cai. No meio do apoio das paradas e dos giros ele chega a 0,88, e o pé fica solto justamente quando deveria segurar. Nos sete testes analisados, 80% dos centímetros de deslizamento severo tinham contato de 0,99 ou menos.

### 2. O pé solto não volta a travar

No template o pé se solta quando a animação se afasta 20 cm do ponto travado, e só volta a travar a 4 cm dele. Nas paradas os valores são outros: 40 e 30 cm. Num giro de 135° ele se solta cedo e arrasta até o fim do apoio.

### 3. A mola suaviza a posição, não a velocidade

Ao soltar, o pé já assume a velocidade da animação no primeiro quadro. É o tranco visto nas viradas.

### 4. A cápsula e a animação discordam

O template descarta a translação da animação (`TranslationRadius` = 0). Toda diferença entre a velocidade da cápsula e a da animação vira deslizamento, e só a trava o esconde. Por isso a frenagem e as marchas importam tanto quanto o IK.

### 5. Nas escadas, o pé atravessa o degrau seguinte

A trava usa o plano do chão sob o pé. A ponta em balanço, porém, entra no espelho do próximo degrau.

## O que foi feito

| Mudança | Onde | Por quê |
|---|---|---|
| `SpeedThreshold` 1 → 20 | Variáveis do Animation Blueprint, pelo perfil | O contato de 0,80 já trava |
| `UnplantRadius` 20 → 40 cm. Nas paradas já era 40 | Idem | O pé aguenta a diferença de um giro inteiro |
| `ReplantRadiusRatio` 0,2 → 0,5. Nas paradas, 0,75 → 0,5 | Idem | Um pé solto pode voltar a travar no mesmo apoio. Nas paradas, o retorno passa de 30 para 20 cm |
| Frenagem casada com a animação de parada | `UHMLocomotionComponent` | A cápsula para onde os pés param |
| Velocidades nativas das animações | Perfil Realistic | Menos diferença para a trava esconder |
| Pé acompanha o degrau | Nó HM Body Mechanics | A ponta sobe antes da quina, e o pé desce até o piso |

Trocar para o perfil Original desfaz todas. Desligar **Foot Stabilization** desfaz só a trava e o pé no degrau: a frenagem sai com **Braking**, e as velocidades, com **Inertia**.

## Por que não há uma segunda trava

A especificação pede uma trava adaptativa se for necessária. A do template passou a fechar nos quadros que importam. Uma segunda trava disputaria o pé com ela, e o restante do deslizamento não é problema de trava: vem de mistura longa, frenagem brusca e pelve lenta, tratados em suas próprias causas.

## Como o pé acompanha o degrau

`UHMLocomotionComponent` só procura degraus perto de desníveis. No piso liso não há traço extra por pé.

1. Quatro alturas por pé: calcanhar, base dos dedos, ponta e um pouco à frente da ponta. São medidas no pé como a animação o deixou, sem o que o próprio nó somou.
2. O nó compara a sola com o piso. Se a ponta entraria no degrau, o pé inclina até 12° e sobe o que faltar.
3. No apoio, se o piso está abaixo da sola, o pé desce até ele, e a pelve cede só o que a perna não alcança.
4. Molas críticas, com solução exata, dão o mesmo resultado a 30, 60 e 120 fps.

Casos em que erguer o pé seria pior:

| Situação | O que o nó faz |
|---|---|
| Pé apoiado com só a ponta ou só o calcanhar dentro do degrau, até 10 cm | O pé sai da quina andando esses centímetros. Quem já está saindo continua até 13 cm. Além disso, o pé está mesmo em cima do degrau e sobe. É uma coisa ou outra: a meio caminho, ele pararia no ar |
| Rampa lisa | Nenhuma folga: só conta o desnível que a inclinação do piso não explica |
| Parado diante de um degrau | Nenhuma folga: não há quina a cruzar |
| A trava do template corrige a altura de um pé apoiado que já estava erguido | A elevação cede na mesma medida, e a sola fica onde estava |
| Ressalto de mais de 45 cm atrás ou à frente do pé | É parede, ou a beira de uma queda. O pé fica no piso em que está |
| Ressalto de mais de 26 cm com um vão embaixo (acrescentado na fase 3) | É a tábua de uma estante ou o assento de um banco. O pé passa por baixo |

## Como o deslizamento é medido

O critério é o das fases 0 e 1, sem mudança. *Severo* é o quadro em que o pé, em contato, anda a 30 cm/s ou mais. Esse valor é somado em centímetros.

Uma métrica complementar evita um ponto cego: *rente* soma o que a planta anda a menos de 2 cm do chão, com ou sem contato marcado. Ela não substitui a primeira.

Os resultados estão em `09_AutomatedTests.md`.
