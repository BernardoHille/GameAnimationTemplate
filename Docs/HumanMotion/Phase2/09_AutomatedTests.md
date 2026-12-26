# Testes automatizados da fase 2

Os 30 testes da fase 1 continuam com as mesmas entradas, limites e contas. A fase 2 acrescenta 20 e mede quatro configurações com os mesmos comandos.

## Configurações

| Nome | Personagem | Perfil | Para que serve |
|---|---|---|---|
| `A_Original` | Classe da Epic | nenhum | Referência |
| `B_Disabled` | HumanMotion | Original, com todas as funcionalidades desligadas | Mostra que o personagem derivado, sem as melhorias, se comporta como o original |
| `C_Realistic` | HumanMotion | Realistic | Entrega principal |
| `D_Responsive` | HumanMotion | Responsive | Resposta mais imediata |

Cada teste roda três vezes por configuração. As configurações se alternam teste a teste, e a ordem se inverte a cada repetição: uma variação da máquina atinge todas por igual.

## Testes novos

| Teste | Movimento | O que precisa acontecer |
|---|---|---|
| HM_031 | Caminhada com a alavanca de 20% a 100% | A velocidade cresce com a deflexão, sem trocar de marcha |
| HM_032 | Alavanca de 30% a 100% e de volta | Uma única troca para corrida na subida e uma única volta na descida |
| HM_033 | Seis toques de 0,15 s | Cada toque avança pouco, e a velocidade morre antes do seguinte |
| HM_034 | Soltar a entrada e retomar durante a frenagem | A frenagem é interrompida sem parar o personagem |
| HM_035 | Sprint e reversão | Freia, vira e corre de volta |
| HM_036 | Curvas de três raios | Mantém a velocidade e acompanha cada curvatura |
| HM_037 | Movimento em oito | Troca o lado da curva mantendo a velocidade |
| HM_038 | Cinco mudanças de direção, uma a cada 0,9 s | Assume cada direção antes da seguinte |
| HM_039 | Parada numa rampa de 15° | Para sem escorregar |
| HM_040 | Permanência numa escada | Fica imóvel, com os dois pés apoiados |
| HM_041 | Plano para rampa | Sem tropeço da pelve nem perda de velocidade |
| HM_042 | Rampa para plano | Sem salto da pelve nem perda do chão |
| HM_043 | Um pé num degrau, o outro no piso | Cada pé na altura do piso que tem embaixo |
| HM_044 | Trinta segundos parado | Os pés ficam onde estão e a pose nunca congela |
| HM_045 | Sprint e vinte segundos de recuperação | O esforço sobe, cai aos poucos, e a respiração acompanha |
| HM_046 | Controle do braço direito correndo | Só o braço direito muda |
| HM_047 | Pedidos em conflito pelo mesmo braço | Vence a prioridade; o pedido inválido é recusado; o órfão devolve o braço |
| HM_048 | Cancelamento no meio da transição | O braço volta sem salto, e a troca de prioridade vale na hora |
| HM_049 | Troca de perfis correndo | Cada perfil assume a sua velocidade, sem salto de pose |
| HM_050 | Sequência longa combinada | Cada comando é atendido no tempo |

**A entrada dos testes HM_031 e HM_032 é sintética.** Não há controle físico: a deflexão é injetada nas mesmas ações de Enhanced Input que um controle usaria.

O personagem original não oferece parte do que esses testes pedem. HM_031, HM_032 e HM_045 a HM_049 terminam nele como `Unsupported`, que não é uma falha.

## Critérios

Nenhum limite da fase 1 mudou. As velocidades esperadas são as declaradas por cada configuração: 165, 375 e 585 cm/s no Realistic, 200, 500 e 700 cm/s no original e no Responsive.

A comparação usa uma medida a mais, o **deslizamento grave**: a soma, em centímetros, do que cada pé apoiado anda enquanto se move a mais de 30 cm/s. O p95 da fase 1 diz a velocidade em que o pé desliza; esta diz quanto ele se afastou do lugar, que é o que se vê.

## Executar

Pela ferramenta `execute_python` do MCP, com o editor no laboratório e fora do PIE:

```python
import sys, unreal
sys.path.append(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Tools/Unreal")
import run_baseline
run_baseline.start_phase2(3)
```

São 600 execuções, cerca de uma hora e meia. O andamento fica em `Saved/HumanMotion/Reports/Phase2/progress.json`. Para repetir só uma parte:

```python
run_baseline.start_phase2(3, tests=["HM_010", "HM_029"], configurations=["A_Original", "C_Realistic"])
```

O relatório comparativo:

```powershell
python -X utf8 Tools\HumanMotion\hm_report.py phase2
```

## Testes de unidade

`HumanMotion.Core` passou de 37 para 74 testes. Os novos cobrem as contas da locomoção, o seguidor da parada, a virada no espaço de velocidade, a escolha de bancos, o ajuste dos pés, a respiração, o árbitro do controle corporal e a troca reversível de propriedades.

## Resultados

600 execuções, 150 por configuração, sem nenhuma tentativa descartada e sem falha funcional. As três outras configurações foram medidas antes da espera do pé na troca de marcha ([04_MotionMatchingChanges.md](04_MotionMatchingChanges.md)), que só existe no Realistic; ele foi medido de novo, inteiro, depois dela.

| Situação das execuções | Original | Desligado | Realistic | Responsive |
|---|---:|---:|---:|---:|
| Aprovadas | 81 | 81 | 138 | 138 |
| Limitação conhecida | 24 | 24 | 3 | 9 |
| Atenção de qualidade | 24 | 24 | 9 | 3 |
| Não suportadas | 21 | 21 | 0 | 0 |

*Limitação conhecida* é um limite excedido em até 10% além do que o original já excedia no mesmo teste. **Esta classificação é a mais severa possível**: quando ela foi feita, só HM_001 a HM_030 tinham a referência do original. As referências de HM_033 a HM_044 e de HM_050 foram adotadas depois, em `Plugins/HumanMotionGASP/Config/Game.ini`, e valem para as próximas execuções. Nenhum limite mudou.

### Metas de deslizamento

Deslizamento grave, em cm, mediana de 3 execuções:

| Teste | Meta | Original | Realistic | Responsive |
|---|---|---:|---:|---:|
| HM_010, mudança de direção de 135 graus | redução de 40% | 65,9 | 3,2 (−95%) | 11,9 (−82%) |
| HM_029, movimento circular contínuo | redução de 40% | 67,8 | 9,3 (−86%) | 10,0 (−85%) |
| HM_023, descer escada | redução de 30% | 24,1 | 5,8 (−76%) | 23,5 (−3%) |

O Responsive não atinge a meta na descida de escada. Somados os testes HM_001 a HM_030, o deslizamento grave cai de 582 cm no original para 97 no Realistic (−83%) e 187 no Responsive (−68%).

### Deslizamento grave por teste

Em cm, mediana de 3 execuções. "—" = o original não suporta o teste. O personagem com tudo desligado repete o original em todos, com diferença máxima de 0,1 cm, exceto HM_037 (124,8 contra 120,7) e HM_050 (67,1 contra 71,8).

| Teste | Movimento | Original | Realistic | Responsive |
|---|---|---:|---:|---:|
| HM_002 | Andar em linha reta | 36,4 | 2,4 | 34,4 |
| HM_003 | Correr em linha reta | 19,9 | 2,4 | 0,7 |
| HM_004 | Sprint em linha reta | 16,8 | 0,0 | 0,7 |
| HM_005 | Andar e parar | 16,5 | 0,0 | 0,0 |
| HM_006 | Correr e parar | 8,8 | 3,5 | 1,5 |
| HM_007 | Sprint e parar | 16,2 | 0,5 | 0,7 |
| HM_008 | Mudança de direção de 45 graus | 34,2 | 1,7 | 0,7 |
| HM_009 | Mudança de direção de 90 graus | 14,4 | 13,1 | 6,1 |
| HM_010 | Mudança de direção de 135 graus | 65,9 | 3,2 | 11,9 |
| HM_011 | Reversão de 180 graus | 16,8 | 9,5 | 10,1 |
| HM_012 | Deslocamento lateral | 10,4 | 1,4 | 1,4 |
| HM_013 | Deslocamento para trás | 18,1 | 0,0 | 0,7 |
| HM_014 | Deslocamento diagonal | 26,2 | 6,1 | 0,9 |
| HM_015 | Agachar e levantar | 7,1 | 0,0 | 0,0 |
| HM_016 | Movimento agachado | 10,2 | 0,5 | 0,5 |
| HM_017 | Pulo parado | 3,7 | 0,0 | 0,0 |
| HM_018 | Pulo em movimento | 5,5 | 2,0 | 0,7 |
| HM_019 | Subir rampa de 15 graus | 13,3 | 0,0 | 0,5 |
| HM_020 | Descer rampa de 15 graus | 17,4 | 3,4 | 2,0 |
| HM_021 | Lateral na rampa | 9,3 | 1,1 | 1,3 |
| HM_022 | Subir escada | 5,0 | 1,1 | 3,3 |
| HM_023 | Descer escada | 24,1 | 5,8 | 23,5 |
| HM_024 | Correr contra a parede | 15,1 | 1,2 | 0,7 |
| HM_025 | Aproximação de obstáculo comum | 8,5 | 0,6 | 0,7 |
| HM_026 | Transposição de bloco preparado | 5,6 | 3,0 | 7,6 |
| HM_027 | Transição andar e correr | 20,5 | 3,0 | 24,6 |
| HM_028 | Transição correr e sprint | 6,0 | 2,9 | 2,0 |
| HM_029 | Movimento circular contínuo | 67,8 | 9,3 | 10,0 |
| HM_030 | Sequência combinada | 63,1 | 19,7 | 39,5 |
| HM_031 | Caminhada com intensidade analógica | — | 4,2 | 0,5 |
| HM_032 | Transição gradual de caminhada para corrida | — | 2,9 | 2,5 |
| HM_033 | Entradas curtas sucessivas | 112,4 | 0,0 | 5,6 |
| HM_034 | Cancelamento de frenagem | 52,6 | 5,0 | 1,3 |
| HM_035 | Sprint seguido de reversão | 79,4 | 1,2 | 0,0 |
| HM_036 | Curvas contínuas de raios diferentes | 37,7 | 2,4 | 4,8 |
| HM_037 | Movimento em oito | 120,7 | 15,8 | 56,6 |
| HM_038 | Mudanças de direção em sequência | 46,4 | 32,8 | 0,7 |
| HM_039 | Parada em superfície inclinada | 9,6 | 0,5 | 0,5 |
| HM_040 | Permanência em escada | 10,2 | 0,0 | 10,1 |
| HM_041 | Transição de piso plano para rampa | 15,4 | 0,0 | 0,5 |
| HM_042 | Transição de rampa para piso plano | 7,8 | 7,7 | 2,4 |
| HM_045 | Recuperação respiratória após sprint | — | 0,0 | 0,7 |
| HM_046 | Controle parcial do braço direito | — | 2,4 | 0,7 |
| HM_047 | Conflito entre solicitações corporais | — | 2,4 | 0,7 |
| HM_048 | Cancelamento de controle corporal | — | 2,4 | 0,7 |
| HM_049 | Troca de perfis em movimento | — | 2,1 | 2,1 |
| HM_050 | Sequência longa combinada | 71,8 | 22,6 | 22,2 |

Fora da tabela: testes com zero em todas.

### O que ainda passa do limite no Realistic

| Teste | Medida | Limite | Realistic | Original |
|---|---|---:|---:|---:|
| HM_026 | deslocamento por apoio, mediana (cm) | 3 | 3,09 | 2,25 |
| HM_042 | deslocamento por apoio, mediana (cm) | 3 | 3,03 | 2,46 |
| HM_038 | deslizamento p95 (cm/s) | 30 | 32,5 | 71,8 |
| HM_029 | deslizamento p95 (cm/s) | 30 | 35,4 | 124,4 |

Em HM_026 e HM_042 o original passa e o Realistic não: são regressões pequenas, no salto do bloco e na saída da rampa, no que o pé anda durante um apoio.

### Resposta

O atraso da entrada até a pose mudar é igual ao do original na maioria dos testes. O pior aumento do Realistic é de 0,033 s (de 0,067 para 0,100 s), nos testes que partem andando; a meta era 0,05 s. No Responsive não há aumento. Em HM_016 a medida do Realistic é inconclusiva: agachado, a pose dele não cruza o limiar usado.

### Paradas em qualquer fase da passada

A bateria sempre solta a entrada no mesmo instante. Para não depender da sorte, a parada foi repetida variando esse instante ao longo da passada:

| Marcha | Original: média e pior (cm) | Realistic: média e pior (cm) | Paradas do original | Paradas do Realistic |
|---|---:|---:|---:|---:|
| Caminhada | 6,1 e 10,6 | 0,1 e 0,4 | 10 | 16 |
| Corrida | 8,9 e 31,3 | 0,0 e 0,0 | 10 | 16 |
| Sprint | 10,5 e 17,0 | 0,2 e 0,9 | 10 | 12 |

No Responsive, 8 paradas por marcha: caminhada 3,0 e 17,8 (uma parada ruim em oito); corrida e sprint abaixo de 0,6 cm.

As trocas de marcha passaram pela mesma varredura: ver [04_MotionMatchingChanges.md](04_MotionMatchingChanges.md).

### Passada final

Depois da bateria, o código mudou em pontos pequenos: consultas ao piso dispensadas quando ninguém as usa e frenagem mais forte em quem vira e reduz a marcha ao mesmo tempo. Os 50 testes foram repetidos uma vez em cada perfil novo, com esse código:

| | Realistic | Responsive |
|---|---:|---:|
| Aprovados, limitação conhecida, ressalva | 45, 3, 2 | 46, 4, 0 |
| Deslizamento grave, soma dos 50 testes, bateria → final (cm) | 201,7 → 203,5 | 299,6 → 298,9 |
| Medidas mais de 10% fora da faixa da bateria | 10 de 720 | 9 de 721 |

As medidas que saíram da faixa são de HM_030, HM_035, HM_038 e HM_050, sequências que trocam de marcha e de direção. Umas melhoraram e outras pioraram: em HM_050, o pico de deslizamento do Realistic subiu de 58 para 95 cm/s, e o total grave, de 22,5 para 25,4 cm. As tabelas acima são da bateria. A classificação da passada final já usa as referências novas do original.

### Taxas de quadros

Também anteriores à passada final. Doze testes com teto de 30, 60, 90 e 120 quadros por segundo, uma execução de cada. **Com teto de 90 e de 120, o editor chegou a cerca de 88**: nada foi medido acima disso.

Deslizamento grave, em cm:

| Teste | Movimento | Original: 30 / 60 / 90 / 120 | Realistic: 30 / 60 / 90 / 120 |
|---|---|---:|---:|
| HM_002 | Andar em linha reta | 6,1 / 36,4 / 10,2 / 31,0 | 0,0 / 2,4 / 4,1 / 4,1 |
| HM_003 | Correr em linha reta | 22,9 / 19,9 / 14,9 / 27,1 | 0,0 / 2,4 / 6,0 / 6,1 |
| HM_004 | Sprint em linha reta | 13,3 / 16,8 / 11,7 / 21,4 | 0,0 / 0,0 / 2,5 / 2,2 |
| HM_005 | Andar e parar | 20,0 / 16,5 / 18,4 / 17,9 | 0,0 / 0,0 / 0,0 / 0,0 |
| HM_006 | Correr e parar | 6,3 / 8,8 / 13,9 / 12,0 | 0,0 / 3,5 / 4,1 / 3,9 |
| HM_007 | Sprint e parar | 8,9 / 16,2 / 27,7 / 26,7 | 0,0 / 0,5 / 1,1 / 1,4 |
| HM_010 | Mudança de direção de 135 graus | 60,1 / 65,9 / 86,1 / 81,6 | 1,2 / 3,2 / 8,8 / 7,6 |
| HM_011 | Reversão de 180 graus | 16,2 / 16,8 / 39,7 / 45,5 | 7,1 / 9,5 / 10,2 / 10,3 |
| HM_022 | Subir escada | 6,3 / 5,0 / 4,8 / 5,2 | 0,0 / 1,1 / 0,4 / 0,8 |
| HM_023 | Descer escada | 22,6 / 24,1 / 24,9 / 24,8 | 2,7 / 5,8 / 10,5 / 9,0 |
| HM_029 | Movimento circular contínuo | 54,1 / 67,8 / 97,7 / 91,7 | 9,2 / 9,3 / 11,0 / 12,9 |
| HM_033 | Entradas curtas sucessivas | 151,6 / 112,4 / 115,0 / 113,7 | 0,0 / 0,0 / 0,0 / 0,0 |

- Em linha reta, a velocidade estável é a mesma nas quatro taxas em todas as marchas.
- A distância de frenagem da corrida (HM_006) vai de 91,0 a 92,9 cm no Realistic e de 54,4 a 59,6 cm no original.
- Onde ela mais muda no Realistic, a animação de parada é a mesma, mas a busca entra nela em outro ponto. Em HM_029 a parada final vai de 48 a 93 cm, com entrada de 0,81 a 1,01 s. Em HM_007 vai de 151 a 189 cm, com entrada de 0,72 a 0,81 s.
- **HM_033 é reprovado no Realistic a 30, 90 e 120.** Depois de um toque, a parada leva de 0,21 a 0,25 s a 60, 90 e 120, e cerca de 0,28 s a 30. A pausa do teste dura 0,25 s, ou 0,23 s a 30, onde só cabem 7 quadros. A 60 a velocidade chega a zero a tempo; nas outras taxas ainda restam de 11 a 29 cm/s. O critério foi mantido, e o caso está nas limitações.

```python
run_baseline.start_phase2_rates()   # 98 execuções, cerca de 15 min
```

### Quando um teste é recusado

Além dos casos da fase 1, o executor termina como `Blocked` se o motor estiver ou entrar em passo de tempo fixo (gravação de vídeo) ou se o perfil ou as funcionalidades forem trocados por fora durante o teste. Nos dois casos a medida seria de outra coisa.
