# Viradas e inversões de direção

A fase 2 mediu três viradas: 90, 135 e 180°, quase sempre correndo. Esta fase mede nove ângulos, para os dois lados, em treze situações, e corrige o que apareceu.

Todas as medidas são com o relógio sintético de 60 quadros por segundo. O "antes" é uma execução do *Realistic*, já com a parada do HM_033 corrigida e sem as correções deste documento: ver [01_BaselineAndMethodology.md](01_BaselineAndMethodology.md). O "depois" do *Realistic* junta três execuções, quase iguais entre si. O do *Responsive* e o original têm uma.

## O que é medido

De HM_051 a HM_060, cada teste faz dezoito viradas: 15, 30, 45, 60, 90, 120, 135, 150 e 180°, à direita e à esquerda. A de 180° pede 179°, para que o lado seja escolhido pelo teste. HM_061 gira a direção aos poucos, e HM_062 alterna a direção várias vezes seguidas.

| Meta | Limite | Tipo |
|---|---|---|
| Arrasto por apoio dentro da virada | Média 3 cm, p95 6 cm, pior 10 cm | Qualidade |
| O mesmo p95, só com a sola a até 2 cm do chão | 6 cm | Qualidade |
| Chegar à direção pedida, com erro de até 15° | 0,35 s mais 0,0045 s por grau | Funcional |
| Responder | 10 cm/s no sentido novo em até 0,15 s | Funcional |
| Não travar | Até 0,25 s abaixo de 20 cm/s; nunca, em viradas de até 60° | Funcional |

## Resultado por situação

Arrasto por apoio, em cm: média / p95 / pior.

<!-- tabela 03.1 -->

| Teste | Transição | Realistic, antes | Realistic, depois | Responsive, depois | Original |
|---|---|---:|---:|---:|---:|
| HM_051 | parado → andar | 1,8 / 3,2 / 45,7 | 1,8 / 3,3 / 47,0 | 0,9 / 2,2 / 4,3 | 2,3 / 9,5 / 13,4 |
| HM_052 | andar → andar | 3,4 / 5,0 / 54,8 | 3,4 / 5,2 / 55,0 | 1,6 / 2,8 / 29,6 | 2,7 / 8,9 / 46,9 |
| HM_053 | andar → correr | 2,6 / 3,5 / 73,3 | 3,7 / 19,5 / 78,5 | 1,7 / 2,2 / 42,2 | 3,6 / 18,0 / 36,7 |
| HM_054 | correr → andar | 4,1 / 8,6 / 66,7 | 4,1 / 24,2 / 44,1 | 2,2 / 7,6 / 25,9 | 4,1 / 13,3 / 40,7 |
| HM_055 | correr → correr | 1,2 / 2,2 / 3,7 | 1,2 / 2,6 / 3,7 | 1,1 / 4,2 / 13,7 | 3,5 / 14,6 / 86,5 |
| HM_056 | sprint → andar | 9,0 / 41,1 / 105,3 | 7,6 / 44,0 / 63,4 | 3,8 / 23,5 / 42,9 | 9,3 / 40,5 / 71,6 |
| HM_057 | sprint → parado | 0,8 / 2,1 / 2,1 | 0,9 / 2,1 / 2,1 | 1,6 / 1,8 / 37,6 | 3,5 / 11,1 / 26,0 |
| HM_058 | correr, entrada solta por 0,35 s | 1,6 / 3,5 / 8,7 | 3,1 / 16,0 / 37,9 | 2,7 / 16,6 / 61,8 | 5,3 / 22,6 / 68,8 |
| HM_059 | correr, entrada desfeita | 3,4 / 18,9 / 37,8 | 3,1 / 18,5 / 37,8 | 5,6 / 48,7 / 73,1 | 8,3 / 41,0 / 80,3 |
| HM_060 | correr, alavanca pelo centro | 2,1 / 8,3 / 23,6 | 1,8 / 4,0 / 23,6 | 0,8 / 1,7 / 6,3 | 4,5 / 20,4 / 86,5 |
| HM_061 | correr, girando a 90 °/s | 1,2 / 1,8 / 2,0 | 1,2 / 1,9 / 2,0 | 0,8 / 1,5 / 3,0 | 1,4 / 2,4 / 2,6 |
| HM_061 | correr, girando a 180 °/s | 1,2 / 1,8 / 2,4 | 1,2 / 1,9 / 2,4 | 1,4 / 3,8 / 4,2 | 2,2 / 7,0 / 8,8 |
| HM_061 | correr, girando a 360 °/s | 2,8 / 9,4 / 11,4 | 2,8 / 9,8 / 11,4 | 3,0 / 15,7 / 22,3 | 2,4 / 6,5 / 12,1 |

As metas funcionais foram cumpridas nos dois perfis, em todas as situações. As de arrasto, não.

No *Realistic*, HM_055, HM_057 e, em HM_061, os giros a 90 e 180 °/s cumprem as três metas de arrasto. HM_051 e HM_060 falham só no pior caso; HM_052, na média e no pior caso; o giro a 360 °/s, no p95 e no pior caso. HM_053, HM_054, HM_056, HM_058 e HM_059 falham nas três. No *Responsive*, cumprem as três HM_051, HM_060 e os giros a 90 e 180 °/s.

Somando todas as viradas do *Realistic*, a média é de 2,9 cm, dentro da meta e igual à de antes. O p95 é de 8,4, fora dela, e era de 8,3. **O total de apoios acima de 10 cm não caiu.** Eram 41 em 925, e são 43 em cada execução de cerca de 920. HM_056 melhorou, de 19 para 12. HM_059 foi de 6 para 5, e HM_060, de 3 para 2. HM_058 piorou: não tinha nenhum, e tem 6 em 89. HM_053 foi de 4 para 7, e HM_054, de 4 para 6. As outras situações ficaram iguais.

Em HM_058, cinco dos seis acontecem depois que a entrada volta, e um durante a parada, com quatro tipos de clipe. As correções desta fase entraram juntas, e a origem da piora não foi isolada.

O deslizamento do teste inteiro também piorou em três testes do *Realistic*. O p95 do pior pé, no maior valor das três execuções, foi de 28,5 para 35,6 cm/s em HM_053, de 28,1 para 36,8 em HM_054 e de 30,3 para 39,7 em HM_058. O limite é 30, e os dois primeiros o cumpriam. Melhorou em HM_056, de 193,6 para 41,0, e em HM_060, de 51,3 para 34,7, ainda acima do limite. HM_055 cumpre as metas de arrasto, mas fica com ressalva por essa medida: 31,1 antes, de 31,1 a 31,7 depois.

A mesma medida, só com a sola a até 2 cm do chão:

<!-- tabela 03.7 -->

| Teste | Transição | Realistic, antes | Realistic, depois | Responsive, depois |
|---|---|---:|---:|---:|
| HM_051 | parado → andar | 1,8 / 3,0 / 45,7 | 1,4 / 3,1 / 18,2 | 0,9 / 2,2 / 3,3 |
| HM_052 | andar → andar | 3,3 / 5,0 / 54,8 | 2,7 / 5,2 / 24,0 | 1,3 / 2,8 / 8,9 |
| HM_053 | andar → correr | 2,3 / 3,0 / 73,3 | 1,9 / 5,1 / 25,7 | 1,2 / 2,2 / 24,2 |
| HM_054 | correr → andar | 4,0 / 6,6 / 66,7 | 2,6 / 10,3 / 31,9 | 1,7 / 4,7 / 14,0 |
| HM_055 | correr → correr | 1,2 / 2,1 / 3,7 | 1,2 / 2,1 / 3,7 | 0,8 / 2,4 / 7,0 |
| HM_056 | sprint → andar | 7,4 / 41,1 / 105,3 | 3,7 / 18,9 / 37,0 | 2,1 / 4,8 / 22,2 |
| HM_057 | sprint → parado | 0,8 / 2,1 / 2,1 | 0,8 / 2,1 / 2,1 | 1,3 / 1,8 / 25,9 |
| HM_058 | correr, entrada solta por 0,35 s | 1,5 / 3,5 / 5,7 | 2,2 / 4,9 / 22,4 | 1,6 / 3,9 / 31,5 |
| HM_059 | correr, entrada desfeita | 3,0 / 17,7 / 37,8 | 2,5 / 3,6 / 37,8 | 3,2 / 24,9 / 38,5 |
| HM_060 | correr, alavanca pelo centro | 1,5 / 3,2 / 9,5 | 1,4 / 3,1 / 6,3 | 0,7 / 1,7 / 5,0 |
| HM_061 | correr, girando a 90 °/s | 1,2 / 1,8 / 2,0 | 1,2 / 1,9 / 2,0 | 0,7 / 1,2 / 1,4 |
| HM_061 | correr, girando a 180 °/s | 1,2 / 1,8 / 2,4 | 1,2 / 1,9 / 2,4 | 1,3 / 3,4 / 4,2 |
| HM_061 | correr, girando a 360 °/s | 2,6 / 8,8 / 11,4 | 2,6 / 9,4 / 11,4 | 2,6 / 12,1 / 22,3 |

Aqui houve melhora na média e no pior caso do *Realistic*. Somando todas as viradas, a média caiu de 2,6 para 2,0 cm, e o pior apoio, de 105,3 para 37,8. O p95 não mudou: 4,0 antes, 4,1 depois. Os apoios acima de 10 cm quase não mudaram: 29 antes, 27 depois. Três deles são de HM_058, que não tinha nenhum: ali a média foi de 1,5 para 2,2 cm, e o pior apoio, de 5,7 para 22,4. O p95 ainda passa de 6 cm em HM_054, que piorou de 6,6 para 10,3, em HM_056 e no giro a 360 °/s. HM_059 passou a cumprir essa meta. No *Responsive*, só HM_059 e o giro a 360 °/s passam dos 6 cm.

## Resultado por ângulo

HM_051 a HM_060 somados. "Acima de 10 cm" conta os apoios que passam da meta do pior caso. No *Realistic* depois, a contagem soma as três execuções: 9 de 274 são 3 em cada uma.

<!-- tabela 03.2 -->

| Ângulo (graus) | Realistic, antes: média / p95 / pior | acima de 10 cm | Realistic, depois: média / p95 / pior | acima de 10 cm | Responsive, depois: média / p95 / pior | acima de 10 cm | Original: média / p95 / pior | acima de 10 cm |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 15 | 1,9 / 3,7 / 16,4 | 2 de 90 | 2,3 / 4,0 / 35,6 | 9 de 274 | 1,1 / 2,6 / 3,2 | 0 de 74 | 2,1 / 7,1 / 22,5 | 4 de 76 |
| 30 | 1,9 / 3,8 / 27,6 | 2 de 94 | 2,3 / 4,4 / 43,4 | 9 de 273 | 0,9 / 2,7 / 3,7 | 0 de 80 | 2,2 / 7,6 / 19,4 | 3 de 88 |
| 45 | 1,9 / 4,5 / 16,8 | 2 de 91 | 1,9 / 3,3 / 34,0 | 6 de 279 | 1,6 / 3,0 / 32,0 | 2 de 75 | 2,6 / 14,0 / 24,9 | 6 de 89 |
| 60 | 1,6 / 3,4 / 20,6 | 1 de 101 | 1,6 / 3,0 / 22,4 | 3 de 303 | 1,2 / 2,3 / 17,2 | 1 de 83 | 3,4 / 10,4 / 46,9 | 6 de 96 |
| 90 | 1,9 / 4,7 / 20,5 | 2 de 99 | 2,0 / 4,6 / 39,1 | 6 de 297 | 2,1 / 6,7 / 41,0 | 3 de 96 | 4,6 / 28,4 / 55,5 | 9 de 97 |
| 120 | 5,2 / 26,7 / 73,3 | 11 de 100 | 5,2 / 41,5 / 78,5 | 27 de 286 | 2,1 / 6,8 / 29,6 | 4 de 93 | 6,9 / 36,3 / 71,6 | 18 de 100 |
| 135 | 5,2 / 33,5 / 62,8 | 10 de 95 | 5,1 / 33,1 / 63,4 | 36 de 297 | 2,6 / 8,0 / 73,1 | 5 de 96 | 8,4 / 36,9 / 86,5 | 24 de 100 |
| 150 | 4,4 / 19,9 / 105,3 | 7 de 95 | 2,8 / 12,5 / 56,8 | 15 de 288 | 3,6 / 19,6 / 62,7 | 6 de 85 | 7,2 / 26,2 / 80,3 | 22 de 94 |
| 180 | 2,6 / 5,5 / 37,8 | 3 de 94 | 3,9 / 31,1 / 58,6 | 15 de 270 | 3,5 / 20,3 / 57,1 | 7 de 90 | 3,9 / 11,7 / 42,2 | 10 de 103 |

Antes das correções, o quadro já estava dividido em dois:

- **Até 90°**, 9 de 475 apoios passavam de 10 cm. Oito dos nove vinham de sprint para andar.
- **De 120 a 150°**, 28 de 290, em sete das dez situações.
- **A 180°**, 3 de 94. Para esse ângulo existe animação.

Depois, em cada execução, a divisão é menos nítida. Até 90°, são 11 de 475: seis de sprint para andar e três de HM_058. De 120 a 150°, são 26 de 290, em oito das dez situações. A 180°, são 5 de 90, e a média subiu de 2,6 para 3,9 cm.

### Onde estão os piores casos

Pior apoio de cada virada, em cm: à direita / à esquerda. Em negrito, acima de 10.

Antes:

<!-- tabela 03.3 -->

| Teste | Transição | 15° | 30° | 45° | 60° | 90° | 120° | 135° | 150° | 180° |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| HM_051 | parado → andar | 2 / 2 | 3 / 3 | 3 / 3 | 1 / 1 | 1 / 2 | 4 / 4 | **46** / 3 | 2 / 2 | 2 / 1 |
| HM_052 | andar → andar | 2 / 5 | 4 / 5 | 2 / 5 | 3 / 4 | **19** / 5 | 3 / **55** | 2 / **39** | 2 / 5 | 2 / 2 |
| HM_053 | andar → correr | 3 / 2 | 3 / 2 | 1 / 1 | 2 / 1 | 5 / 1 | 3 / **73** | 2 / 3 | 3 / **15** | 2 / 2 |
| HM_054 | correr → andar | 2 / 4 | 4 / 4 | 2 / 4 | 2 / 4 | 4 / 5 | 7 / **67** | 4 / **53** | 2 / **45** | 3 / 2 |
| HM_055 | correr → correr | 2 / 2 | 1 / 2 | 1 / 2 | 2 / 1 | 3 / 3 | 2 / 3 | 1 / 2 | 2 / 2 | 4 / 4 |
| HM_056 | sprint → andar | **15** / **16** | **27** / **28** | **15** / **17** | **21** / 3 | **20** / 4 | **24** / **34** | **60** / **63** | **105** / **43** | **38** / 3 |
| HM_057 | sprint → parado | 2 / 2 | 2 / 2 | 2 / 2 | 2 / 1 | 1 / 1 | 2 / 1 | 0 / 1 | 1 / 1 | 1 / 2 |
| HM_058 | correr, entrada solta por 0,35 s | 2 / 3 | 2 / 1 | 3 / 9 | 3 / 2 | 3 / 2 | 3 / 4 | 2 / 4 | 5 / 6 | 3 / 3 |
| HM_059 | correr, entrada desfeita | 1 / 1 | 1 / 1 | 1 / 1 | 2 / 3 | 3 / 4 | 2 / 3 | **18** / **31** | 2 / **26** | **38** / **38** |
| HM_060 | correr, alavanca pelo centro | 2 / 2 | 2 / 3 | 2 / 9 | 4 / 9 | 5 / 2 | 3 / **12** | 5 / **24** | 2 / **17** | 9 / 6 |

Depois:

<!-- tabela 03.4 -->

| Teste | Transição | 15° | 30° | 45° | 60° | 90° | 120° | 135° | 150° | 180° |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| HM_051 | parado → andar | 2 / 2 | 3 / 3 | 3 / 3 | 1 / 1 | 1 / 2 | 4 / 4 | **47** / 3 | 2 / 2 | 2 / 1 |
| HM_052 | andar → andar | 2 / 6 | 4 / 5 | 2 / 5 | 3 / 4 | **19** / 5 | 3 / **55** | 2 / **39** | 2 / 5 | 2 / 2 |
| HM_053 | andar → correr | 3 / 2 | 1 / 2 | 1 / 1 | 1 / 1 | 2 / 4 | 2 / **79** | 3 / **39** | 2 / **15** | **32** / 2 |
| HM_054 | correr → andar | 4 / 4 | 3 / 4 | 3 / 4 | 2 / 3 | **39** / 3 | **44** / 8 | 3 / **41** | **18** / **23** | **31** / 8 |
| HM_055 | correr → correr | 2 / 2 | 1 / 2 | 1 / 2 | 2 / 2 | 3 / 3 | 2 / 3 | 1 / 2 | 2 / 2 | 4 / 4 |
| HM_056 | sprint → andar | **23** / **36** | **43** / **24** | **34** / **12** | 2 / 8 | 2 / 2 | **35** / **45** | **25** / **63** | 4 / **57** | 8 / **59** |
| HM_057 | sprint → parado | 2 / 2 | 2 / 2 | 2 / 2 | 2 / 1 | 1 / 1 | 2 / 1 | 0 / 1 | 1 / 1 | 1 / 2 |
| HM_058 | correr, entrada solta por 0,35 s | 2 / **33** | 3 / **13** | 3 / 2 | 3 / **22** | 5 / 1 | **38** / 4 | 2 / **17** | 6 / **16** | 4 / 3 |
| HM_059 | correr, entrada desfeita | 1 / 1 | 1 / 1 | 1 / 1 | 2 / 3 | 3 / 4 | 2 / 4 | **18** / **32** | 2 / 3 | **38** / **38** |
| HM_060 | correr, alavanca pelo centro | 2 / 2 | 3 / 2 | 2 / 2 | 3 / 1 | 3 / 5 | 4 / **12** | 2 / **24** | 2 / 4 | 8 / 9 |

O lado importa: a mesma virada de 120°, andando, arrasta 3 cm à direita e 55 à esquerda, antes e depois. Nos dois lados, o comando chega com o pé de fora apoiado há 0,3 s. O que muda é o clipe escolhido: `M_Relaxed_Walk_Turn_090_R_Rfoot` à direita, e `M_Relaxed_Walk_Turn_180_L_Lfoot` à esquerda. Por que a busca escolhe clipes diferentes não foi investigado.

## Causas e correções

| Defeito | Causa | Correção |
|---|---|---|
| Vindo do sprint ou da corrida para andar, o pé pousa e é arrastado | A animação de virada era escolhida pela marcha **pedida**. A virada de caminhada planta o pé esperando um corpo a 165 cm/s, e ele vinha a 375, da corrida, ou a 585, do sprint | Os bancos de virada passam a valer por faixa de velocidade: a de quem vira, e não a do que ele pediu. As faixas se sobrepõem, e ali a busca decide |
| Ao virar 30 ou 45° e reduzir a marcha, o corpo demora a virar: meio segundo depois do comando, a direção só tinha mudado de 10 a 22° | O CharacterMovement tem um termo de giro, e o pula enquanto a velocidade passa do limite da marcha. A direção só mudava pela aceleração | O termo é aplicado pelo componente enquanto a velocidade estiver acima do limite, com o atrito da marcha a que ela pertence |
| Ao inverter a direção logo depois de sair, o pé fica para trás | Uma animação de partida, que começa parada, era aceita com o corpo ainda em movimento | Acima de 90 cm/s, uma inversão não aceita partida |
| O pé que a trava solta é raspado no chão até onde a animação o quer | A trava desiste a 40 cm. Dali em diante o pé era puxado rente ao piso | O pé solto é erguido até 5 cm enquanto viaja (`StepOutLift`): vira um passo curto |
| Nas paradas, os pés se juntavam num tranco | O original devolve o pé com uma mola de rigidez 250 nas paradas e 100 no resto: 35 cm em 0,2 s | Rigidez 100 também nas paradas. O efeito não apareceu nos testes |

`StepOutLift` só age com o pé a mais de 60 cm/s, e por inteiro a 180. Um pé que assenta devagar não é erguido.

O efeito da mola das paradas não aparece nos testes. Com o corpo parado, o maior percurso horizontal do pé em 0,2 s foi de 54,2 cm antes e 54,1 depois em HM_057, e igual em HM_066 (44,1) e HM_074 (41,7). O valor chega ao nó: com rigidez 5, posta só na memória, o pior apoio de HM_057 vai de 2,1 para 18,9 cm. Entre 250 e 100, a diferença é pequena demais para esses testes.

### Faixas dos bancos de virada

| Banco | Marcha pedida | Velocidade de quem vira (cm/s) |
|---|---|---|
| `Walk_F_Turns` | Caminhada | Até 260 |
| `Run_F_Turns` | Caminhada | 215 a 480 |
| `Run_F_Turns` | Corrida | Até 480 |
| `Sprint_Turns` | Caminhada ou corrida | A partir de 400 |
| `Sprint_Turns` | Sprint | Todas |

Só o *Realistic* usa essas faixas: elas estão em `DA_HM_MotionSet_Relaxed`. A regra dos 90 cm/s para inversões também é só dele, porque age na escolha desse conjunto. O *Responsive* continua com os bancos do template. As outras três correções, o termo de giro, o pé erguido e a mola das paradas, valem para os dois. O perfil *Original* não recebe nenhuma.

## Resposta

Pior tempo até a direção pedida (s) / menor velocidade durante a virada (cm/s) / maior ultrapassagem do ângulo (graus):

<!-- tabela 03.6 -->

| Teste | Transição | Realistic, antes | Realistic, depois | Responsive, depois |
|---|---|---:|---:|---:|
| HM_051 | parado → andar | 0,05 / — / 1 | 0,05 / — / 1 | 0,03 / — / 0 |
| HM_052 | andar → andar | 0,43 / 1 / 12 | 0,43 / 1 / 12 | 0,28 / 6 / 23 |
| HM_053 | andar → correr | 0,33 / 5 / 14 | 0,33 / 5 / 21 | 0,33 / 2 / 16 |
| HM_054 | correr → andar | 0,68 / 5 / 19 | 0,50 / 5 / 24 | 0,33 / 10 / 19 |
| HM_055 | correr → correr | 0,52 / 7 / 34 | 0,52 / 7 / 34 | 0,42 / 10 / 25 |
| HM_056 | sprint → andar | 1,07 / 5 / 14 | 0,62 / 5 / 29 | 0,42 / 6 / 10 |
| HM_057 | sprint → parado | — / — / 30 | — / — / 30 | — / — / 0 |
| HM_058 | correr, entrada solta por 0,35 s | 0,28 / 0 / 9 | 0,28 / 0 / 19 | 0,03 / 0 / 0 |
| HM_059 | correr, entrada desfeita | 0,35 / 4 / 25 | 0,35 / 4 / 25 | 0,35 / 2 / 25 |
| HM_060 | correr, alavanca pelo centro | 0,22 / 6 / 23 | 0,22 / 5 / 23 | 0,20 / 2 / 11 |
| HM_061 | correr, girando a 90 °/s | 0,00 / 375 / 16 | 0,00 / 375 / 16 | 0,00 / 500 / 5 |
| HM_061 | correr, girando a 180 °/s | 0,07 / 375 / 28 | 0,07 / 375 / 28 | 0,07 / 500 / 2 |
| HM_061 | correr, girando a 360 °/s | 0,33 / 205 / 30 | 0,33 / 205 / 30 | 0,30 / 360 / 34 |

"—" quer dizer que a medida não se aplica: quem sai do repouso não tem velocidade a perder, e quem para não chega a uma direção.

No *Realistic*, a maior ultrapassagem do ângulo cresceu em quatro situações: HM_053, HM_054, HM_056 e HM_058. A mais alta delas é a de HM_056, de 14 para 29°. Nenhuma verificação a limita.

### HM_054 e HM_056

Virar e reduzir a marcha ao mesmo tempo é o caso mais difícil para o prazo. O prazo foi calibrado em viradas da mesma marcha, em que o corpo não precisa também perder 210 a 420 cm/s. **O critério não foi mudado.** Antes das correções, os dois testes eram reprovados por causa dele.

Em negrito, fora do prazo:

<!-- tabela 03.5 -->

| Ângulo (graus) | Prazo | HM_054, Realistic, antes | HM_054, Realistic, depois | HM_054, Responsive, depois | HM_056, Realistic, antes | HM_056, Realistic, depois | HM_056, Responsive, depois |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 15 | 0,42 | 0,02 | 0,02 | 0,02 | 0,02 | 0,02 | 0,02 |
| 30 | 0,49 | **0,50** | 0,12 | 0,10 | **0,77** | 0,15 | 0,15 |
| 45 | 0,55 | **0,68** | 0,18 | 0,17 | **1,07** | 0,27 | 0,23 |
| 60 | 0,62 | 0,20 | 0,20 | 0,15 | 0,28 | 0,28 | 0,22 |
| 90 | 0,76 | 0,33 | 0,33 | 0,23 | 0,40 | 0,40 | 0,28 |
| 120 | 0,89 | 0,47 | 0,47 | 0,32 | 0,55 | 0,55 | 0,38 |
| 135 | 0,96 | 0,50 | 0,50 | 0,33 | 0,60 | 0,60 | 0,42 |
| 150 | 1,03 | 0,50 | 0,50 | 0,33 | 0,62 | 0,62 | 0,42 |
| 180 | 1,16 | 0,35 | 0,35 | 0,23 | 0,45 | 0,45 | 0,32 |

Antes, só 30 e 45° falhavam. Em ângulos maiores o personagem entra em virada, com frenagem e aceleração próprias; em ângulos pequenos ele faz uma curva, e era na curva que faltava o termo de giro.

Na versão final, os dois cumprem o prazo em todos os ângulos, nos dois perfis. O caso mais apertado do *Realistic* é HM_056 a 135°, com 0,60 s de 0,96. O original perde o prazo em 10 das 18 viradas de HM_056. Os dois testes ainda ficam com ressalva. No *Realistic*, por causa do arrasto, com p95 de 24,2 cm em HM_054 e de 44,0 em HM_056, para uma meta de 6, e do deslizamento, com p95 de 36,8 e 41,0 cm/s, para um limite de 30. No *Responsive*, pelo arrasto nos dois, pela penetração em HM_054, que passa do limite de 3 cm por menos de 0,1, e pelo deslizamento em HM_056, de 32,6 cm/s.

## Mudanças rápidas

HM_062: seis alternâncias seguidas, correndo.

<!-- tabela 03.8 -->

| Sequência | Realistic, antes | Realistic, depois | Responsive, depois | Original |
|---|---:|---:|---:|---:|
| 180° a cada 0,5 s | 13,4 / 45,1 / 59,2 | 13,5 / 59,2 / 59,2 | 10,4 / 61,9 / 81,4 | 6,4 / 13,4 / 13,5 |
| 180° a cada 0,3 s | 24,9 / 52,5 / 52,6 | 25,1 / 53,8 / 53,8 | 28,0 / 85,2 / 94,9 | 41,6 / 127,7 / 156,1 |
| 180° a cada 0,2 s | 5,5 / 18,5 / 23,0 | 11,5 / 46,1 / 46,1 | 25,2 / 107,7 / 129,1 | 12,3 / 35,2 / 39,4 |
| 180° a cada 0,1 s | 10,2 / 36,0 / 43,7 | 10,3 / 43,9 / 43,9 | 7,9 / 29,6 / 36,7 | 4,6 / 15,6 / 19,8 |
| 90° a cada 0,5 s | 2,0 / 3,7 / 4,6 | 2,0 / 4,6 / 4,6 | 11,0 / 47,7 / 65,0 | 3,2 / 12,4 / 14,6 |
| 90° a cada 0,3 s | 1,2 / 2,0 / 2,2 | 1,0 / 1,4 / 1,4 | 6,5 / 30,0 / 38,6 | 5,9 / 16,5 / 22,3 |
| 90° a cada 0,2 s | 1,2 / 1,8 / 1,8 | 1,3 / 1,8 / 1,8 | 13,7 / 38,9 / 39,8 | 1,5 / 3,4 / 3,8 |
| 90° a cada 0,1 s | 1,2 / 1,7 / 1,7 | 1,2 / 1,7 / 1,7 | 1,6 / 4,2 / 4,8 | 3,6 / 9,0 / 9,8 |

No *Realistic*, antes e depois, o pior é alternar 180° a cada 0,3 ou 0,5 s, e não o ritmo mais rápido. A cada 0,2 s piorou: o pior apoio foi de 23,0 para 46,1 cm. No teste inteiro, o p95 de deslizamento do pior pé foi de 151,4 para 209,2 cm/s. As alternâncias de 90° ficam dentro das metas em todos os ritmos; no *Responsive*, só a de 0,1 s. A 180°, nenhum perfil cumpre as metas, e o original arrasta menos que os dois a cada 0,5 e a cada 0,1 s.

Cada sequência tem só de 4 a 16 apoios. Somar três execuções quase iguais empurra o p95 para o pior caso: a cada 0,5 s, ele é de 45,1 cm em cada execução, igual ao de antes.

## O que falta: animações

De 120 a 150°, o *Realistic* não tem animação de virada. O estilo Relaxed traz só 90 e 180°, para os dois lados e com cada pé, em caminhada, corrida e sprint. O que toca é a de 180° cortada ou a de 90° esticada. Estas são as viradas dessa faixa em que um apoio passou de 50 cm, antes ou depois, com o clipe que toca na maior parte do arrasto:

| Virada | Antes (cm) | Clipe | Depois (cm) | Clipe |
|---|---:|---|---:|---|
| Andar → andar, 120° à esquerda | 55 | `M_Relaxed_Walk_Turn_180_L_Lfoot` | 55 | `M_Relaxed_Walk_Turn_180_L_Lfoot` |
| Andar → correr, 120° à esquerda | 73 | `M_Relaxed_Run_Reface_Start_090_L_Rfoot` | 79 | `M_Relaxed_Run_Reface_Start_090_L_Rfoot` |
| Correr → andar, 120° à esquerda | 67 | `M_Relaxed_Walk_Turn_180_L_Lfoot` | 8 | `M_Relaxed_Walk_Loop_F` |
| Correr → andar, 135° à esquerda | 53 | `M_Relaxed_Walk_Turn_180_L_Lfoot` | 41 | `M_Relaxed_Run_Turn_L_180_Rfoot` |
| Sprint → andar, 135° à direita | 60 | `M_Relaxed_Transition_Run_to_Walk_Rfoot` | 25 | `M_Relaxed_Sprint_Turn_180_R_Lfoot` |
| Sprint → andar, 135° à esquerda | 63 | `M_Relaxed_Walk_Turn_180_L_Lfoot` | 63 | `M_Relaxed_Sprint_Turn_180_L_Lfoot` |
| Sprint → andar, 150° à direita | 105 | `M_Relaxed_Walk_Turn_180_R_Rfoot` | 4 | `M_Relaxed_Sprint_Turn_180_R_Lfoot` |
| Sprint → andar, 150° à esquerda | 43 | `M_Relaxed_Walk_Loop_F` | 57 | `M_Relaxed_Sprint_Turn_180_L_Lfoot` |

A falta de clipes entre 90 e 180° é **limitação de assets**. Na versão final, 18 dos 26 apoios acima de 10 cm nessa faixa arrastam com um clipe de virada de 180 ou de 90°. O passo curto ergue o pé, mas não cria a transferência de peso que falta. Na primeira linha, com o mesmo clipe, o arrasto com a sola no chão foi de 55 para 24 cm, e o total não mudou. Quanto o arrasto cairia com os clipes que faltam não foi medido.

Nem tudo vem daí. De sprint para andar, 6 dos 12 apoios acima de 10 cm são de viradas de 15 a 45°, com o clipe de transição da corrida para a caminhada. Já eram 6 antes, e o pior deles foi de 27,6 para 43,4 cm. A lista abaixo não cobre esse caso, e a causa não foi isolada.

Animações necessárias, em ordem:

| Prioridade | Animação | Quantidade |
|---|---|---:|
| 1 | Virada de 135° no estilo Relaxed: caminhada, corrida e sprint; esquerda e direita; pé esquerdo e pé direito | 12 |
| 2 | Virada com redução de marcha: correr → andar e sprint → andar, a 90, 135 e 180°, dois lados, dois pés | 24 |
| 3 | Virada de 135° do sprint no estilo Neutral, para o *Responsive*: ele tem 45, 90, 135 e 180° andando e correndo, mas só 90 e 180° em sprint | 4 |
| 4 | Virada de 45° no estilo Relaxed, nas três marchas | 12 |

Os requisitos técnicos são os de [13_AssetRequirements.md](../Phase2/13_AssetRequirements.md), da fase 2. Nada foi comprado, baixado ou importado.

## Desligar

| O quê | Como |
|---|---|
| Atrito por ângulo, perda de velocidade nas viradas e termo de giro | `hm.Locomotion.Feature CurveCorrections 0` |
| Bancos por faixa de velocidade | `hm.Locomotion.Feature MotionMatching 0`: volta aos bancos do original |
| Trava dos pés, mola das paradas e passo curto | `hm.Locomotion.Feature FootStabilization 0` |
| Só o passo curto | `StepOutLift = 0` no perfil |
| Tudo | `hm.Locomotion.Profile Original`, ou a tecla **L** até *Original* |

## Repetir

```python
run_phase21.start_clocks(3, tests=["HM_%03d" % i for i in range(51, 87)],
    configurations=("A_Original", "C_Realistic", "D_Responsive"), clocks=["S060"], folder="Phase21Pivots")
```

Fora do editor, o detalhe por ângulo, lado e situação:

```powershell
python -X utf8 Tools\HumanMotion\hm_pivots.py Saved\HumanMotion\Reports\Phase21Pivots
```

`hm_pivots.py` lê as viradas pelos rótulos dos passos, de HM_051 a HM_061. HM_062 tem outra estrutura e só aparece na tabela acima.
