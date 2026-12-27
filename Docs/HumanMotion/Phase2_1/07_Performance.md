# Desempenho da fase 2.1

As metas são as da fase 2: menos de 0,30 ms a mais na *game thread* por personagem principal, e menos de 0,75 ms a mais na avaliação da animação. Com um personagem, o quadro do *Realistic* ficou 0,42 ms mais longo que o do original; na fase 2 eram 0,39. As três metas foram cumpridas com um personagem, a da resposta visual nos 12 testes medidos. As da *game thread* e da animação se apoiam em uma captura do Unreal Insights por configuração, sem repetição. Com dez personagens, a animação do *Realistic* custa 1,41 ms a mais por personagem.

Máquina: i5-11400F, RTX 3060, Unreal Engine 5.9.0, no editor. A versão final foi medida em 27/12/2026, e a da fase 2, em 26/12/2026. **Nada foi medido em executável empacotado.**

## O que foi acrescentado

| Parte | Quando roda | Consultas físicas novas |
|---|---|---:|
| Faixas de velocidade nos bancos de virada | Ao virar | 0 |
| Termo de giro acima do limite de velocidade | Só acima do limite, com entrada e fora de virada | 0 |
| Passo curto do pé solto | A cada quadro, no nó de pose | 0 |
| Leitura da raiz numa janela | Em paradas casadas | 0 |
| Trajetória com parada planejada e giro | A cada quadro; sem pedido, não altera nada | 0 |
| Deslocamento preciso (`MoveTo`) | Só com um pedido em andamento | 0 |
| Parede perto do corpo | A cada quadro, andando no chão | 1 sobreposição |
| Pé diante da parede | Com algo a até 90 cm do corpo, para o pé que está à frente dele | 1 traço, e outro se ele acertar algo |

Fora as duas últimas linhas, são contas curtas, sem consulta ao mundo. O ponto a vigiar é a virada: mais bancos valem ao mesmo tempo nas faixas em comum, e a busca compara mais poses por alguns quadros. **Esse custo não foi medido:** o benchmark e as capturas só correm em círculo, e o custo próprio, abaixo, não inclui a busca.

## Custo próprio

Medido pelo próprio componente e pelo nó, a cada quadro dos testes, em tempo real, com 3 execuções de cada. Mediana / p95, em ms:

<!-- tabela 07.1 -->

| Perfil | Teste | Componente, fase 2 | Componente, depois | Nó de pose, fase 2 | Nó de pose, depois |
|---|---|---:|---:|---:|---:|
| Realistic | HM_003 Correr em linha reta | 0,057 / 0,075 | 0,060 / 0,081 | 0,017 / 0,019 | 0,019 / 0,021 |
| Realistic | HM_010 Mudança de direção de 135 graus | 0,060 / 0,086 | 0,060 / 0,081 | 0,017 / 0,020 | 0,018 / 0,021 |
| Realistic | HM_023 Descer escada | 0,077 / 0,123 | 0,086 / 0,127 | 0,017 / 0,021 | 0,019 / 0,022 |
| Responsive | HM_003 Correr em linha reta | 0,057 / 0,076 | 0,058 / 0,077 | 0,016 / 0,019 | 0,017 / 0,022 |
| Responsive | HM_010 Mudança de direção de 135 graus | 0,058 / 0,080 | 0,059 / 0,077 | 0,017 / 0,019 | 0,018 / 0,022 |
| Responsive | HM_023 Descer escada | 0,066 / 0,118 | 0,075 / 0,127 | 0,017 / 0,019 | 0,019 / 0,022 |

Esses tempos incluem o custo de medir: não são custo absoluto. As medianas subiram até 0,009 ms no componente e 0,002 ms no nó, cerca de 13% no pior caso. As duas versões foram medidas em sessões diferentes do editor, e só de uma sessão para outra os mesmos sistemas já variaram de 24% a 50% ([fase 2](../Phase2/10_PerformanceComparison.md)): a tabela não prova que o custo aumentou.

**A versão final traz também a fase 3.** A percepção e a interação ficam ligadas, sem nenhuma ação em curso, e o nó lê a pose para elas mesmo com tudo desligado: em HM_003, o nó do *Desligado* passou de 0,001 para 0,012 ms. As tabelas do custo próprio e do quadro inteiro não separam a fase 2.1 da fase 3. As capturas, em [Metas](#metas), separam os componentes da interação: 0,01 ms na *game thread*.

## Quadro inteiro

Benchmark sem teto de quadros: 24 blocos, configurações em ordem sorteada dentro de cada bloco, 90 quadros por configuração em cada bloco, personagens correndo em círculo, telemetria e HUD desligados. Diferença para o original, com intervalo de 95%:

<!-- tabela 07.2 -->

| Personagens | Versão | Original (ms) | Realistic | Responsive | Desligado |
|---:|---|---:|---:|---:|---:|
| 1 | fase 2 | 10,81 | +0,39 (0,32 a 0,48) | +0,15 (0,03 a 0,39) | +0,10 (−0,02 a 0,18) |
| 1 | depois | 11,11 | +0,42 (0,23 a 0,60) | +0,09 (−0,26 a 0,47) | +0,07 (−0,34 a 0,45) |
| 5 | fase 2 | 12,37 | +0,59 (0,30 a 0,80) | +0,10 (−0,21 a 0,19) | +0,27 (−0,02 a 0,51) |
| 5 | depois | 12,57 | +0,66 (0,44 a 0,74) | +0,40 (0,29 a 0,55) | +0,13 (−0,02 a 0,31) |
| 10 | fase 2 | 14,19 | +2,31 (1,90 a 2,49) | +0,51 (0,21 a 0,70) | +0,53 (0,35 a 0,89) |
| 10 | depois | 14,46 | +2,00 (1,83 a 2,20) | +0,77 (0,64 a 0,95) | +0,31 (0,14 a 0,77) |

Um intervalo que passa por zero não se distingue de zero. As duas versões foram medidas em momentos diferentes: a comparação válida é entre as **diferenças** para o original, e não entre os quadros inteiros. O benchmark da fase 2 é anterior a uma correção daquela fase: o *Desligado* dele ainda media o piso.

- **Realistic:** nenhuma mudança que se possa medir. Os intervalos das duas versões se cruzam com 1, 5 e 10 personagens. A tabela usa a mediana de cada bloco. Pela média, como na fase 3, a diferença com 1 personagem fica em +0,41 ms, e o intervalo encosta em zero (0,00 a 0,73). Com 10, ele ainda custa 2,00 ms a mais que o original, 0,20 por personagem.
- **Responsive:** com 5 personagens, passou de +0,10 para +0,40 ms, e os intervalos não se cruzam. Com 10, foi de +0,51 para +0,77: os intervalos se cruzam por pouco, e a diferença entre as versões, de 0,27 (0,01 a 0,60), está no limite do que se mede. Com 1, nenhuma diferença que se possa medir. É um benchmark por versão, em sessões diferentes do editor, e a causa não foi isolada.

## Metas

| Meta | Fase 2 | Versão final |
|---|---|---|
| Menos de 0,30 ms a mais na *game thread* | +0,13 ms, em captura do Insights | Cumprida: +0,10 ms, em captura do Insights |
| Menos de 0,75 ms a mais na animação | +0,37 ms, em captura do Insights | Cumprida: +0,25 ms, em captura do Insights |
| Resposta visual até 50 ms mais lenta | +33 ms no pior teste | Cumprida nos 12 testes medidos: +33 ms no pior caso do *Realistic*, nada no *Responsive* |

As capturas são de 27/12/2026, uma por configuração, com os personagens correndo em círculo. Em ms por quadro, somados os personagens e um manequim do laboratório, presente em todas:

<!-- tabela 07.3 -->

| Parte | Original, 1 | Desligado, 1 | Realistic, 1 | Responsive, 1 | Original, 10 | Realistic, 10 |
|---|---:|---:|---:|---:|---:|---:|
| Animação em *worker thread* | 1,05 | 1,14 | 1,30 | 1,11 | 11,99 | 26,13 |
| … Motion Matching | 0,32 | 0,33 | 0,61 | 0,32 | 3,25 | 19,83 |
| … nó `HM Body Mechanics` | — | 0,01 | 0,02 | 0,02 | — | 0,17 |
| Animação na *game thread* | 0,33 | 0,34 | 0,34 | 0,34 | 1,57 | 1,80 |
| Componente de locomoção | — | 0,02 | 0,08 | 0,08 | — | 0,37 |
| Percepção, interação e alcance | — | 0,01 | 0,01 | 0,01 | — | 0,04 |
| Mundo na *game thread* (`UWorld_Tick`) | 2,71 | 2,81 | 3,02 | 2,86 | 5,78 | 7,52 |
| Só a espera na *game thread* (`WaitForTasks`) | 0,88 | 0,95 | 1,13 | 0,94 | 0,00 | 1,03 |

Os eventos nomeados, ligados nas capturas, encarecem tudo um pouco: a tabela serve para comparar colunas, não como custo absoluto. Os cronômetros de animação só existem em parte do trecho gravado, e a soma deles foi dividida só pelos quadros em que aparecem: 887 de 1.377 no *Realistic* com um personagem. Dividir por todos daria um custo menor que o real. A espera entra pelo tempo exclusivo: o inclusivo conta também o que a thread executa enquanto espera. Como capturar e ler: [fase 3](../Phase3/19_Performance.md#repetir).

**Game thread.** As duas colunas das metas são a mesma medida: só o trabalho, sem a espera. Na versão final, os 0,10 ms são 0,08 do componente de locomoção, 0,01 da percepção e da interação e 0,01 da animação. O `game_ms` do benchmark dá mais, +0,37 ms (0,26 a 0,56), porque conta também a espera e é quase igual ao quadro inteiro: 11,09 de 11,11 ms no original. A captura mostra a diferença: o mundo inteiro sobe 0,31 ms, e 0,26 são espera. Contado assim, o trabalho a mais é de 0,05 ms, ainda menos que a soma das partes. Por `game_ms`, a fase 2 já dava +0,38 ms (0,30 a 0,43): entre as versões não há diferença mensurável.

**Animação.** O aumento do *Realistic* está no Motion Matching, que vai de 0,32 para 0,61 ms. O nó próprio custa 0,02. Na fase 2, o aumento era de 0,37 ms: são capturas únicas, de sessões diferentes do editor, e não provam que o custo caiu.

**Dez personagens.** A soma da animação vai de 12,0 para 26,1 ms: 1,41 a mais por personagem, acima dos 0,75. A meta é do personagem principal, e não de uma multidão. O aumento está de novo no Motion Matching, como na fase 2, que descreve [por que ele cresce com o número de personagens no editor](../Phase2/10_PerformanceComparison.md#por-que-10-personagens-custam-mais-no-realistic). Essa soma é de várias threads: no quadro inteiro, o benchmark mede 2,00 ms a mais com dez, 0,20 por personagem. O *Responsive* com dez não foi capturado.

**Resposta visual.** São 12 testes em tempo real, com 3 execuções e teto de 60 quadros por segundo. O pior caso vai de 67 para 100 ms, dois quadros a mais, em 5 dos 12: HM_002, HM_019, HM_022, HM_023 e HM_042. Nos outros 7, nada muda. A bateria da fase 2 tinha 50 testes. Em relógio sintético a 60 quadros por segundo, nos 33 testes de HM_051 a HM_086 que têm essa medida, o pior caso também é de +33 ms no *Realistic*, e de +17 ms no *Responsive*, só em HM_083.

## Repetir

```python
import run_baseline
run_baseline.start_phase2_benchmark()    # Saved/HumanMotion/Benchmarks/phase2_01, _05 e _10
```

Uma bateria por vez, sem compilação ao mesmo tempo e com o editor em primeiro plano. O que a análise faz com o arquivo está em [10_PerformanceComparison.md](../Phase2/10_PerformanceComparison.md), da fase 2.
