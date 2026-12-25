# Baseline de movimento e desempenho

Medida em 25/12/2026, no editor, com um i5-11400F, uma RTX 3060 e a Unreal Engine 5.9.0. É a referência para qualquer mudança futura na locomoção.

## O que foi comparado

| Configuração | Personagem | Execuções |
|---|---|---:|
| A, original | `SandboxCharacter_CMC`, sem nada do HumanMotion | 90 (30 testes, 3 vezes) |
| B, derivado sem telemetria | `BP_HM_Character`, telemetria, HUD e visuais desligados | 30 (10 testes, 3 vezes) |
| C, derivado completo | `BP_HM_Character`, telemetria `Advanced`, HUD técnico e visuais ligados | 90 (30 testes, 3 vezes) |

Mapa, ponto de partida, entradas, duração, câmera e teto de 60 quadros por segundo são os mesmos. Um observador externo, igual nas três, faz a medição. Antes da coleta, os índices de Pose Search terminaram de ser construídos e 9 execuções de aquecimento foram separadas dos resultados.

As 210 execuções foram concluídas. Nenhuma tentativa foi descartada e nenhuma verificação funcional falhou.

## O personagem derivado se move como o original?

Sim, dentro do que esta medição distingue. Mediana de 3 execuções, com mínimo e máximo quando diferem:

| Teste | Medida | A, original | B, sem telemetria | C, completo |
|---|---|---:|---:|---:|
| HM_002, andar | velocidade estável (cm/s) | 200 | 200 | 200 |
| HM_002, andar | entrada até mover (ms) | 12,5 | 12,5 | 12,5 |
| HM_002, andar | até a velocidade estável (ms) | 238 | 238 | 238 |
| HM_002, andar | soltar até parar (ms) | 98 | 98 | 98 |
| HM_002, andar | frenagem (cm) | 8,3 | 8,3 | 8,3 |
| HM_003, correr | velocidade estável (cm/s) | 500 | 500 | 500 |
| HM_003, correr | entrada até mover (ms) | 12,5 | 12,5 | 12,5 |
| HM_003, correr | até a velocidade estável (ms) | 594 | 594 | 594 |
| HM_003, correr | soltar até parar (ms) | 248 | 248 [248–250] | 248 |
| HM_003, correr | frenagem (cm) | 58,3 | 58,3 | 58,3 |
| HM_004, sprint | velocidade estável (cm/s) | 700 | 700 | 700 |
| HM_004, sprint | entrada até mover (ms) | 12,5 | 12,5 | 12,5 |
| HM_004, sprint | até a velocidade estável (ms) | 1044 | 1044 | 1044 |
| HM_004, sprint | soltar até parar (ms) | 348 | 348 | 348 |
| HM_004, sprint | frenagem (cm) | 116,7 | 116,7 | 116,7 |

O tempo de entrada até mover é menor que um quadro porque o instante do cruzamento é interpolado entre duas amostras.

### Diferenças acima de 10%

De 332 comparações de medianas, 3 passaram de 10%, e nenhuma delas indica efeito do HumanMotion:

| Comparação | Original | Derivado | Explicação |
|---|---:|---:|---|
| HM_008, deslizamento p95 (cm/s), C | 59,3 [35,9–59,4] | 35,9 [35,8–59,4] | Há dois desfechos, 35,8 e 59,4, e os dois ocorrem no original e no derivado. O pé desliza por 5 ou 6 quadros na parada, conforme a fase do quadro, e o p95 cai exatamente nesse limite |
| HM_022, jerk p95 (cm/s³), B | 105 [13–216] | 83 [10–150] | Valor próximo de zero na escada: a variação dentro do original é maior que a diferença |
| HM_022, jerk p95 (cm/s³), C | 105 [13–216] | 118 [10–507] | Idem |

## Contato dos pés

Pior dos dois pés, mediana de 3 execuções. O deslizamento é a velocidade tangencial do ponto da sola que menos se move, durante o contato. A definição completa está em [04_Telemetry.md](04_Telemetry.md).

| Teste | Movimento | Deslizamento mediano (cm/s), A | Deslizamento p95 (cm/s), A | Deslizamento p95 (cm/s), C | Por apoio (cm), A | Penetração p95 (cm), A |
|---|---|---:|---:|---:|---:|---:|
| HM_001 | Parado 10 s | 0,0 | 0,2 | 0,2 | 0,5 | 0,1 |
| HM_002 | Andar em linha reta | 0,1 | 13,8 | 12,5 [12,5–13,8] | 1,1 | 0,7 |
| HM_003 | Correr em linha reta | 0,8 [0,7–0,8] | 19,0 [18,6–19,0] | 19,0 | 0,7 | 1,6 |
| HM_004 | Sprint em linha reta | 0,9 | 16,7 [16,4–16,7] | 16,7 [16,3–16,7] | 0,5 | 2,0 |
| HM_005 | Andar e parar | 0,2 | 7,7 | 7,7 | 1,4 | 0,5 |
| HM_006 | Correr e parar | 0,7 | 9,5 [9,4–9,5] | 9,5 [9,4–9,5] | 0,9 | 1,2 |
| HM_007 | Sprint e parar | 0,8 | 9,6 | 9,6 | 0,5 | 1,9 |
| HM_008 | Mudança de direção de 45 graus | 0,7 | 59,3 [35,9–59,4] | 35,9 [35,8–59,4] | 0,8 | 2,0 |
| HM_009 | Mudança de direção de 90 graus | 0,8 | 16,1 | 16,1 | 0,9 | 1,6 |
| HM_010 | Mudança de direção de 135 graus | 1,2 | 125,2 | 125,3 [125,2–125,6] | 1,6 | 2,1 |
| HM_011 | Reversão de 180 graus | 1,4 | 11,8 | 11,8 [11,8–11,9] | 1,1 | 2,1 |
| HM_012 | Deslocamento lateral | 0,7 | 24,2 [24,2–24,4] | 24,2 | 1,2 | 1,7 |
| HM_013 | Deslocamento para trás | 0,5 | 14,5 | 14,5 | 0,9 | 1,4 |
| HM_014 | Deslocamento diagonal | 0,8 [0,8–0,9] | 26,5 [24,0–26,7] | 26,5 [24,0–26,5] | 0,9 | 2,3 |
| HM_015 | Agachar e levantar | 0,1 | 3,1 | 3,1 | 1,2 | 0,1 |
| HM_016 | Movimento agachado | 0,6 | 9,9 [9,9–10,0] | 9,9 | 1,2 | 1,1 |
| HM_017 | Pulo parado | 0,1 | 4,3 | 4,3 [4,2–4,3] | 2,3 | 0,2 |
| HM_018 | Pulo em movimento | 0,7 | 7,9 | 7,9 | 1,2 | 1,5 |
| HM_019 | Subir rampa de 15 graus | 1,0 | 11,8 | 11,8 | 2,4 | 1,4 |
| HM_020 | Descer rampa de 15 graus | 1,3 | 22,2 [22,0–22,2] | 22,2 | 1,9 | 1,9 |
| HM_021 | Lateral na rampa | 0,4 | 33,8 | 33,8 [33,7–33,8] | 1,4 | 2,2 |
| HM_022 | Subir escada | 0,1 | 10,1 | 10,1 | 1,0 | 9,2 |
| HM_023 | Descer escada | 0,7 [0,7–0,8] | 43,5 | 43,5 | 5,4 | 0,3 |
| HM_024 | Correr contra a parede | 0,0 | 3,4 | 3,4 | 1,1 | 0,2 |
| HM_025 | Aproximação de obstáculo comum | 0,1 | 4,9 | 4,9 | 3,1 | 0,2 |
| HM_026 | Transposição de bloco preparado | 0,7 | 7,0 | 7,0 | 2,3 [2,2–2,3] | 1,5 |
| HM_027 | Transição andar e correr | 0,2 | 27,4 [27,3–27,4] | 27,3 [26,4–27,4] | 1,3 | 2,4 |
| HM_028 | Transição correr e sprint | 0,8 | 14,6 [13,7–14,6] | 14,6 | 0,6 | 2,0 |
| HM_029 | Movimento circular contínuo | 0,1 | 124,4 | 124,4 | 2,4 | 3,3 |
| HM_030 | Sequência combinada | 0,2 | 40,0 | 39,5 [39,0–40,0] | 1,3 | 1,9 |

### Onde o pé desliza

Na primeira execução de cada teste com o original, 345 de 14.397 amostras de contato (2,4%) passam de 30 cm/s. Elas se concentram nas transições, não nos ciclos:

| Situação | Animação | Pico (cm/s) |
|---|---|---:|
| HM_010, curva de 135° | `M_Neutral_Run_Turn_R_135_Lfoot` | 296 |
| HM_030, giro de 180° | `M_Neutral_Run_Turn_R_180_Lfoot` | 505 |
| HM_008, parada depois da corrida | `M_Neutral_Run_Stop_F_Rfoot` | 371 |
| HM_004, parada depois do sprint | `M_Neutral_Sprint_Stop_F_Lfoot` | 333 |
| HM_027, de andar para correr | `M_Neutral_Transition_Walk_to_Run_Rfoot` | 237 |
| HM_029, círculo | `M_Neutral_Run_Loop_FR` | 138 |

No HM_008, portanto, o valor alto vem da parada, e não da curva de 45°. A animação citada é a que estava ativa no quadro; isso mostra onde o deslizamento ocorre, não prova que a animação seja a causa.

## Custo da telemetria

Benchmark separado, sem teto de quadros: 24 blocos, 5 configurações em ordem sorteada dentro de cada bloco, 90 quadros por configuração, 2.160 quadros por configuração no total.

| Configuração | Custo próprio, mediana (ms) | p95 (ms) | Diferença de *game thread* para o original (ms) | Intervalo de 95% (ms) |
|---|---:|---:|---:|---:|
| Derivado, telemetria desligada | não há coleta | não há coleta | +0,041 | −0,150 a 0,231 |
| `Basic` | 0,031 | 0,042 | +0,163 | −0,026 a 0,381 |
| `Advanced` | 0,054 | 0,071 | +0,128 | −0,093 a 0,391 |
| `Advanced` com HUD técnico | 0,054 | 0,071 | +0,478 | 0,241 a 0,771 |

O custo próprio é cronometrado em volta da coleta e é a medida mais precisa. A diferença entre configurações inclui todo o resto do editor e tem resolução de cerca de ±0,2 ms: nas três primeiras linhas ela não se distingue de zero.

| Meta | Resultado |
|---|---|
| Desligada, perto de zero | Atendida: não há coleta, e a diferença não se distingue de zero |
| `Basic` abaixo de 0,2 ms por personagem | Atendida: 0,031 ms de custo próprio |
| `Advanced` documentada | 0,054 ms de custo próprio |

O HUD técnico é a parte cara: cerca de 0,3 ms a mais que a telemetria `Advanced` sozinha. Oculte-o ao medir desempenho.

O tempo de *render thread* é **indisponível** neste benchmark. A engine informou 0,0001 ms por quadro, valor impossível para um quadro desenhado, e o relatório o descarta.

## Custo por sistema e comparação com a auditoria

Um personagem correndo a 500 cm/s, mediana de 8 capturas com a mesma ferramenta da auditoria:

| Sistema | Auditoria, mapa da Epic (ms) | Original, laboratório (ms) | Derivado, desligado (ms) | Derivado, completo (ms) |
|---|---:|---:|---:|---:|
| Animação em *worker thread* | 1,14 | 0,87 | 0,90 | 0,95 |
| Motion Matching | 0,31 | 0,22 | 0,25 | 0,23 |
| Foot Placement | 0,08 | 0,04 | 0,04 | 0,04 |
| Offset Root Bone | 0,19 | 0,13 | 0,12 | 0,14 |
| Character Movement | 0,23 | 0,16 | 0,15 | 0,17 |

No laboratório, os sistemas de animação custam de 24% a 50% menos que na auditoria. O original e o derivado ficam próximos entre si, então a diferença não vem do HumanMotion. O mapa, a resolução e a sessão do editor eram outros; repetir a medida no mapa da Epic, para separar essas causas, está **pendente**.

As velocidades coincidem com as da auditoria: 200, 500 e 700 cm/s.

## Repetir

Com o editor aberto no laboratório e fora do PIE, no console Python:

```python
import sys, unreal; sys.path.append(unreal.Paths.project_dir() + 'Tools/Unreal'); import run_baseline; run_baseline.start()
```

A coleta completa leva cerca de 33 min. O benchmark, `run_baseline.start_benchmark()`, leva cerca de 5 min. Não compile nem use o editor durante a medição.

```powershell
python Tools\HumanMotion\hm_report.py compare Baseline/A_Original Baseline/B_TelemetryOff Baseline/C_TelemetryOn
```

## O que não foi medido

- Jogo empacotado. Todos os tempos incluem o custo do editor.
- Mais de um personagem ao mesmo tempo.
- Personagem Mover com a telemetria do HumanMotion.
- Naturalidade. As métricas descrevem contato, resposta e estabilidade; se o movimento parece humano é uma avaliação artística, que ainda não foi feita.
