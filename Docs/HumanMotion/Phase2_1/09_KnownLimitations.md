# Limitações conhecidas da fase 2.1

As da fase 2 continuam em [12_KnownLimitations.md](../Phase2/12_KnownLimitations.md), menos as que aparecem abaixo como resolvidas. As do template e da medição estão em [08_KnownIssues.md](../08_KnownIssues.md).

## Movimento

| Limitação | Efeito | Por que ficou assim |
|---|---|---|
| Não há animação de virada entre 90 e 180° no estilo Relaxed | De 120 a 150°, no *Realistic*, 26 de 290 apoios andam mais de 10 cm em cada execução. Eram 28 | **Limitação de assets.** A lista do que falta está em [03](03_PivotAndDirectionReversal.md) |
| Virar e reduzir a marcha ao mesmo tempo ainda arrasta um pé (HM_054, HM_056) | No *Realistic*, o p95 por apoio é de 24,2 e 44,0 cm, para uma meta de 6; antes, eram 8,6 e 41,1. Só com a sola no chão, 10,3 e 18,9; antes, 6,6 e 41,1. **Em HM_054, os dois p95 pioraram** | Entre 90 e 180° falta animação. De 15 a 45°, vindo do *sprint*, a causa não foi isolada. Ver [03](03_PivotAndDirectionReversal.md) |
| Um quadro de 100 ms no instante de soltar um toque | O HM_033 do *Realistic* falha nesse relógio: o comando dura mais que o pedido e a pausa encolhe | É limite do teste. HM_066 faz toques curtos com pausa de 1 s, mas só foi medido a 60 quadros por segundo |
| Não há animação de escada | A descida tem o passo do piso plano | **Limitação de assets.** Ver [05](05_StairsAndGroundAdaptation.md) |
| Ao terminar um deslocamento curto, um pé viaja até a pose de repouso | Vira um passo curto, e não um arrasto, quando passa de 60 cm/s; abaixo disso desliza devagar. A posição cumpre a meta, e os pés não: só com a sola no chão, o p95 do *Realistic* é de 10,5 cm em HM_063, 9,6 em HM_064 e 7,8 em HM_065, para um limite de 6. No *Responsive*, 11,1, 10,1 e 8,1 | Faltam passos de ajuste de 10 a 30 cm. Ver [04](04_MicroLocomotion.md) |
| Com a bola do pé em cima da quina de um degrau, a telemetria mede o pé abaixo do piso (HM_078) | 7,5 cm no p95, com o pé assentado | Erro da medida: a inclinação do chanfro é estendida até o calcanhar. A métrica não foi mudada, para continuar comparável. Ver [05](05_StairsAndGroundAdaptation.md) |
| Na rampa de 30°, os pés deslizam mais que o limite (HM_084) | 4,8 cm por apoio nos dois perfis, para um limite de 3. Deslizamento p95 de 54,9 cm/s no *Realistic* e 54,0 no *Responsive*, para um limite de 30. No *Realistic* quase não mudou com as correções | Nenhum ajuste foi feito para esse caso |
| **No *Responsive*, HM_084 é falha funcional** | Na descida da rampa de 30°, a pelve chega a 309 cm/s, para um limite de 300 | Nenhum ajuste foi feito para esse caso. O original também falha, com 302 |
| Na descida da escada, o deslizamento do *Realistic* cresce com a taxa de quadros (HM_023) | Deslizamento grave de 1,2 cm a 30 quadros por segundo e de 14,9 a 144, no relógio sintético. Do pousar ao sair, o pé anda 1,3 cm em média a 30 e 2,3 a 144. O teste é aprovado em todos os relógios | O motivo não foi isolado. Correndo, parando e virando a medida também cresce, mas ali o efeito é dela, e não do pé. Ver [02](02_FrameRateIndependence.md#movimentos-comuns) |
| Mudar de ideia no meio de uma parada ou de uma virada ainda arrasta um pé, e em três testes piorou | **As metas de arrasto das viradas não foram cumpridas.** Somando HM_051 a HM_061, no *Realistic*, a média é de 2,9 cm, para uma meta de 3, e o p95, de 8,4, para uma meta de 6. Apoios acima de 10 cm, antes e depois das correções: 41 de 925 e 43 de cerca de 920. HM_058 foi de 0 para 6 em 89, HM_053 de 4 para 7 e HM_054 de 4 para 6. HM_056 melhorou de 19 para 12 | As correções das viradas entraram juntas, e a origem da piora não foi isolada. Ver [03](03_PivotAndDirectionReversal.md) |
| No *Responsive*, parar andando no meio da descida deixa um pé no ar (HM_078) | A sola esquerda fica de 9 a 11,3 cm acima do degrau enquanto ele está parado. No original são 18. No *Realistic*, um pé fica assim só por 0,3 s, enquanto assenta | O pé chega a pousar e sobe quando o outro volta ao degrau de cima. A causa não foi isolada, e nenhum critério do teste acusa |
| Alternar 180° várias vezes a cada 0,2 a 0,5 s (HM_062) | Arrasto alto, também com a sola no chão: o pior apoio vai de 43 a 51 cm no *Realistic* e de 37 a 70 no *Responsive*. No *Realistic*, baixou a cada 0,5 s (de 59 para 51) e a cada 0,3 (de 53 para 43), e dobrou a cada 0,2 (de 23 para 46) | O corpo é chamado de volta no meio da virada |
| Os toques curtos do *Realistic* ainda são mais longos que os do *Responsive* | Até parar, 0,16 a 0,21 s, contra 0,07 a 0,10 | É a inércia declarada, que não mudou |
| No *Responsive*, uma série de toques curtos arrasta mais um pé do que antes (HM_033) | A 60 quadros por segundo, o maior apoio foi de 3,4 para 24,4 cm. Com a sola no chão, 9,7. A resposta aos toques não mudou | A causa não foi isolada. Ver [06](06_RegressionTests.md#quais-não-foram-aprovados-e-por-quê) |

## Piso

| Limitação | Efeito | Por que ficou assim |
|---|---|---|
| No personagem original, o pé sobe em móveis de até 75 cm acima dele | Defeito do template, visível ao lado de mesas | O original não é alterado |
| Nos dois perfis, um tampo entre 45 e 50 cm acima do pé ainda pode ser tomado por degrau | O pé sobe onde o corpo não subiria | A folga de 5 cm protege os degraus de verdade |

## Deslocamento preciso

- Vai em linha reta. Não desvia de obstáculos: termina em `Blocked`.
- Anda sempre na marcha de caminhada, até 165 cm/s.
- Até 7 cm a cápsula não anda. Quem pede 5 cm fica a 5 cm.
- Não foi medido no perfil *Original*, em *strafe* do jogador, agachado nem sobre degraus.

## Medição

- **O JSON não guarda o commit.** Guarda a data da compilação e a assinatura do perfil. O commit fica em `batches.jsonl`, por bateria, e só nas iniciadas depois que esse registro existe.
- `F_OriginalSlow` e `R_OriginalAcceleration` usam aceleração constante de 800 cm/s². É a do original andando e correndo. No sprint, acima de 300 cm/s, a dele cai com a velocidade, e em HM_004 e HM_007 a referência arranca mais depressa que ele. Ver [01](01_BaselineAndMethodology.md).
- O "antes" das viradas tem uma execução, e já inclui a correção do HM_033. Para o HM_033, o "antes" é o de `Phase21ClocksBefore`.
- O relógio sintético não mede custo nem atraso de entrada. Com quadros iguais, as repetições saem idênticas, e não mostram dispersão.
- Nada foi medido em executável empacotado, em rede ou com controle físico.

## Resolvidas nesta fase

| Limitação da fase 2 | O que mudou |
|---|---|
| HM_033 passava a 60 quadros por segundo e era reprovado a 30, 90 e 120 | Causa isolada e corrigida. No *Realistic*, passa em 10 dos 11 relógios sintéticos e nas 16 execuções em tempo real, com tetos de 24 a 144. Ver [02](02_FrameRateIndependence.md) |
| Virar 30 ou 45° e reduzir a marcha passava do prazo para assumir a direção (HM_054, HM_056) | O termo de giro que faltava é aplicado. Os dois cumprem o prazo em todos os ângulos, nos dois perfis. O critério não foi mudado. O arrasto dos pés continua, e o p95 de HM_054 piorou: ver acima |
