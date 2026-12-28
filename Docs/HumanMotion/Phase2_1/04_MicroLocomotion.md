# Microdeslocamentos e precisão

Para tocar um objeto, o personagem precisa ficar no lugar certo, e não perto dele. Esta parte acrescenta um deslocamento curto e preciso, de 5 a 150 cm, com ou sem orientação final. É a base da aproximação da fase 3.

**Não há teleporte.** Quem move a cápsula continua sendo o CharacterMovement, pela mesma entrada de movimento do jogador, sempre na marcha de caminhada.

## O que o corpo faz em cada distância

| Distância | Escala | O que acontece |
|---|---|---|
| Até 7 cm | Ajuste postural | A cápsula não anda. O que falta fica para a postura absorver |
| 7 a 15 cm | Transferência de peso | O peso passa de um pé ao outro, sem uma passada |
| 15 a 45 cm | Pequeno passo | Um avanço curto, na mesma orientação |
| 45 a 120 cm | Caminhada curta | Parte, anda e freia |
| Acima de 120 cm | Reposicionamento | Caminhada normal até o ponto |

A escala descreve a distância; as contas são as mesmas em todas. O que muda de fato é o modo de andar:

- **Até 60 cm**, o corpo vai de lado ou de costas, sem virar.
- **Além de 60 cm**, vira-se para onde anda e volta à orientação pedida perto do fim.

## Como funciona

`HMPreciseMove` é uma conta pura, sem dependência do motor: recebe posição, velocidade e tempo do quadro, e devolve direção, intensidade da entrada e giro. O componente de locomoção a chama a cada quadro.

1. Num trecho de mais de 60 cm, se o corpo está quase parado e torcido mais de 35° em relação ao caminho, vira antes de andar. Nos trechos curtos ele não se vira para o caminho.
2. A velocidade pedida é a que ainda permite parar no ponto com uma frenagem confortável. A conta desconta o tempo de resposta e o quadro em curso.
3. Perto do ponto, solta a entrada e espera o corpo parar.
4. Parado, confere o erro. Se passou da tolerância, corrige, no máximo com três trechos.

| Limite | Valor |
|---|---:|
| Tolerância de posição | 1,5 cm |
| Tolerância de orientação | 3° |
| Velocidade máxima | 165 cm/s |
| Giro máximo | 180 °/s, com 600 °/s² |
| Tempo máximo | 6 s |

O resultado é sempre explícito: `Arrived`, `Postural`, `Blocked`, `TimedOut`, `Cancelled`, `Missed` ou `Invalid`.

### O jogador manda

Se a alavanca passar de 0,3, o deslocamento é cancelado no mesmo quadro. Também cancela ao agachar, sair do chão ou tocar uma animação com movimento de raiz.

### Os pés sabem que vai parar

Quando começa a frear, a parada planejada é publicada para o Motion Matching. A trajetória que ele procura termina no ponto, em vez de seguir em frente, e a animação de parada é escolhida a tempo. Isso exige um perfil que atue e a funcionalidade `Braking` ligada.

O giro no lugar vale em qualquer perfil. Usa as animações de virar parado do template, ligadas quando a torção passa de 25° e desligadas a 8°.

## Resultado

Erro final (cm) / tempo até parar (s) / pior apoio (cm) / pior apoio só com a sola no chão (cm). Relógio sintético de 60 quadros por segundo.

*Realistic*, primeira medição, uma execução:

<!-- tabela 04.1 -->

| Distância (cm) | Frente | Trás | Direita | Esquerda |
|---:|---:|---:|---:|---:|
| 5 | 5,0 / não andou / 0,2 / 0,2 | 5,0 / não andou / 0,1 / 0,1 | 5,0 / não andou / 0,2 / 0,2 | 5,0 / não andou / 0,1 / 0,1 |
| 10 | 0,5 / 0,47 / 33,1 / 33,1 | 0,5 / 0,47 / 33,2 / 33,2 | 0,5 / 0,47 / 21,3 / 21,3 | 0,5 / 0,47 / 3,5 / 3,5 |
| 20 | 0,5 / 0,67 / 35,7 / 35,7 | 0,5 / 0,67 / 29,2 / 29,2 | 0,5 / 0,67 / 25,0 / 25,0 | 0,5 / 0,67 / 1,1 / 1,1 |
| 30 | 0,5 / 0,80 / 32,1 / 32,1 | 0,5 / 0,80 / 28,7 / 28,7 | 0,5 / 0,80 / 19,7 / 19,7 | 0,5 / 0,80 / 21,5 / 21,5 |
| 50 | 0,5 / 1,02 / 35,7 / 35,7 | 0,5 / 1,02 / 20,2 / 20,2 | 0,5 / 1,02 / 24,0 / 24,0 | 0,5 / 1,02 / 30,0 / 30,0 |
| 75 | 0,5 / 1,23 / 27,4 / 27,4 | 0,5 / 2,80 / 26,6 / 26,6 | 0,5 / 1,80 / 25,8 / 25,8 | 0,5 / 1,80 / 17,5 / 17,5 |
| 100 | 0,5 / 1,42 / 38,7 / 38,7 | 0,5 / 2,87 / 1,6 / 1,6 | 0,5 / 1,88 / 1,3 / 1,3 | 0,5 / 1,88 / 43,2 / 43,2 |
| 150 | 0,5 / 1,72 / 13,8 / 13,8 | 0,5 / 3,10 / 4,5 / 4,0 | 0,5 / 2,18 / 36,0 / 36,0 | 0,5 / 2,18 / 36,7 / 36,7 |

*Realistic*, versão final:

<!-- tabela 04.2 -->

| Distância (cm) | Frente | Trás | Direita | Esquerda |
|---:|---:|---:|---:|---:|
| 5 | 5,0 / não andou / 0,2 / 0,2 | 5,0 / não andou / 0,1 / 0,1 | 5,0 / não andou / 0,2 / 0,2 | 5,0 / não andou / 0,1 / 0,1 |
| 10 | 0,5 / 0,47 / 33,1 / 9,1 | 0,5 / 0,47 / 33,6 / 8,7 | 0,5 / 0,47 / 21,3 / 10,0 | 0,5 / 0,47 / 3,5 / 3,5 |
| 20 | 0,5 / 0,67 / 36,3 / 8,4 | 0,5 / 0,67 / 29,3 / 10,5 | 0,5 / 0,67 / 28,0 / 7,4 | 0,5 / 0,67 / 1,1 / 1,1 |
| 30 | 0,5 / 0,80 / 34,1 / 11,4 | 0,5 / 0,80 / 28,7 / 10,2 | 0,5 / 0,80 / 22,2 / 7,1 | 0,5 / 0,80 / 21,5 / 10,0 |
| 50 | 0,5 / 1,02 / 36,4 / 10,7 | 0,5 / 1,02 / 20,2 / 11,1 | 0,5 / 1,02 / 24,2 / 9,8 | 0,5 / 1,02 / 30,0 / 11,9 |
| 75 | 0,5 / 1,23 / 27,4 / 10,2 | 0,5 / 2,80 / 13,9 / 13,9 | 0,5 / 1,80 / 23,1 / 8,8 | 0,5 / 1,80 / 42,6 / 12,1 |
| 100 | 0,5 / 1,42 / 4,9 / 4,9 | 0,5 / 2,87 / 1,5 / 1,5 | 0,5 / 1,88 / 25,3 / 7,3 | 0,5 / 1,88 / 3,5 / 3,5 |
| 150 | 0,5 / 1,72 / 38,2 / 6,7 | 0,5 / 3,10 / 27,3 / 5,0 | 0,5 / 2,18 / 42,4 / 6,3 | 0,5 / 2,18 / 38,2 / 6,7 |

O pedido de 5 cm termina com erro de 5 cm **de propósito**: está abaixo dos 7 cm que a postura absorve, e a cápsula não anda. A meta de precisão, de 2 cm, vale acima disso.

O erro de 0,5 cm, igual em todas as distâncias, também é de propósito: a entrada é solta meio centímetro antes do ponto.

### Com orientação final

Erro (cm) / erro de orientação (graus) / tempo até parar (s) / pior apoio (cm) / pior apoio só com a sola no chão (cm).

<!-- tabela 04.3 -->

| Pedido | Realistic, antes | Realistic, depois | Responsive, depois |
|---|---:|---:|---:|
| Vira 15° no lugar | 0,0 / 0,0 / 0,33 / 0,2 / 0,2 | 0,0 / 0,0 / 0,33 / 0,2 / 0,2 | 0,0 / 0,0 / 0,33 / 0,2 / 0,2 |
| Vira 45° no lugar | 0,0 / 0,0 / 0,57 / 0,1 / 0,1 | 0,0 / 0,0 / 0,57 / 1,4 / 1,4 | 0,0 / 0,0 / 0,57 / 0,5 / 0,5 |
| Vira 90° no lugar | 0,0 / 0,0 / 0,82 / 0,2 / 0,2 | 0,0 / 0,0 / 0,82 / 1,9 / 1,9 | 0,0 / 0,0 / 0,82 / 1,1 / 1,1 |
| Vira 179° no lugar | 0,0 / 0,0 / 1,30 / 30,2 / 30,2 | 0,0 / 0,0 / 1,30 / 2,1 / 2,1 | 0,0 / 0,0 / 1,30 / 1,5 / 1,5 |
| 25 cm à frente e à direita, 30° | 0,5 / 0,0 / 0,73 / 28,9 / 28,9 | 0,5 / 0,0 / 0,73 / 29,4 / 7,5 | 0,5 / 0,0 / 0,73 / 36,2 / 13,0 |
| 50 cm à esquerda, 90° | 0,5 / 0,0 / 1,02 / 48,0 / 48,0 | 0,5 / 0,0 / 1,02 / 35,3 / 14,5 | 0,5 / 0,0 / 1,00 / 36,7 / 15,1 |
| 71 cm na diagonal, 45° | 0,5 / 0,0 / 1,38 / 34,7 / 34,7 | 0,5 / 0,0 / 1,38 / 3,9 / 3,9 | 0,5 / 0,0 / 1,37 / 6,6 / 6,6 |
| 78 cm atrás, 135° | 0,5 / 0,0 / 2,13 / 31,3 / 31,3 | 0,5 / 0,0 / 2,13 / 19,5 / 19,5 | 0,5 / 0,0 / 2,12 / 4,3 / 4,3 |
| 149 cm à frente e à esquerda, 90° | 0,5 / 0,0 / 1,72 / 41,0 / 41,0 | 0,5 / 0,0 / 1,72 / 41,2 / 6,9 | 0,5 / 0,0 / 1,68 / 42,4 / 7,0 |
| 150 cm atrás, 179° | 0,5 / 0,0 / 2,68 / 33,2 / 33,2 | 0,5 / 0,0 / 2,68 / 31,8 / 8,3 | 0,5 / 0,0 / 2,67 / 19,3 / 10,2 |

### Onde os pés ainda arrastam

A posição é precisa; os pés, nem sempre. Na primeira medição, o pior apoio passava de 20 cm em 20 dos 28 pedidos acima da tolerância postural. Em 13 deles, ao menos, quase todo o arrasto acontecia no fim do movimento, já com a animação de repouso (`M_Neutral_Stand_Idle_Loop`): o corpo para com um pé à frente, o repouso tem os pés em outro lugar, e o pé é puxado até lá.

Duas mudanças atacam isso: o pé solto é erguido em vez de raspado, e a mola que o devolve ficou mais lenta. As duas estão em [03_PivotAndDirectionReversal.md](03_PivotAndDirectionReversal.md). A primeira medida não melhora com elas, porque conta também o caminho do pé erguido; a segunda, sim. Nestes testes só aparece o efeito do pé erguido: nos pedidos de 10 a 50 cm, com o corpo parado, o maior percurso horizontal do pé em 0,2 s é o mesmo de antes, até 45 cm.

Na versão final, nenhum dos 28 pedidos passa de 20 cm com a sola no chão; antes eram 20. O pior é de 13,9 cm, a 75 cm para trás, contra 43,2 antes. Ainda assim, 11 dos 28 passam de 10 cm, dois deles por menos de 0,1. Em HM_065, o pior apoio com a sola no chão foi de 48,0 para 19,5 cm.

Contando o pé erguido, o ganho é pequeno: 22 dos 28 pedidos passam de 20 cm, contra 20 antes. O p95 foi de 33,1 para 33,4 cm em HM_063, de 27,3 para 27,4 em HM_064 e de 35,3 para 30,4 em HM_065. A média baixou nos três: de 5,6 para 4,9, de 5,1 para 4,4 e de 8,8 para 3,8.

**A meta de arrasto não foi cumprida.** O p95 com a sola no chão é de 10,5 cm em HM_063, 9,6 em HM_064 e 7,8 em HM_065, para um limite de 6. Os três testes ficam com ressalva. No *Responsive* também: o p95 é de 11,1, 10,1 e 8,1 cm, e o pior apoio com a sola no chão chega a 23,2, a 10 cm à frente.

A solução completa são passos de ajuste de 10 a 30 cm. O template não tem. Ver [13_AssetRequirements.md](../Phase2/13_AssetRequirements.md).

## Toques curtos do jogador

HM_066 não usa `MoveTo`: são toques na entrada, com 1 s de pausa. Avanço (cm) / pico de velocidade (cm/s) / soltar até parar (s):

<!-- tabela 04.4 -->

| Toque | Realistic, antes | Realistic, depois | Responsive, depois |
|---|---:|---:|---:|
| 0,05 s, correndo | 2 / 37 / 0,05 | 2 / 37 / 0,05 | 2 / 40 / 0,03 |
| 0,10 s, correndo | 8 / 73 / 0,10 | 8 / 73 / 0,10 | 6 / 80 / 0,05 |
| 0,15 s, correndo | 17 / 108 / 0,17 | 17 / 108 / 0,17 | 14 / 120 / 0,08 |
| 0,20 s, correndo | 30 / 142 / 0,22 | 30 / 142 / 0,22 | 24 / 160 / 0,10 |
| 0,25 s, correndo | 47 / 175 / 0,28 | 47 / 175 / 0,28 | 38 / 200 / 0,13 |
| 0,30 s, correndo | 59 / 206 / 0,25 | 59 / 206 / 0,25 | 55 / 240 / 0,15 |
| 0,05 s, andando | 1 / 25 / 0,03 | 1 / 25 / 0,03 | 2 / 40 / 0,03 |
| 0,10 s, andando | 4 / 49 / 0,07 | 4 / 49 / 0,07 | 6 / 80 / 0,05 |
| 0,15 s, andando | 10 / 73 / 0,10 | 10 / 73 / 0,10 | 14 / 120 / 0,08 |
| 0,20 s, andando | 17 / 96 / 0,15 | 17 / 96 / 0,15 | 24 / 160 / 0,10 |
| 0,25 s, andando | 26 / 118 / 0,18 | 26 / 118 / 0,18 | 38 / 200 / 0,13 |
| 0,30 s, andando | 37 / 140 / 0,22 | 37 / 140 / 0,22 | 48 / 200 / 0,13 |

O avanço cresce de forma contínua com a duração do toque, sem salto: um toque de 0,05 s, andando, desloca cerca de 1 cm.

## Usar

Em Blueprint, no componente **HM Locomotion**: `Move To Point`, com a posição, a orientação e se ela importa. Em C++:

```cpp
FHMPreciseMoveRequest Request;
Request.Location = FVector2D(Target);
Request.Yaw = 90.0;
Locomotion->MoveTo(Request);
// ...
Locomotion->CancelMoveTo();
```

A altura do ponto não conta. Funciona em qualquer perfil, também no *Original*. Lá a precisão **não foi medida**: HM_063 a HM_065 exigem um perfil que atue, e no original saem como `Unsupported`.

`MoveTo` **não desvia de obstáculos**. Ele vai em linha reta e termina em `Blocked` se não avançar por 0,5 s. Escolher um caminho livre é trabalho da aproximação, na fase 3.

## Testes

| Teste | O que cobre |
|---|---|
| HM_063 | 5, 10, 20, 30, 50, 75, 100 e 150 cm, à frente e atrás |
| HM_064 | As mesmas distâncias, para os lados |
| HM_065 | Quatro giros no lugar e seis pontos em volta, com orientação final |
| HM_066 | Toques de 0,05 a 0,30 s, correndo e andando, e em quatro direções |
| `Core.PreciseMove` | Nove testes da conta: taxas de quadros, frenagem real, giro, escala, desistência, cancelamento, cancelamento imediato, troca de destino e valores inválidos |

No JSON de HM_063 a HM_065, a verificação "Chega a cada ponto" cita um tempo em segundos. É o do pedido mais demorado, contado do início do passo até a cápsula parar: a partir dali ela fica a menos de 1 cm e 1° de onde terminou. A pausa que vem depois não entra.

Nos arquivos de `Phase21PivotsBefore`, gravados por uma versão anterior do teste, esse número é a duração do passo, e não o tempo de chegada. O tempo das tabelas acima foi medido nos quadros.
