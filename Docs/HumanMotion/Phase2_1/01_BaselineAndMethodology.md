# Baseline e metodologia da fase 2.1

A fase 2 comparou o personagem original, a 200, 500 e 700 cm/s, com o *Realistic*, a 165, 375 e 585. Parte da melhora podia vir só de andar mais devagar. Esta fase refaz a comparação com a velocidade separada da mecânica, troca o relógio da máquina por um relógio escolhido quando a pergunta é sobre a taxa de quadros, e cobre com testes o que a fase 2 só via a olho: viradas em todos os ângulos, deslocamentos curtos, escadas em outras marchas.

Medido no editor, num i5-11400F com uma RTX 3060, na Unreal Engine 5.9.0. O "antes" é de 26/12/2026, e a versão final, de 27/12/2026. **Nada foi medido em executável empacotado.**

## Dois relógios, duas perguntas

| Relógio | O que responde | O que não responde |
|---|---|---|
| **Tempo real** | Como o jogo se comporta nesta máquina, com o teto de quadros pedido | O efeito do tamanho do quadro: a taxa alcançada pode ser outra. Na fase 2, os tetos de 90 e 120 chegaram a 88 e 90 |
| **Sintético** | O que muda só por causa da duração do quadro, de 24 a 144 por segundo, com quadros variáveis e com engasgos | Custo, atraso de entrada, esperas da máquina |

O relógio sintético é `UHMSyntheticTimeStep`. Ele entrega ao jogo uma lista de durações, tão depressa quanto a máquina conseguir. Todo resultado feito com ele leva `clock.kind = "synthetic"` no JSON, e fica em pasta separada. **Os dois tipos nunca entram na mesma média.**

A cada repetição, o primeiro quadro tem outra duração, para que os comandos caiam em outro ponto do quadro. **Nos relógios de quadros iguais isso não teve efeito**: as três repetições do HM_033 saem iguais, com diferença de até 0,02 cm, e valem por uma. Só mudam de uma repetição para outra o relógio variável e os que têm engasgos.

## Configurações

| Configuração | Personagem | O que isola |
|---|---|---|
| `A_Original` | `SandboxCharacter_CMC`, do template | Referência |
| `B_Disabled` | `BP_HM_Character` com o perfil *Original* e tudo desligado | Prova de que o plugin, desligado, não altera nada. Tem de repetir A |
| `C_Realistic` | Perfil *Realistic* | |
| `D_Responsive` | Perfil *Responsive* | |
| `E_RealisticFast` | A mecânica do *Realistic* a 200, 500 e 700 cm/s, com os bancos de animação do original | A mecânica, sem a vantagem de andar mais devagar |
| `F_OriginalSlow` | O original a 165, 375 e 585 cm/s | A velocidade, sem a mecânica |

`E` e `F` são perfis de estudo: existem só na memória, durante a bateria. Nenhum asset é gravado.

- `C − F` compara os dois na mesma velocidade. É a diferença que se pode atribuir à mecânica e ao estilo de animação do *Realistic*.
- `E − A` compara os dois na velocidade do original.
- `F − A` é o efeito de só andar mais devagar.

### Limite do `F_OriginalSlow`

A referência usa aceleração constante de 800 cm/s² nas três marchas. Andando e correndo, o original também: 800 em toda a arrancada (HM_002 e HM_003). **No sprint, não.** Ali a aceleração dele cai em linha reta a partir de 300 cm/s: 675 cm/s² a 400 cm/s, 550 a 500 e 425 a 600 (HM_004 e HM_007). São medidas do `A_Original` na bateria da fase 2.

Nesses dois testes, os únicos de sprint da comparação, `F` arranca mais depressa do que o original arrancaria. Nos outros dez a ressalva não se aplica.

A ablação `R_OriginalAcceleration` usa os mesmos 800 constantes. Os seis testes da bateria de ablações não têm sprint, e neles o valor é o do original. Num teste de sprint, não seria.

## Ablações

Doze variações do *Realistic*, cada uma sem uma parte: a aceleração própria, trocada pela do original; a parada casada com a animação; a espera do pé; o alongamento da frenagem; e cada uma das funcionalidades `Inertia`, `Braking`, `CurveCorrections`, `MotionMatching`, `FootStabilization`, `PelvisAdjustment`, `ProceduralLean` e `SecondaryMotion`. `R_Full` é o perfil inteiro, na mesma bateria.

Uma ablação diz o que piora quando uma parte sai. Não diz quanto essa parte melhora sozinha: as partes dependem umas das outras.

## O que é "antes" e o que é "depois"

| Nome | Compilação | O que já estava corrigido |
|---|---|---|
| **Fase 2** (`Phase2`, `Phase2Rates`) | A da fase 2 | Nada desta fase |
| **Antes, relógio** (`Phase21ClocksBefore`) | 26/12, 14:05 UTC | Nada: só o relógio sintético foi acrescentado. O perfil é o da fase 2. **É o "antes" do HM_033** |
| **Antes, viradas** (`Phase21PivotsBefore`) | 26/12, 15:01 UTC | **A parada do HM_033 já estava corrigida.** As viradas, os pés e as escadas, não |
| **Depois** | A final, de 27/12, 04:17 UTC | Tudo |

O segundo "antes" não é o estado da fase 2: é o estado anterior às correções das viradas. Os testes HM_051 a HM_086 não existiam na fase 2. **Ele não serve de "antes" para o HM_033**, porque já contém a correção dele: qualquer parada curta medida nessa pasta já é a parada corrigida.

A assinatura do *Responsive* mudou dentro da própria fase 2, de `625eaa25` para `aac2bdd1`, quando o perfil ganhou o parâmetro `GaitStepSettle`, que nele vale zero. A assinatura é calculada sobre o texto de todas as propriedades: uma propriedade nova a altera, mesmo sem mudar nenhum valor. A última compilação da fase 2 já traz `aac2bdd1`.

Os resultados de compilações intermediárias foram separados em `Reports/_versoes_anteriores` e não entram em nenhuma tabela. O gerador também confere a data da compilação.

## Procedência de cada medição

<!-- tabela 01.1 -->

| Pasta em `Reports` | Conteúdo | Resultados | Execuções por teste | Compilação (UTC) | Perfil |
|---|---|---|---|---|---|
| `Phase2` | Bateria da fase 2, tempo real | 600 em 4 pastas | 3 | 2026-12-26 01:25:11, 2026-12-26 04:04:17 | Realistic `92fcca53`; Responsive `625eaa25` |
| `Phase2Rates` | Taxas de quadros da fase 2, tempo real | 96 em 8 pastas | 1 | 2026-12-26 04:04:17 | Realistic `92fcca53` |
| `Phase21ClocksBefore` | "Antes": relógio sintético | 188 em 46 pastas | 1 a 3 | 2026-12-26 14:05:24 | Realistic `92fcca53`; Responsive `aac2bdd1` |
| `Phase21PivotsBefore` | "Antes": HM_051 a HM_086, relógio sintético | 36 em 1 pasta | 1 | 2026-12-26 15:01:34 | Realistic `92fcca53` |
| `Phase21` | Seis configurações, tempo real | 216 em 6 pastas | 3 | 2026-12-27 04:17:22 | Realistic `43e271c0`; Responsive `28103f45` |
| `Phase21Ablations` | Ablações, tempo real | 156 em 13 pastas | 2 | 2026-12-27 04:17:22 | Realistic `43e271c0` |
| `Phase21Clocks` | Relógio sintético | 244 em 22 pastas | 1 a 3 | 2026-12-27 04:17:22 | Realistic `43e271c0`; Responsive `28103f45` |
| `Phase21Rates` | Taxas de quadros, tempo real | 80 em 8 pastas | 2 | 2026-12-27 04:17:22 | Realistic `43e271c0` |
| `Phase21Pivots` | HM_051 a HM_086, relógio sintético | 180 em 3 pastas | 1 a 3 | 2026-12-27 04:17:22 | Realistic `43e271c0`; Responsive `28103f45` |

O JSON de cada resultado guarda a configuração, o perfil e a assinatura dele, a data da compilação, o relógio, as velocidades declaradas e todas as verificações. **Não guarda o commit.** Quem o guarda é `batches.jsonl`, na pasta de cada bateria iniciada por `run_phase21.py`: uma linha com a hora, o commit e quantos arquivos de `Plugins` e `Tools` tinham mudança ainda sem commit. Nas baterias finais desta fase, é `07acacd`, com 3 a 5 arquivos nessa situação: os dois Animation Blueprints e o mapa, que os geradores regravaram pouco antes, e, nas últimas, `hm_reach.py` e o teste dele, que só escrevem relatório. São os arquivos do commit seguinte. As pastas do "antes" são anteriores a esse registro, e nelas a correspondência se faz pela data da compilação.

## Como os números são resumidos

- Cada célula é a **mediana** das repetições, com o mínimo e o máximo entre parênteses. O mínimo e o máximo são a dispersão observada, não um intervalo de confiança.
- p95 usa interpolação entre as amostras (tipo 7).
- Em `Phase21` e `Phase21Ablations`, a ordem das configurações se inverte a cada rodada, para que uma máquina que esquenta não favoreça sempre a mesma. Em `Phase21Rates` a ordem dos tetos é a mesma em todas as rodadas.
- Uma configuração só é comparada a outra da mesma pasta, com o mesmo relógio e a mesma compilação.

### Duas medidas de pé

| Medida | O que é | Origem |
|---|---|---|
| **Deslizamento grave** | Centímetros que o pé apoiado anda a 30 cm/s ou mais | Fase 2, para poder comparar |
| **Arrasto por apoio** | Quanto o pé anda no plano entre pousar e sair do chão | Nova. É a medida das metas de virada: média até 3 cm, p95 até 6, pior até 10 |

O arrasto tem uma segunda versão, **só com a sola a até 2 cm do chão**. A curva de contato da animação às vezes diz "apoiado" com o pé já no ar: nesse caso o caminho existe, mas o olho não vê arrasto. As duas são publicadas, e nenhuma substitui a outra.

## Resultado: velocidade e mecânica separadas

### Deslizamento grave, cm

<!-- tabela 01.2 -->

| Teste | Movimento | `A_Original` | `B_Disabled` | `C_Realistic` | `D_Responsive` | `E_RealisticFast` | `F_OriginalSlow` |
|---|---|---:|---:|---:|---:|---:|---:|
| HM_002 | Andar em linha reta | 36,4 (36,4 a 36,4) | 36,4 (36,4 a 36,4) | 2,4 (2,4 a 2,4) | 26,7 (21,8 a 26,7) | 0,0 (0,0 a 0,0) | 11,5 (11,4 a 12,3) |
| HM_003 | Correr em linha reta | 19,9 (19,9 a 19,9) | 19,9 (19,9 a 23,3) | 2,4 (2,4 a 2,4) | 0,7 (0,7 a 0,7) | 0,6 (0,6 a 0,6) | 55,5 (54,7 a 55,5) |
| HM_004 | Sprint em linha reta | 16,8 (16,7 a 16,8) | 16,8 (16,8 a 16,8) | 0,0 (0,0 a 0,0) | 0,7 (0,7 a 0,7) | 0,5 (0,5 a 0,6) | 23,3 (23,3 a 23,3) |
| HM_006 | Correr e parar | 8,8 (8,8 a 8,8) | 8,8 (8,8 a 8,8) | 3,5 (3,5 a 3,5) | 1,5 (1,5 a 1,5) | 1,2 (1,2 a 1,2) | 67,6 (67,6 a 67,6) |
| HM_007 | Sprint e parar | 16,2 (16,2 a 16,2) | 16,2 (16,2 a 16,2) | 0,5 (0,5 a 0,5) | 0,7 (0,7 a 0,7) | 1,6 (1,6 a 1,7) | 36,2 (34,7 a 36,3) |
| HM_010 | Mudança de direção de 135 graus | 65,9 (65,9 a 66,0) | 65,9 (65,9 a 66,1) | 3,2 (3,2 a 3,2) | 11,9 (11,9 a 11,9) | 124,5 (111,7 a 124,5) | 79,6 (79,6 a 79,6) |
| HM_011 | Reversão de 180 graus | 16,8 (16,8 a 16,8) | 16,8 (16,8 a 16,8) | 9,5 (8,9 a 9,5) | 10,1 (10,1 a 10,1) | 54,9 (54,9 a 54,9) | 73,3 (72,5 a 73,3) |
| HM_019 | Subir rampa de 15 graus | 13,3 (13,3 a 13,3) | 13,3 (13,3 a 13,3) | 0,0 (0,0 a 0,0) | 0,5 (0,5 a 0,5) | 0,6 (0,5 a 0,6) | 22,7 (22,7 a 22,7) |
| HM_022 | Subir escada | 5,0 (5,0 a 5,0) | 5,0 (5,0 a 5,0) | 1,1 (0,0 a 1,1) | 3,3 (3,3 a 3,3) | 0,0 (0,0 a 0,0) | 14,3 (14,3 a 14,3) |
| HM_023 | Descer escada | 24,1 (24,1 a 24,1) | 24,1 (24,0 a 24,1) | 5,1 (5,1 a 5,1) | 23,2 (23,2 a 23,2) | 16,9 (16,9 a 16,9) | 14,1 (14,1 a 15,4) |
| HM_026 | Transposição de bloco preparado | 5,6 (5,6 a 5,7) | 5,6 (5,6 a 5,7) | 3,0 (3,0 a 3,0) | 7,6 (7,6 a 8,2) | 1,2 (1,2 a 1,7) | 30,0 (30,0 a 30,0) |
| HM_042 | Transição de rampa para piso plano | 7,8 (7,8 a 7,8) | 7,8 (7,8 a 7,8) | 7,7 (7,7 a 8,2) | 2,4 (2,3 a 3,0) | 0,5 (0,5 a 0,5) | 5,6 (5,1 a 5,6) |

### Deslocamento por apoio, cm

Média do pior pé, mediana das execuções / pior apoio de todas as execuções.

<!-- tabela 01.3 -->

| Teste | Movimento | `A_Original` | `B_Disabled` | `C_Realistic` | `D_Responsive` | `E_RealisticFast` | `F_OriginalSlow` |
|---|---|---:|---:|---:|---:|---:|---:|
| HM_002 | Andar em linha reta | 5,31 / 34,8 | 5,31 / 34,8 | 1,65 / 3,2 | 4,44 / 27,1 | 1,19 / 1,6 | 2,46 / 8,9 |
| HM_003 | Correr em linha reta | 2,15 / 18,3 | 2,15 / 21,7 | 1,45 / 3,7 | 0,57 / 2,4 | 0,56 / 2,0 | 4,68 / 23,8 |
| HM_004 | Sprint em linha reta | 1,32 / 10,0 | 1,32 / 10,0 | 0,75 / 2,1 | 0,60 / 1,9 | 0,56 / 1,7 | 1,65 / 5,9 |
| HM_006 | Correr e parar | 1,51 / 5,4 | 1,51 / 5,4 | 1,50 / 3,7 | 1,26 / 3,3 | 0,97 / 3,3 | 8,37 / 23,8 |
| HM_007 | Sprint e parar | 1,57 / 8,7 | 1,57 / 8,7 | 1,18 / 3,5 | 0,97 / 4,5 | 0,81 / 2,2 | 2,42 / 13,7 |
| HM_010 | Mudança de direção de 135 graus | 4,83 / 19,1 | 4,83 / 19,1 | 1,37 / 3,7 | 1,88 / 11,2 | 8,69 / 80,6 | 5,57 / 23,9 |
| HM_011 | Reversão de 180 graus | 1,90 / 6,6 | 1,90 / 6,6 | 1,68 / 4,8 | 1,50 / 7,6 | 7,07 / 55,4 | 5,03 / 23,8 |
| HM_019 | Subir rampa de 15 graus | 2,16 / 5,8 | 2,16 / 5,8 | 1,67 / 2,5 | 1,56 / 3,0 | 1,74 / 3,8 | 2,86 / 9,0 |
| HM_022 | Subir escada | 1,31 / 3,8 | 1,31 / 3,9 | 1,26 / 2,6 | 1,36 / 3,2 | 0,91 / 2,0 | 2,36 / 5,5 |
| HM_023 | Descer escada | 4,97 / 9,9 | 4,97 / 9,9 | 2,55 / 7,0 | 4,45 / 14,6 | 3,93 / 11,6 | 3,44 / 7,0 |
| HM_026 | Transposição de bloco preparado | 2,34 / 3,0 | 2,34 / 3,0 | 2,57 / 3,7 | 2,41 / 7,5 | 1,12 / 2,9 | 9,48 / 23,9 |
| HM_042 | Transição de rampa para piso plano | 2,39 / 5,9 | 2,39 / 5,9 | 2,52 / 4,5 | 1,93 / 5,9 | 1,92 / 5,2 | 2,50 / 5,8 |

### Quanto vem da velocidade e quanto vem da mecânica

Diferença do deslizamento grave, em cm. Negativo é melhor.

<!-- tabela 01.5 -->

| Teste | Movimento | Só a velocidade: F − A | Mecânica, na velocidade do Realistic: C − F | Mecânica, na velocidade do original: E − A | As duas juntas: C − A |
|---|---|---:|---:|---:|---:|
| HM_002 | Andar em linha reta | −24,9 | −9,1 | −36,4 | −34,0 |
| HM_003 | Correr em linha reta | +35,6 | −53,1 | −19,2 | −17,5 |
| HM_004 | Sprint em linha reta | +6,5 | −23,3 | −16,2 | −16,8 |
| HM_006 | Correr e parar | +58,8 | −64,1 | −7,5 | −5,3 |
| HM_007 | Sprint e parar | +20,0 | −35,6 | −14,5 | −15,6 |
| HM_010 | Mudança de direção de 135 graus | +13,7 | −76,4 | +58,6 | −62,7 |
| HM_011 | Reversão de 180 graus | +56,5 | −63,9 | +38,1 | −7,3 |
| HM_019 | Subir rampa de 15 graus | +9,4 | −22,7 | −12,8 | −13,3 |
| HM_022 | Subir escada | +9,4 | −13,3 | −5,0 | −3,9 |
| HM_023 | Descer escada | −10,0 | −8,9 | −7,2 | −19,0 |
| HM_026 | Transposição de bloco preparado | +24,4 | −27,0 | −4,5 | −2,6 |
| HM_042 | Transição de rampa para piso plano | −2,2 | +2,1 | −7,2 | −0,1 |
| **Soma** |  | +197,2 | −395,3 | −33,8 | −198,1 |

**A melhora do *Realistic* se mantém contra o original na mesma velocidade.** Ele desliza menos em 11 dos 12 testes, sem sobreposição entre as execuções. A exceção é HM_042, com 2,1 cm a mais.

**Andar mais devagar, sozinho, não explica a melhora.** O original fica pior em 9 dos 12 testes. Fica melhor ao andar em linha reta, com 24,9 dos 34,0 cm de diferença, ao descer a escada, com 10,0 dos 19,0, e em HM_042, com 2,2 cm. `F` usa as animações do original abaixo da velocidade em que ele as usa, e parte da piora pode vir daí. Isso não foi separado.

**Na velocidade do original, a mecânica melhora 10 testes e piora os dois de virada.** HM_010 vai de 65,9 para 124,5 cm, e HM_011, de 16,8 para 54,9. Ali, a mecânica sozinha não basta. `E` difere do *Realistic* na velocidade e nos bancos de animação, e esta comparação não diz qual dos dois faz falta.

`B_Disabled` repete `A_Original`. Nos 12 testes, nenhuma mediana de deslizamento grave difere em mais de 0,03 cm, e as distâncias de frenagem são iguais.

### Paradas

Soltar até parar (s) / distância de frenagem (cm).

<!-- tabela 01.4 -->

| Teste | Movimento | `A_Original` | `B_Disabled` | `C_Realistic` | `D_Responsive` | `E_RealisticFast` | `F_OriginalSlow` |
|---|---|---:|---:|---:|---:|---:|---:|
| HM_003 | Correr em linha reta | 0,25 / 58 | 0,25 / 58 | 0,48 / 84 | 0,28 / 65 | 0,35 / 86 | 0,18 / 32 |
| HM_006 | Correr e parar | 0,25 / 58 | 0,25 / 58 | 0,51 / 93 | 0,28 / 65 | 0,35 / 86 | 0,18 / 32 |
| HM_007 | Sprint e parar | 0,35 / 117 | 0,35 / 117 | 0,69 / 190 | 0,38 / 130 | 0,66 / 187 | 0,30 / 81 |

## Resultado: ablações

Deslizamento grave / deslocamento médio por apoio, cm.

<!-- tabela 01.6 -->

| Configuração | HM_003 | HM_006 | HM_010 | HM_011 | HM_023 | HM_026 |
|---|---:|---:|---:|---:|---:|---:|
| `R_Full` | 2,4 / 1,45 | 3,5 / 1,50 | 3,2 / 1,37 | 9,5 / 1,68 | 5,6 / 2,62 | 3,0 / 2,57 |
| `R_OriginalAcceleration` | 3,0 / 1,48 | 4,1 / 1,61 | 5,3 / 1,43 | 8,3 / 1,77 | 11,8 / 3,60 | 3,0 / 2,58 |
| `R_NoStopMatch` | 2,4 / 1,45 | 2,9 / 1,52 | 3,2 / 1,37 | 9,5 / 1,68 | 5,7 / 2,57 | 2,4 / 2,48 |
| `R_NoStepWait` | 2,4 / 1,45 | 3,8 / 1,50 | 3,2 / 1,37 | 9,5 / 1,68 | 6,0 / 2,62 | 3,0 / 2,57 |
| `R_NoStretch` | 2,4 / 1,45 | 2,9 / 1,52 | 3,2 / 1,37 | 9,5 / 1,68 | 5,1 / 2,55 | 2,4 / 2,48 |
| `R_NoInertia` | 22,3 / 1,98 | 13,3 / 1,91 | 84,9 / 6,21 | 24,2 / 2,90 | 12,2 / 2,84 | 25,0 / 7,52 |
| `R_NoBraking` | 2,4 / 1,46 | 3,2 / 1,70 | 3,2 / 1,37 | 66,0 / 7,23 | 5,1 / 2,56 | 99,8 / 34,84 |
| `R_NoCurves` | 2,4 / 1,45 | 3,5 / 1,50 | 39,0 / 3,55 | 16,4 / 2,18 | 5,1 / 2,55 | 3,0 / 2,57 |
| `R_NoMotionMatching` | 0,5 / 1,02 | 0,0 / 1,47 | 33,8 / 4,60 | 0,0 / 0,95 | 8,4 / 2,38 | 27,6 / 7,70 |
| `R_NoFeet` | 8,1 / 1,77 | 13,4 / 1,98 | 61,3 / 3,77 | 18,3 / 2,07 | 1,3 / 1,83 | 19,7 / 6,65 |
| `R_NoPelvis` | 2,6 / 1,47 | 3,5 / 1,50 | 3,3 / 1,37 | 10,1 / 1,71 | 8,3 / 3,02 | 2,7 / 2,54 |
| `R_NoLean` | 2,4 / 1,45 | 3,5 / 1,49 | 3,2 / 1,37 | 9,5 / 1,66 | 6,0 / 2,62 | 3,0 / 2,57 |
| `R_NoSecondary` | 2,9 / 1,46 | 3,5 / 1,50 | 3,2 / 1,38 | 9,5 / 1,69 | 5,1 / 2,55 | 3,0 / 2,57 |

São duas execuções por ablação. Em HM_023, a mesma configuração varia até 1,9 cm de uma para a outra: ali, uma diferença menor que isso não conta.

| Sem esta parte | O que muda no deslizamento grave |
|---|---|
| `Inertia` | Piora nos seis testes. A ablação mistura duas coisas: desligada, ela devolve também as velocidades do original |
| `FootStabilization` (`R_NoFeet`) | Piora em cinco. HM_010 vai de 3,2 para 61,3 cm. **Em HM_023 melhora**, de 5,6 para 1,3: na descida da escada, essa parte aumenta o deslizamento |
| `Braking` | Piora HM_011, de 9,5 para 66,0, e HM_026, de 3,0 para 99,8. Correr e parar em linha reta não muda |
| `CurveCorrections` | Piora as duas viradas: HM_010 vai a 39,0 e HM_011 a 16,4. Os outros não mudam |
| `MotionMatching` | Piora HM_010, para 33,8, HM_026, para 27,6, e HM_023, para 8,4. **Melhora HM_003, HM_006 e HM_011**, que ficam entre 0,0 e 0,5 |
| Aceleração própria | Piora HM_023, para 11,8, e HM_010, para 5,3. Nos outros, a diferença é de até 1,2 cm |
| `PelvisAdjustment` | Piora HM_023, para 8,3. Nos outros, até 0,7 cm |
| Parada casada, espera do pé, alongamento, `ProceduralLean` e `SecondaryMotion` | Nada além de 0,7 cm, ou da dispersão em HM_023. O que elas dão à pose, esta medida não mostra |

Sem a parada casada ou sem o alongamento, HM_026 deixa de ter ressalva. Ver [06](06_RegressionTests.md#hm_026-e-hm_042).

## Repetir

Com o editor em `L_HM_AnimationLab`, fora do PIE. Cada chamada volta na hora; os testes seguem em segundo plano. Uma bateria por vez.

```python
import sys, unreal
sys.path.append(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Tools/Unreal")
import run_phase21

run_phase21.start_comparable(3)   # Reports/Phase21: 12 testes, 6 configurações, 3 vezes, tempo real
run_phase21.start_ablations(2)    # Reports/Phase21Ablations: 6 testes, o Realistic inteiro e 12 variações, 2 vezes, tempo real
run_phase21.stop()                # encerra a bateria em andamento
```

Uma execução repetida substitui o resultado de mesmo teste, configuração e número. As outras pastas estão em [02_FrameRateIndependence.md](02_FrameRateIndependence.md) e [03_PivotAndDirectionReversal.md](03_PivotAndDirectionReversal.md).

Fora do editor, o relatório por configuração:

```powershell
python -X utf8 Tools\HumanMotion\hm_report.py --help
```
