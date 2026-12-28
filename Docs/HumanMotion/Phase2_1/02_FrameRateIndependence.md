# Independência da taxa de quadros

O ponto de partida é o HM_033: no *Realistic*, passava a 60 quadros por segundo e falhava a 30, 90 e 120. **O teste não foi alterado nem afrouxado, e a inércia do perfil não mudou.** A causa estava na parada casada com a animação, e foi corrigida: agora passa em dez dos onze relógios. A resposta à entrada quase não depende mais da taxa. O deslizamento dos pés do *Realistic* ainda depende na descida da escada.

## O teste

Seis toques de 0,15 s na direção, correndo, com 0,25 s de pausa entre eles. Em cada pausa o personagem precisa andar ao menos 3 cm e, na última amostra, estar a 10 cm/s ou menos.

É um teste apertado de propósito: é assim que um jogador ajusta a posição aos poucos. Se o personagem ainda anda quando vem o toque seguinte, os toques se somam e ele passa do ponto.

## Onde falhava

Com o relógio sintético, três execuções por relógio, seis toques em cada uma. Nos relógios de quadros iguais, as três saem idênticas e valem por uma: ver [01](01_BaselineAndMethodology.md). *Realistic*, antes da correção:

<!-- tabela 02.1 -->

| Relógio | Aprovadas | Solta a (cm/s) | Frenagem (cm/s²) | Até parar (s) | Maior resto (cm/s) |
|---|---:|---:|---:|---:|---:|
| 24 quadros por segundo | 0 de 3 | 120 | 416 | 0,21; 12 de 18 não pararam | 24,3 |
| 30 quadros por segundo | 0 de 3 | 133 | 568 | não parou | 28,8 |
| 45 quadros por segundo | 0 de 3 | 112 | 416 | não parou | 14,6 |
| 60 quadros por segundo | 3 de 3 | 108 | 416 | 0,23 | 0,0 |
| 75 quadros por segundo | 3 de 3 | 106 | 416 | 0,23 | 0,0 |
| 90 quadros por segundo | 0 de 3 | 112 | 416 | 0,21; 12 de 18 não pararam | 12,1 |
| 120 quadros por segundo | 3 de 3 | 108 | 416 | 0,23 | 0,0 |
| 144 quadros por segundo | 3 de 3 | 110 | 416 | 0,23 | 0,0 |
| variável, de 24 a 144 | 0 de 3 | 108 | 416 | 0,22; 9 de 18 não pararam | 35,5 |
| 60, com quadros de 50 ms | 1 de 3 | 108 | 416 | 0,23; 3 de 18 não pararam | 26,1 |
| 60, com quadros de 100 ms | 0 de 3 | 108 | 416 | 0,23; 8 de 18 não pararam | 50,4 |

"Frenagem" é a mediana dos quadros de frenagem, já com a animação de parada escolhida. "Até parar" é o tempo entre soltar e ficar abaixo de 5 cm/s, na mediana dos toques que pararam dentro da pausa. "Maior resto" é a maior velocidade na última amostra de uma pausa.

A 30 quadros por segundo a mediana é 568 porque ali a cápsula seguiu a curva de velocidade da animação, em vez de frear no limite. Nos outros relógios isso só aconteceu em parte dos toques. O resultado é o mesmo: em nenhum dos 198 toques a frenagem média, já com a animação de parada escolhida, chegou aos 640 cm/s² do perfil. Ela ficou entre 391 e 625.

O *Responsive*, no mesmo teste, passava em todos:

<!-- tabela 02.3 -->

| Relógio | Aprovadas | Solta a (cm/s) | Frenagem (cm/s²) | Até parar (s) | Maior resto (cm/s) |
|---|---:|---:|---:|---:|---:|
| 24 quadros por segundo | 3 de 3 | 133 | 1500 | 0,08 | 0,0 |
| 30 quadros por segundo | 3 de 3 | 133 | 1500 | 0,10 | 0,0 |
| 45 quadros por segundo | 3 de 3 | 124 | 1500 | 0,09 | 0,0 |
| 60 quadros por segundo | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |
| 75 quadros por segundo | 3 de 3 | 117 | 1500 | 0,08 | 0,0 |
| 90 quadros por segundo | 3 de 3 | 124 | 1500 | 0,08 | 0,0 |
| 120 quadros por segundo | 3 de 3 | 120 | 1500 | 0,07 | 0,0 |
| 144 quadros por segundo | 3 de 3 | 122 | 1500 | 0,08 | 0,0 |
| variável, de 24 a 144 | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |
| 60, com quadros de 50 ms | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |
| 60, com quadros de 100 ms | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |

## A causa

A coluna da frenagem mostra o que aconteceu. O perfil declara 640 cm/s² ao andar, e o personagem freava a 416.

1. Ao soltar a entrada, o Motion Matching escolhe uma animação de parada. A cápsula freia de modo a parar junto com ela: é a parada casada da fase 2. **A animação é a mesma em todas as taxas**: `M_Relaxed_Walk_Stop_F`, a partir do mesmo trecho, entre 1,37 e 1,41 s. O que alterna é o pé, esquerdo ou direito, e alterna de um toque para outro, não de uma taxa para outra.
2. As animações de parada terminam uma passada inteira. Depois de um toque de 0,15 s, o personagem mal saiu do lugar: não há passada para terminar.
3. A distância que falta na animação é maior do que a que o corpo tem para andar. A frenagem era alongada até o limite permitido, 0,65 da declarada: 640 × 0,65 = 416 cm/s².
4. A 108 cm/s, frear a 416 até os 10 cm/s em que a engine zera a velocidade leva 0,24 s. A pausa tem 0,25.

Sobrava pouco mais de um centésimo de segundo, menos que um quadro a 60 por segundo. A taxa de quadros entrava por duas portas pequenas: a velocidade no instante de soltar, que vai de 106 a 133 cm/s, na mediana de cada relógio, conforme onde o comando cai no quadro, e a duração do último quadro. **A animação era a mesma e a frenagem ficava abaixo da declarada em todas as taxas. A taxa só decidia de que lado da margem cada toque caía.** Por isso a lista de aprovações não seguia ordem nenhuma: passava a 60, 75, 120 e 144, falhava a 24, 30, 45 e 90.

### A prova

Quatro versões do *Realistic*, uma execução por taxa:

<!-- tabela 02.5 -->

| Configuração | 24 | 30 | 45 | 60 | 90 | 120 |
|---|---:|---:|---:|---:|---:|---:|
| `R_Full` | **falha**, 416 | **falha**, 568 | **falha**, 416 | passa, 416 | **falha**, 416 | passa, 416 |
| `R_NoStepWait` | **falha**, 416 | **falha**, 568 | **falha**, 416 | passa, 416 | **falha**, 416 | passa, 416 |
| `R_NoStretch` | passa, 640 | passa, 640 | passa, 640 | passa, 640 | passa, 640 | passa, 640 |
| `R_NoStopMatch` | passa, 640 | passa, 640 | passa, 640 | passa, 640 | passa, 640 | passa, 640 |

- Sem o alongamento (`R_NoStretch`), ou sem casar a parada (`R_NoStopMatch`), passa em todas as taxas, a 640 cm/s².
- Sem a espera do pé (`R_NoStepWait`), nada muda. Essa parte não tinha relação com o problema.
- Nas quatro versões e nas seis taxas, a animação escolhida foi a mesma `M_Relaxed_Walk_Stop_F`. O que separa quem passa de quem falha é a frenagem, e não a escolha.

## A correção

São duas regras. As contas estão em `HMLocomotionMath.cpp`.

**A primeira passada.** O alongamento passa a depender de quanto dela já foi dado. `GetStrideCommitment` vale 0 até 15 cm desde o repouso e 1 a partir de 45 cm, com uma transição suave.

| Distância desde o repouso | Frenagem mínima | Quem conduz a parada |
|---|---|---|
| Até 15 cm | A declarada no perfil | A frenagem do perfil |
| De 15 a 45 cm | Desce aos poucos até 0,65 da declarada | A frenagem do perfil, com ajuste crescente |
| A partir de 45 cm | 0,65 da declarada, como na fase 2 | A animação de parada |

**A parada fora de alcance.** Se a animação pede menos da metade da frenagem mínima, ela ainda anda muito mais do que o corpo pode andar. Frear no limite só alongaria a parada, sem casar nada. Nesse caso `MatchBraking` devolve a frenagem declarada. Entre a metade e o mínimo, a passagem é gradual, para que duas distâncias vizinhas não deem frenagens muito diferentes.

As duas valem para o personagem inteiro, e não só para a situação do teste. Paradas de quem já anda ou corre continuam casadas com a animação.

### Depois

*Realistic*:

<!-- tabela 02.2 -->

| Relógio | Aprovadas | Solta a (cm/s) | Frenagem (cm/s²) | Até parar (s) | Maior resto (cm/s) |
|---|---:|---:|---:|---:|---:|
| 24 quadros por segundo | 3 de 3 | 120 | 640 | 0,21 | 0,0 |
| 30 quadros por segundo | 3 de 3 | 120 | 640 | 0,20 | 0,0 |
| 45 quadros por segundo | 3 de 3 | 112 | 640 | 0,18 | 0,0 |
| 60 quadros por segundo | 3 de 3 | 108 | 640 | 0,17 | 0,0 |
| 75 quadros por segundo | 3 de 3 | 106 | 640 | 0,16 | 0,0 |
| 90 quadros por segundo | 3 de 3 | 112 | 640 | 0,17 | 0,0 |
| 120 quadros por segundo | 3 de 3 | 108 | 640 | 0,16 | 0,0 |
| 144 quadros por segundo | 3 de 3 | 110 | 640 | 0,16 | 0,0 |
| variável, de 24 a 144 | 3 de 3 | 108 | 640 | 0,17 | 0,0 |
| 60, com quadros de 50 ms | 3 de 3 | 108 | 640 | 0,17 | 0,0 |
| 60, com quadros de 100 ms | 0 de 3 | 108 | 640 | 0,17; 5 de 18 não pararam | 51,1 |

*Responsive*:

<!-- tabela 02.4 -->

| Relógio | Aprovadas | Solta a (cm/s) | Frenagem (cm/s²) | Até parar (s) | Maior resto (cm/s) |
|---|---:|---:|---:|---:|---:|
| 24 quadros por segundo | 3 de 3 | 133 | 1500 | 0,08 | 0,0 |
| 30 quadros por segundo | 3 de 3 | 133 | 1500 | 0,10 | 0,0 |
| 45 quadros por segundo | 3 de 3 | 124 | 1500 | 0,09 | 0,0 |
| 60 quadros por segundo | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |
| 75 quadros por segundo | 3 de 3 | 117 | 1500 | 0,08 | 0,0 |
| 90 quadros por segundo | 3 de 3 | 124 | 1500 | 0,08 | 0,0 |
| 120 quadros por segundo | 3 de 3 | 120 | 1500 | 0,07 | 0,0 |
| 144 quadros por segundo | 3 de 3 | 122 | 1500 | 0,08 | 0,0 |
| variável, de 24 a 144 | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |
| 60, com quadros de 50 ms | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |
| 60, com quadros de 100 ms | 3 de 3 | 120 | 1500 | 0,08 | 0,0 |

**No *Realistic*, passa em 10 dos 11 relógios**, nas três execuções de cada um. Antes, só passava sempre em quatro. Nesses dez, todos os 180 toques freiam a 640 cm/s² e param entre 0,13 e 0,21 s, dentro da pausa de 0,25. Falha com quadros de 100 ms, nas três execuções.

**O *Responsive* passa em todos, como antes.** A aprovação é da resposta ao toque. Os pés dele pioraram: o p95 de deslizamento passa de 30 cm/s em 8 relógios, contra 6 antes, e algum apoio anda mais de 10 cm em 9, contra 5. Contando só o trecho com a sola a até 2 cm do chão, são 2, contra 5, e o pior apoio foi de 27,3 para 10,7 cm. O pé raspa menos, mas sai do lugar em mais relógios. Ver [06](06_RegressionTests.md#quais-não-foram-aprovados-e-por-quê).

## O que resta: o quadro de 100 ms

**A reprovação vem de um limite do teste.** Quando um quadro de 100 ms cai sobre o instante de soltar, duas coisas acontecem:

- O comando dura mais do que o pedido. O personagem chega a soltar a 155 cm/s, em vez de 108.
- A pausa encolhe. Entre a primeira e a última amostra sobra 0,17 s dos 0,25.

A 640 cm/s², parar de 155 cm/s leva 0,23 s. Não cabe em 0,17 com nenhuma frenagem que respeite a inércia declarada. Isso aconteceu em duas das três execuções. Na terceira o caso é o mesmo, com 144 cm/s e 0,18 s. Aumentar a frenagem só para isso seria mudar o personagem para agradar o teste.

Nas duas primeiras, o toque seguinte também falhou, e aí o teste não explica tudo. Ele começou com o corpo ainda a 51 cm/s, e a frenagem da parada casada desceu até 456 cm/s². Numa delas, a 640 a parada teria cabido na pausa.

HM_066 é o complemento: toques de 0,05 a 0,30 s com 1 s de pausa. Ele mede a mesma coisa, avanço curto e parada completa, com folga na pausa. Foi aprovado nos dois perfis, mas só rodou a 60 quadros por segundo: com quadros de 100 ms, não foi medido. Ver [04_MicroLocomotion.md](04_MicroLocomotion.md).

## Um segundo defeito, achado no caminho

A frenagem das paradas casadas mudava aos trancos, um quadro sim, outro não: a 60 quadros por segundo, correndo, alternava entre cerca de 870 e 980 cm/s².

- **Causa.** As animações têm 30 quadros por segundo. Lida a 60, a velocidade da raiz tem um valor repetido e um novo, e a cápsula copiava o degrau.
- **Correção.** A velocidade da raiz é lida numa janela da largura de um quadro da animação, centrada no instante atual.
- **Efeito nas distâncias.** Nenhum esperado: a média da frenagem é a mesma. Com todas as correções da fase juntas, as três paradas da tabela ficaram cerca de 1 cm mais longas: 84,1 cm em HM_003, 92,6 em HM_006 e 190,5 em HM_007.

Quanto a frenagem muda de um quadro para o seguinte, em cm/s²:

<!-- tabela 02.10 -->

| Teste | Antes, mediana | Antes, maior | Depois, mediana | Depois, maior |
|---|---:|---:|---:|---:|
| HM_003 Correr em linha reta | 108 | 312 | 24 | 102 |
| HM_006 Correr e parar | 93 | 300 | 23 | 112 |
| HM_007 Sprint e parar | 80 | 316 | 15 | 119 |

## Movimentos comuns

O mesmo relógio, em quatro testes que não dependem de uma margem apertada: correr em linha reta, correr e parar, virar 135° e descer escada.

*Realistic*:

<!-- tabela 02.6 -->

| Relógio | HM_003: velocidade estável (cm/s) | HM_006: soltar até parar (s) / distância (cm) | HM_010: deslocamento médio por apoio (cm) | HM_023: deslizamento grave (cm) |
|---|---:|---:|---:|---:|
| 24 quadros por segundo | 375 | 0,49 / 84 | 1,12 | 2,9 |
| 30 quadros por segundo | 375 | 0,52 / 91 | 1,01 | 1,2 |
| 45 quadros por segundo | 375 | 0,52 / 92 | 1,32 | 5,7 |
| 60 quadros por segundo | 375 | 0,51 / 93 | 1,37 | 5,1 |
| 75 quadros por segundo | 375 | 0,49 / 84 | 1,42 | 9,0 |
| 90 quadros por segundo | 375 | 0,48 / 84 | 1,49 | 10,8 |
| 120 quadros por segundo | 375 | 0,48 / 84 | 1,52 | 14,3 |
| 144 quadros por segundo | 375 | 0,48 / 84 | 1,61 | 14,9 |
| variável, de 24 a 144 | 375 | 0,53 / 94 | 1,47 | 6,6 |
| 60, com quadros de 50 ms | 375 | 0,51 / 93 | 1,37 | 6,0 |
| 60, com quadros de 100 ms | 375 | 0,48 / 84 | 1,25 | 9,4 |

*Responsive*:

<!-- tabela 02.7 -->

| Relógio | HM_003: velocidade estável (cm/s) | HM_006: soltar até parar (s) / distância (cm) | HM_010: deslocamento médio por apoio (cm) | HM_023: deslizamento grave (cm) |
|---|---:|---:|---:|---:|
| 24 quadros por segundo | 500 | 0,29 / 59 | 1,60 | 25,5 |
| 30 quadros por segundo | 500 | 0,29 / 61 | 1,87 | 5,3 |
| 45 quadros por segundo | 500 | 0,28 / 64 | 1,76 | 15,1 |
| 60 quadros por segundo | 500 | 0,28 / 65 | 1,88 | 23,2 |
| 75 quadros por segundo | 500 | 0,28 / 66 | 2,01 | 21,6 |
| 90 quadros por segundo | 500 | 0,28 / 67 | 1,94 | 25,1 |
| 120 quadros por segundo | 500 | 0,27 / 67 | 2,02 | 23,5 |
| 144 quadros por segundo | 500 | 0,27 / 68 | 2,04 | 23,9 |
| variável, de 24 a 144 | 500 | 0,27 / 65 | 1,89 | 26,2 |
| 60, com quadros de 50 ms | 500 | 0,28 / 65 | 1,89 | 23,1 |
| 60, com quadros de 100 ms | 500 | 0,28 / 65 | 1,87 | 22,7 |

É uma execução por relógio. Os 44 resultados do *Realistic* são aprovados. No *Responsive*, HM_010 fica com limitação conhecida nos onze relógios, e HM_023 só é aprovado a 30 e a 45 quadros por segundo.

- **Velocidade (HM_003).** Não varia.
- **Distância de parada (HM_006).** No *Responsive*, cresce aos poucos com a taxa, de 59 para 68 cm. No *Realistic*, forma dois grupos, um de 84 cm e outro de 91 a 94, sem ordem com a taxa. A animação de parada é a mesma nos dois. A 75 quadros por segundo dá 84 aqui e 93 em tempo real. A causa dos dois grupos não foi investigada.
- **Apoio na virada (HM_010).** De 1,0 a 1,6 cm no *Realistic*, e de 1,6 a 2,0 no *Responsive*.
- **Deslizamento grave em HM_003, HM_006 e HM_010.** Não está nas tabelas. No *Realistic*, também cresce com a taxa: de 30 para 144 quadros por segundo, vai de 0,0 a 8,6 cm, de 0,0 a 6,3 e de 1,2 a 11,8. **É efeito da medida**: ela só soma o que passa de 30 cm/s, e com mais quadros pega melhor os instantes em que o pé pousa e sai. As posições gravadas a 144 quadros por segundo, lidas uma a cada cinco, dão nesses três testes o mesmo que a sessão de 30, ou menos. No *Responsive*, a diferença é de até 2,9 cm.
- **Descida da escada (HM_023).** É o que mais varia. **No *Realistic*, o deslizamento grave cresce com a taxa: 1,2 cm a 30 quadros por segundo, 14,9 a 144.** A média por apoio vai de 1,9 para 3,6 cm. Aqui não é só a medida: a mesma leitura, uma posição a cada cinco, não desfaz o aumento. Mas são os mesmos apoios em todas as taxas, e o pé anda pouco em todas: do pousar ao sair, 1,3 cm em média a 30 quadros por segundo e 2,3 a 144. O apoio que mais muda é o do pé esquerdo aos 2,2 s, de 3,7 para 7,6 cm. O motivo não foi isolado. No *Responsive*, vai de 5,3 a 26,2, sem ordem com a taxa.

## Tempo real

Na fase 2, uma execução por teto:

<!-- tabela 02.8 -->

| Teto | Taxa alcançada | HM_033: aprovadas | HM_033: até parar (s) | HM_033: maior resto (cm/s) | HM_006: distância (cm) | HM_010: grave (cm) | HM_023: grave (cm) |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 30 | 30 | 0 de 1 | não parou | 28,8 | 91 | 1,2 | 2,7 |
| 60 | 60 | 1 de 1 | 0,23 | 0,0 | 92 | 3,2 | 5,8 |
| 90 | 88 | 0 de 1 | 0,22; 2 de 6 não pararam | 13,4 | 93 | 8,8 | 10,5 |
| 120 | 90 | 0 de 1 | 0,22; 2 de 6 não pararam | 11,5 | 93 | 7,6 | 9,0 |

Na versão final:

<!-- tabela 02.9 -->

| Teto | Taxa alcançada | HM_033: aprovadas | HM_033: até parar (s) | HM_033: maior resto (cm/s) | HM_006: distância (cm) | HM_010: grave (cm) | HM_023: grave (cm) |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 24 | 24 | 2 de 2 | 0,21 | 0,0 | 84 (84 a 84) | 1,3 (1,3 a 1,3) | 1,4 (1,4 a 1,4) |
| 30 | 30 | 2 de 2 | 0,20 | 0,0 | 91 (91 a 91) | 1,2 (1,2 a 1,2) | 1,2 (1,2 a 1,2) |
| 45 | 45 | 2 de 2 | 0,18 | 0,0 | 92 (92 a 92) | 4,7 (4,7 a 4,7) | 6,3 (6,2 a 6,4) |
| 60 | 60 | 2 de 2 | 0,17 | 0,0 | 93 (93 a 93) | 3,8 (3,2 a 4,4) | 5,1 (5,1 a 5,1) |
| 75 | 75 | 2 de 2 | 0,16 | 0,0 | 93 (93 a 93) | 7,3 (6,9 a 7,7) | 10,0 (9,9 a 10,1) |
| 90 | 86 | 2 de 2 | 0,16 | 0,0 | 93 (93 a 93) | 6,7 (5,7 a 7,8) | 9,2 (8,8 a 9,5) |
| 120 | 85 | 2 de 2 | 0,16 | 0,0 | 88 (84 a 93) | 7,2 (6,6 a 7,8) | 9,2 (8,7 a 9,7) |
| 144 | 86 | 2 de 2 | 0,16 | 0,0 | 93 (93 a 93) | 7,0 (6,0 a 7,9) | 9,7 (8,4 a 11,0) |

São duas execuções de cinco testes em cada teto, e as 80 foram aprovadas. O deslizamento grave também cresce aqui. Na escada, vai de 1,2 cm a 30 quadros por segundo para 9 a 10 a partir de 75; na virada de HM_010, de 1,2 para cerca de 7.

O teto não é garantia: a segunda coluna é a taxa que a máquina alcançou. Os tetos de 90, 120 e 144 pararam em 85 e 86, e não testam essas taxas. Para isso existe o relógio sintético.

## Repetir

```python
# Reports/Phase21Clocks: 2 perfis, 11 relógios. HM_033 três vezes, os outros quatro uma vez
run_phase21.start_clocks(3, tests=["HM_033"])
run_phase21.start_clocks(1, tests=["HM_003", "HM_006", "HM_010", "HM_023"])
# Reports/Phase21Rates: 5 testes, Realistic, 8 tetos, 2 vezes, tempo real
run_phase21.start_rates(runs=2)
```

Só o HM_033, num perfil e em dois relógios:

```python
run_phase21.start_clocks(3, tests=["HM_033"], configurations=("C_Realistic",), clocks=["S090", "SHitch100"])
```

As ablações do HM_033 rodam pela mesma função: `configurations=("R_Full", "R_NoStretch")`.

| Relógio | Quadros |
|---|---|
| `S024` a `S144` | Iguais, na taxa do nome |
| `SVar` | De 1/144 a 1/24 s, com variação lenta e ruído |
| `SHitch050`, `SHitch100` | 60 por segundo, com um quadro de 50 ou 100 ms a cada 0,7 s, em média |

## O que sustenta a independência no código

| Conta | Como evita a taxa |
|---|---|
| Frenagem e aceleração | Integradas pelo CharacterMovement, com o passo de tempo dele |
| Giro acima do limite de velocidade (`StepTurn`) | Decaimento exponencial. `Core.Locomotion.TurnAboveSpeed` exige que 30 e 120 quadros por segundo concordem em 0,5° |
| Deslocamento preciso (`HMPreciseMove`) | Desconta do caminho o que ainda será andado no quadro em curso. `Core.PreciseMove.FrameRate` confere a chegada em várias taxas |
| Leitura da raiz da animação | Janela fixa em segundos, não em quadros |
