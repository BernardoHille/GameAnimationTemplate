# Relatório de conclusão da fase 3

27/12/2026 · branch `feature/humanmotion-spatial-interaction` · ponto de retorno: tag `humanmotion-phase-2-complete`

O HumanMotion é um framework de movimento humano em Unreal Engine 5.9, feito em dois plugins sobre o Game Animation Sample da Epic, sem modificar nenhum asset dela. As fases anteriores entregaram o laboratório, a telemetria, os testes e uma locomoção com peso, em que os pés deslizam menos que no original. A fase 3 usa esse corpo para tocar o mundo. A [fase 2.1](../Phase2_1/PHASE_2_1_COMPLETION_REPORT.md), feita junto, tratou as pendências da locomoção, nem todas resolvidas, e tem relatório próprio.

## 1. Resumo

O personagem percebe pontos de interação em volta dele, decide se os alcança, dá os passos que faltam, leva a mão, toca e se recompõe. Quando não dá, recusa e diz por quê. A pose é calculada a cada quadro sobre a locomoção: não há animação dedicada ao alcance.

Nas medidas, *Realistic* e *Responsive* são os perfis de locomoção. O estilo de alcance é sempre o *Realistic*, menos em HM_113, em parte de HM_119 e na linha do custo. Sem outra indicação, os resultados são a 60 quadros por segundo.

| Pergunta | O que o sistema faz | Resultado medido |
|---|---|---|
| Consegue se aproximar de uma mesa e tocar um objeto? | Anda em linha reta até uma posição planejada, assenta os pés e toca | Sim. *Realistic*: na mesa, toca a 15, 30 e 45 cm e recusa a 60 e 80, por não achar de onde alcançar (`NoStance`); partindo de 1 a 3 m do alvo, tocou em 12 de 12. Erro de até 0,55 cm. *Responsive*: toca também a 60 cm, com erro de até 0,58. O braço entra na mesa até 1,9 e 0,3 cm, para um limite de 2. A 120 quadros por segundo, o *Realistic* chega a 2,04 |
| Escolhe a mão adequada? | Avalia as duas e usa a que se esforça menos, com leve preferência pela direita. O pedido ou o alvo podem fixar uma | Sim no *Realistic*: a mão do lado do alvo até 90°, e a direita depois de virar para um alvo às costas. Nas mãos pedidas de HM_112, 15 de 15. No *Responsive*, HM_112 falha: com preferência pela direita, usou a esquerda |
| Usa o corpo inteiro quando necessário? | Soma tronco, pelve e joelhos conforme o alvo fica longe, alto ou baixo | Sim. *Realistic*: de 40 a 90 cm de altura, corpo inteiro, com a pelve se deslocando até 40,4 cm, quase tudo para baixo; de 110 a 150, só o braço; a 170, braço e tronco. Recusa a 20 e a 190 cm. O *Responsive* toca também a 20 |
| Mantém os pés estáveis? | A mão só sai com os tornozelos parados, e a sola fica onde pousou | Sim. Até 0,11 cm no *Realistic* e 0,07 no *Responsive*. O limite é 1 cm |
| Respeita paredes e obstáculos? | Confere o caminho do corpo ao planejar, e a mão e o braço antes de sair e durante a ida. Tenta desvios, a outra mão e outra posição | Em parte. No *Realistic*, os quatro testes passam: recusa os painéis, contorna a coluna, toca na prateleira, no nicho, na barra e na parede, e desiste quando uma placa surge. No *Responsive*, o braço entra 5,3 cm numa caixa em HM_117, com limite de 2. A 120 quadros por segundo, o *Realistic* também passa do limite nesse teste: 2,16 cm |
| Recusa posições impossíveis? | Sim, com um motivo para cada causa | Sim. São 9 casos: 27 recusas corretas nas 3 execuções do *Realistic* e 9 na do *Responsive*. Nenhuma falsa recusa e nenhuma falsa aceitação |
| Consegue cancelar? | Em qualquer etapa, por tecla, andando, pulando ou caindo | Sim. Por tecla, termina no mesmo quadro. Andando, pulando ou em *sprint*, um quadro depois (0,017 s). Caindo, dois (0,033 s) |
| A movimentação continua responsiva? | A locomoção não espera o braço: a entrada vale no mesmo quadro. A exceção é um pedido travado | Sim. Em cada uma das 9 etapas, o corpo passa de 10 cm/s em até dois quadros, e de 100 cm/s em 0,15 s no *Realistic* e 0,13 no *Responsive* |
| Existem regressões na locomoção? | A fase 2.1 mudou paradas, viradas e a trava dos pés | Nenhuma falha funcional em HM_001 a HM_050, a 60 quadros por segundo, nos dois perfis. Mas os pés arrastam mais em alguns casos. No *Responsive*, nos toques curtos de HM_033: o maior apoio foi de 3,4 para 24,4 cm, ou 9,7 só com a sola no chão. No *Realistic*, em HM_053, HM_054, HM_058, nas inversões de 180° e ao alternar 180° a cada 0,2 s (HM_062). Fora de HM_001 a HM_050, o *Responsive* tem uma falha funcional, em HM_084, a rampa de 30°. Não há medida anterior dele, e o original também falha |
| Quanto custa? | Percepção de 3 a 20 vezes por segundo, planejamento só quando preciso | Com 1 personagem, a diferença no quadro não se distingue de zero: −0,04 ms (−0,32 a 0,26). Os contadores dos três componentes somam 0,05 ms. Com 20, são 1,07 ms a mais por quadro (0,63 a 1,32), somados todos |
| Está pronto para manipular objetos? | A base existe: ponto, reserva, contato medido na palma, eventos e controle por região. Faltam dedos, prender o objeto à mão e duas mãos | Não se aplica |

## 2. O que foi entregue

| Entrega | Onde ler |
|---|---|
| Alvos: um componente com vários pontos, que qualquer objeto pode receber | [02](02_InteractionTargets.md) |
| Percepção e seleção pela câmera e pelo corpo, com visão conferida e sem oscilação | [03](03_TargetSelection.md) |
| Avaliador de alcance de corpo inteiro, com limites de articulação e equilíbrio | [04](04_ReachabilitySolver.md), [08](08_WeightShiftAndBalance.md) |
| Escolha entre as duas mãos | [07](07_HandSelection.md) |
| Planejador de posição e aproximação sem teleporte | [05](05_ApproachAndStancePlanning.md) |
| Pose: pelve, tronco, olhar antecipado, mão em curva | [06](06_FullBodyReaching.md), [09](09_GazeAndAnticipation.md), [10](10_HandTrajectory.md) |
| Contato medido na palma, na pose final | [11](11_ContactAndAlignment.md) |
| Obstáculos: antes, durante e na volta | [12](12_ObstacleAwareness.md) |
| Estados, eventos, prioridades e cancelamento | [13](13_StateMachineAndCancellation.md) |
| Integração com o controle por região do corpo | [14](14_BodyControlIntegration.md) |
| Dois estilos, *Realistic* e *Responsive*, em Data Assets | [15](15_InteractionProfiles.md) |
| Dez estações no laboratório, A a J | [16](16_InteractionLaboratory.md) |
| Teclas, HUD e visuais de diagnóstico | [17](17_ControlsAndUsage.md) |
| 33 testes de movimento (HM_087 a HM_119), testes de unidade e relatório próprio | [18](18_AutomatedTests.md) |
| Benchmark de interação com 1 a 20 personagens | [19](19_Performance.md) |

## 3. Como funciona

```mermaid
flowchart TD
    P["<b>PERCEBER</b><br/>lista os pontos a até 350 cm,<br/>dá nota, confere a visão, escolhe um"]
    A["<b>AVALIAR</b><br/>o corpo chega? com que mão?<br/>com quanto esforço?"]
    AP["<b>APROXIMAR</b><br/>procura uma posição livre<br/>e anda até ela em linha reta"]
    PO["<b>POSICIONAR</b><br/>para, termina de virar,<br/>assenta os pés"]
    AL["<b>ALCANÇAR</b><br/>olhar e tronco saem antes,<br/>a mão vai em curva"]
    T["<b>TOCAR</b><br/>a palma mede o contato<br/>e fica no ponto"]
    R["<b>RECOLHER</b><br/>a mão volta ao lugar<br/>que a animação lhe dá"]
    RE["<b>RECUPERAR</b><br/>tronco, pelve e olhar<br/>terminam de voltar"]
    X["Recusa, com o motivo"]

    P -->|pedido: tecla F ou código| A
    A -->|fora de alcance ou lugar ruim| AP
    A -->|ao alcance, corpo em movimento| PO
    AP --> PO
    PO -->|avalia de novo, de onde parou| A
    A -->|ao alcance, assentado, caminho livre| AL
    A -->|sem solução| X
    AL --> T
    T -->|tempo cumprido ou soltar| R
    R --> RE
    RE --> P
    AL -.->|cancelar, andar, pular, obstáculo, alvo some| R
    T -.->|cancelar, andar, pular, obstáculo, alvo some| R
    AP -.->|cancelar ou andar| P
```

| Quem | Papel |
|---|---|
| `HM Spatial Awareness` | Percebe e escolhe. Não toca em nada |
| `HM Interaction` | Conduz as etapas, decide quando desistir e emite os eventos |
| `HM Reach` | Mede o corpo e leva a mão. Não sabe o que é um objeto |
| `HM Body Control` | Decide quem controla cada região do corpo |
| `HM Locomotion` | Anda até o ponto pela mesma entrada do jogador |
| nó `HM Body Mechanics` | Aplica tronco, pelve, cabeça e braço na pose, depois da animação |
| `HM Interaction Target` | Fica no objeto: pontos, regras e reservas |

Quatro ideias sustentam o resto:

1. **A avaliação é refeita depois de andar.** O corpo nunca para exatamente onde o plano previu.
2. **A conta e a pose repartem o tronco do mesmo jeito.** O ombro previsto é o ombro que a pose terá.
3. **O contato é medido, e não suposto.** A palma é lida na pose final, depois de toda a animação.
4. **Contas separadas do mundo.** Alcance, trajetória, seleção e posicionamento são funções puras, testadas sem abrir o jogo. O que consulta o mundo tem orçamento.

A arquitetura, a ordem dentro do quadro e o uso em outro projeto estão em [01](01_SpatialAwarenessArchitecture.md).

## 4. O que mudou, por pasta

| Pasta | O que mudou |
|---|---|
| `Plugins/HumanMotion/Source/HumanMotion/…/Interaction` | **Nova.** Alvos, percepção, seleção, avaliador, planejador, trajetória, consultas e estados |
| `…/Animation` | O nó de pose ganhou pelve, giro repartido do tronco, olhar com limites, cotovelo sem inversão e sola presa durante o alcance |
| `…/BodyControl` | Pedidos de pelve, tronco e olhar, e consulta de região livre |
| `…/Locomotion` | `MoveTo` e `HMPreciseMove`, da fase 2.1, que a aproximação usa |
| `…/Lab` | `AHMTouchTarget`, as teclas da interação e o destaque do alvo |
| `…/Debug` | Seção de interação no HUD e `HMInteractionDebugComponent`, com as vistas da tecla **,** |
| `Plugins/HumanMotion/Source/HumanMotionTests` | HM_087 a HM_119, relógio sintético, medidas do toque, carga de interação do benchmark e testes de unidade |
| `Plugins/HumanMotion/Content` | Malhas e materiais das estações, gerados por script |
| `Plugins/HumanMotionGASP/Content` | `DA_HM_Reach_Realistic` e `DA_HM_Reach_Responsive`; três componentes em `BP_HM_Character`; Animation Blueprints e mapa regenerados |
| `Tools/Unreal` | `build_interaction.py` e `run_phase21.py`, novos. `build_lab.py`, `hm_lab_kit.py`, `build_locomotion.py` e `run_baseline.py`, ampliados |
| `Tools/HumanMotion` | `hm_reach.py`, novo, com testes. `hm_report.py`, ampliado |
| `Content/`, `Config/` e `.uproject` | **Nada.** `Test-Integrity.ps1` conferiu 3.909 arquivos em 27/12/2026: nenhum modificado, removido ou novo |

## 5. Como usar

1. Feche o editor, se estiver aberto, e compile: `Tools\Build-HumanMotion.ps1`.
2. Abra o laboratório: `Tools\Start-Editor.ps1`. Pressione **Play**.
3. Pressione **7** e ande até a estação A, a mesa.
4. Olhe para um alvo até o aro dele ficar laranja. Pressione **F**.

| Tecla | Ação |
|---|---|
| **F** | Tocar. Em contato, soltar |
| **X** | Cancelar |
| **Z** | Modo de aproximação: manual, assistido (padrão), automático |
| **.** | Mão: automática, esquerda, direita |
| **Q** | Estilo: *Realistic*, *Responsive* |
| **,** | Visuais da interação |
| **U** | HUD. No modo técnico, motivo, esforço, erro da palma e custo |

| Para ver | Estação | Zona |
|---|---|---:|
| O toque de referência | A, mesa | 7 |
| Joelhos, tronco e ombro | B, alturas | 7 |
| Virar e escolher a mão | C, alcance lateral | 7 |
| Um passo, e andar até o alvo | D, distâncias, trocando o modo com **Z** | 7 |
| Desvio, troca de mão e recusa | E, obstáculos | 6 |
| Escolha entre vizinhos | F, vários objetos | 7 |
| Alvo em movimento | G | 7 |
| Desistir em cada etapa | H, cancelamento | 7 |
| Aproximação longa e vão estreito | I, no automático | 6 |
| Objetos comuns | J, no automático | 7 |

Num jogo, ponha `HM Interaction Target` no objeto e chame `Interact` ou `InteractWith` no personagem. Exemplos em C++ e Blueprint: [17](17_ControlsAndUsage.md#por-código).

## 6. Como rodar

Testes, pelo Session Frontend: **Tools > Session Frontend > Automation**, filtros `HumanMotion.Core` e `HumanMotion.Gameplay`.

A bateria da fase, no Python do editor, com `L_HM_AnimationLab` aberto e fora do PIE:

```python
import sys, unreal
sys.path.append(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Tools/Unreal")
import run_phase21, run_baseline
run_phase21.start_reach(3, configurations=("C_Realistic", "D_Responsive"))
run_baseline.start_reach_benchmark()    # só depois que a bateria acima terminar
```

Os relatórios, fora do editor:

```powershell
python -X utf8 Tools\HumanMotion\hm_reach.py
```

```powershell
python -X utf8 Tools\HumanMotion\hm_report.py benchmark Saved\HumanMotion\Benchmarks\<arquivo>.csv
```

`start_reach` usa relógio sintético: todos os quadros têm a duração pedida, e a máquina não entra no resultado. O benchmark é em tempo real. Leia [19](19_Performance.md#cuidados-ao-ler-o-relatório) antes de interpretar o relatório dele.

Os assets saem de scripts, nesta ordem: `build_integration.py`, `build_lab.py`, `build_locomotion.py`, `build_interaction.py`. Um valor ajustado à mão se perde na próxima execução.

## 7. Problemas encontrados e o que foi feito

Defeitos achados nos ensaios. Os números deles estão em [00_Progress.md](00_Progress.md) e não valem como resultado final.

| Problema | Causa | Solução |
|---|---|---|
| Os pés andavam durante o alcance | O alcance começava com o corpo ainda assentando | Só começa com os dois tornozelos parados, e a sola fica onde pousou |
| O cotovelo invertia com o braço muito dobrado | A dobra era guardada como direção no espaço | Ela é um ângulo em volta da linha do ombro à mão |
| O personagem esperava para sempre antes de alcançar | O alinhamento exigia corpo e cápsula na mesma direção, e o template os mantém torcidos | Basta o corpo parar de girar |
| A mão saltava ao pular em contato | O cancelamento vinha um quadro depois do pulo | O pulo pedido é visto no mesmo quadro |
| A seleção preferia o alvo ao lado | A câmera fica sobre o ombro | Vale o maior dos desvios, visto da câmera ou do corpo |
| Um vão estreito era recusado sem procurar | Duas recusas, uma de cada lado, davam o meio por perdido | A reta até o alvo só responde pelo que se viu nela |
| Um alvo em fuga era perseguido com o tronco | Um contador era zerado a cada mudança do alvo | Contagem própria para a fuga |
| Um obstáculo que o plano não viu interrompia a mão | A conferência na ida cortava a curva em outros pontos | Os mesmos pontos sempre, com folga um pouco menor |
| A cabeça podia encostar no cenário | Ela não era conferida | Ela é conferida antes, e a posição é trocada |
| O pé subia na mesa ao lado | A busca do piso do template parte de 75 cm acima do pé | Parte de 50 cm nos dois perfis |
| O cotovelo se abria como uma asa mesmo com o caminho livre | A mão subia sempre por inteiro antes de avançar, como se toda borda estivesse rente ao corpo | O caminho direto é tentado primeiro. O que sobe antes ficou como primeiro desvio |
| Quem se abaixava levava a mão por baixo do caminho conferido | Na pose, a mão em repouso vai com o tronco | Passado o primeiro quarto do caminho, esse deslocamento é descontado |
| A mão trocava de lado no meio do giro | Perto de 180°, o lado mais curto muda de um quadro para o outro | O giro continua pelo lado em que já ia |
| A cabeça trocava de ombro num quadro | O alvo passava pelas costas, e o olhar ia pelo caminho mais curto | O olhar volta pela frente |
| O corpo andava até o outro lado de um alvo às costas | O custo tratava igual andar de frente, de lado e de costas, e nada impedia passar por cima de um alvo sem colisão | Cada passo custa conforme a direção, esse trajeto é recusado, e virar no lugar também é comparado |

## 8. Resultados

Bateria de HM_087 a HM_119: commit 07acacd, relógio sintético de 60 quadros por segundo. Cada teste rodou 3 vezes no perfil de locomoção *Realistic* e 1 no *Responsive*. As três execuções são quase iguais: 151 dos 180 pedidos repetiram todas as medidas, com diferença menor que 0,05.

### Situação dos testes

<!-- tabela 3.1 -->

| Conjunto | *Realistic* | *Responsive* |
|---|---|---|
| `HumanMotion.Core`, 168 testes | 168 aprovados | Não se aplica |
| HM_087 a HM_119, aprovados | 99 de 99 | 31 de 33 |
| … limitação conhecida | 0 | 0 |
| … ressalva de qualidade | 0 | 1: HM_117, com o braço 5,3 cm dentro de uma caixa |
| … falha funcional | 0 | 1: HM_112, que usou a esquerda com preferência pela direita |
| … não executados | 0 | 0 |
| Regressão da locomoção, HM_001 a HM_050 | 0 falhas funcionais: 46 aprovados, 2 com limitação conhecida e 2 com ressalva | 0 falhas funcionais: 45 aprovados e 5 com limitação conhecida |
| Relatórios em Python | 119 aprovados de 119: 80 de `hm_report`, 22 de `hm_pivots` e 17 de `hm_reach` | Não se aplica |

### Pedidos, por desfecho

O esperado sai de uma conta de geometria separada do sistema. Uma recusa correta conta como acerto, e uma falsa recusa, como falha.

<!-- tabela 3.2 -->

| Desfecho | *Realistic* | *Responsive* |
|---|---:|---:|
| Toque correto em alvo alcançável | 336 | 112 |
| Recusa correta | 27 | 9 |
| Falsa recusa | 0 | 0 |
| Falsa aceitação | 0 | 0 |
| Falha de execução | 0 | 0 |
| No limite: tocou / recusou | 24 / 24 | 10 / 6 |

### Metas do toque

Alvos parados. Pior valor entre os toques concluídos: 345 no *Realistic* e 117 no *Responsive*. Entre parênteses, o pior contando também os pedidos interrompidos, quando é maior.

<!-- tabela 3.3 -->

| Meta | Limite | *Realistic* | *Responsive* |
|---|---:|---:|---:|
| Erro de contato | 2 cm | 0,57 cm (1,20) | 0,70 cm (1,01) |
| Erro angular | 10° | 4,4° | 4,5° |
| Pés no lugar | 1 cm | 0,11 cm | 0,07 cm |
| Ossos sem alongar | 0,2 cm | 0,00 cm | 0,00 cm |
| Braço sem hiperextensão | 0,98 | 0,956 | 0,956 |
| Cotovelo sem inversão | 900 °/s | 302 °/s (637) | 295 °/s (715) |
| Mão gira sem estalo | 1.500 °/s | 1.084 °/s | 1.107 °/s (1.277) |
| Cabeça gira sem estalo | 600 °/s | 351 °/s (353) | 343 °/s (504) |
| Mão sem salto, num quadro | 3 cm | 1,0 cm (2,3) | 1,0 cm (2,1) |
| Braço dentro do cenário | 2 cm | 1,9 cm (5,4) | **5,3 cm**, acima do limite (5,9) |
| Aproximação sem teleporte | 300 cm/s | 242 cm/s | 266 cm/s |

Os limites do cotovelo, dos ossos, da mão, da cabeça, da extensão, do cenário e da aproximação são os dos testes. A especificação pede só a ausência do defeito. O salto da mão tem uma condição a mais, descrita em [18](18_AutomatedTests.md).

A medida do braço é o comprimento de osso dentro da geometria, e não a profundidade. Os 5,4 e 5,9 cm são de HM_119, em que uma placa de 4 cm surge onde o antebraço já está. Nenhum critério desse teste os cobre.

| Outros resultados | Valor |
|---|---|
| Alvo em movimento, HM_103 (limite de 3 cm) | *Realistic*: 0,45 cm a 5 cm/s, 0,48 a 15, 0,49 a 30, 0,49 a 60 e 0,59 em círculo. *Responsive*: 0,41, 0,43, 0,47, 0,47 e 0,52. No alvo que escapa, até soltar: 0,77 e 0,55 |
| Vinte toques seguidos, HM_111 | 60 de 60 no *Realistic* e 20 de 20 no *Responsive*. Nada sobrou: nem etapa, nem deslocamento, nem reserva, nem controle do corpo |
| Outras taxas de quadros | Só no *Realistic*, uma execução por teste, sem falha funcional. A 30 quadros por segundo, 33 de 33 aprovados. A 120, 31 de 33: em HM_087 e HM_117, 2,04 e 2,16 cm de osso do braço dentro do objeto, para um limite de 2. Com quadro variável, 32 de 33: em HM_099, o pé esquerdo escorrega, com p95 de 71 cm/s para um limite de 30. Não medido: 24, 45, 75, 90 e 144, com engasgos, em tempo real, e o *Responsive* fora de 60 |

### Desempenho

| Orçamento, personagem principal | Resultado |
|---|---|
| Até 0,30 ms a mais na *game thread* | Cumprido: −0,03 ms (−0,35 a 0,29), que não se distingue de zero. Os contadores somam 0,05, e na captura do Insights o trabalho sobe 0,09 |
| Até 0,50 ms a mais na animação | Cumprido, em uma captura do Insights por configuração, sem repetição: de 1,19 para 1,15 ms. Uma diferença dessas não prova ganho |
| Custo ocioso | −0,23 ms (−0,33 a 0,05), que não se distingue de zero. Os contadores somam 0,03. Com 20 personagens, 0,65 ms a mais por quadro (0,41 a 0,90) |
| Um planejamento de posição, pior caso | 4,21 ms no *Realistic* e 3,99 no *Responsive*, com relógio sintético e outros programas abertos. No benchmark, em tempo real, 0,73 ms em 1.726 planejamentos. As recusas não gravam o custo |

Os números são do editor, e não de um jogo empacotado. Método, tabelas e lacunas em [19](19_Performance.md).

### Revisão visual

Quatro ciclos. No segundo, com 70 cenas: 15 naturais, 31 aceitáveis e 24 com defeito. No quarto, com a versão candidata e revisores novos, 59 cenas: 20, 36 e 3. As correções que ele pediu mudaram doze cenas, vistas de novo por outros dois revisores. O total final das 59 é de 20 naturais, 37 aceitáveis e 2 com defeito: a mão que atravessa o corrimão no balanço da caminhada, e a última passada de uma aproximação de 200 cm, com os dois pés sem apoio. O que mais se repete nas aceitáveis é o pé que escorrega na chegada. Revisores de IA comparam quadros parados. **A avaliação humana é a do proprietário e conta à parte.** Detalhes em [20](20_VisualReview.md).

Vídeos: 22 numerados e a demonstração `HumanMotion_Phase2_1_And_3_Showcase.mp4`, de 87,6 s, em `Saved/HumanMotion/Videos/Fase3`. Todos têm 1920x1080 e 60 quadros por segundo. As folhas de quadros estão em `Saved/HumanMotion/Evidencias/Fase3`. Nada disso é versionado.

## 9. Checklist de conclusão

Classes: `PASS`, `PASS WITH LIMITATIONS`, `KNOWN ASSET LIMITATION`, `FAIL`, `BLOCKED` ou `NOT TESTED`. Um item só recebe classe com a evidência em mãos. Implementação parcial não é aprovação.

<!-- tabela 3.4 -->

| # | Requisito | O que existe | Classificação |
|---:|---|---|---|
| 1 | Estado inicial preservado | Tag `humanmotion-phase-2-complete` em `dc24c5b`, branch própria | PASS |
| 2 | Fase 2.1 implementada | Código, testes e [relatório](../Phase2_1/PHASE_2_1_COMPLETION_REPORT.md) | PASS WITH LIMITATIONS. Tudo foi implementado, mas o relatório traz FAIL em cinco itens: HM_033 com quadro de 100 ms no *Realistic*; pés na inversão de 180°; pés nas mudanças repetidas de HM_062; pés nos deslocamentos curtos; escadas e rampas no *Responsive* |
| 3 | HM_033 investigado e causa demonstrada | Causa isolada por ablação e correção, em [02 da fase 2.1](../Phase2_1/02_FrameRateIndependence.md) | PASS WITH LIMITATIONS. A resposta aos toques passa em 10 de 11 relógios no *Realistic* e em 11 no *Responsive*. FAIL no *Realistic* com quadro de 100 ms: reprovado nas 3 execuções, e em duas delas o limite do teste não explica tudo |
| 4 | Consistência temporal validada | Relógio sintético de 24 a 144, variável e com engasgos | PASS WITH LIMITATIONS. A resposta tem o mesmo FAIL da linha 3, com quadro de 100 ms. Em tempo real, 80 de 80 aprovados no *Realistic*, mas os tetos de 90, 120 e 144 pararam em 85 ou 86 quadros por segundo. Na descida da escada, o deslizamento do *Realistic* ainda depende da taxa: 1,2 cm a 30 quadros por segundo e 14,9 a 144 |
| 5 | Inversões refinadas | Bancos de virada por velocidade e passo curto do pé | FAIL nos pés, PASS na resposta e na direção, nos dois perfis. Em cada perfil, só 4 das 13 situações cumprem as metas de arrasto. Na inversão de 180°, os dois perfis ficam fora das três metas, e o *Realistic* piorou: a média foi de 2,6 para 3,9 cm. Em HM_062, o pior apoio é de 59 cm no *Realistic* e de 129 no *Responsive*. Pés do *Realistic* de 120 a 150°: KNOWN ASSET LIMITATION |
| 6 | Microdeslocamento funcional | `MoveTo`, de 5 a 150 cm | PASS WITH LIMITATIONS. Posição e orientação: PASS, com 0,5 cm e 0,0° de erro nos dois perfis. O pedido de 5 cm não move a cápsula, de propósito. Pés: FAIL. Com a sola no chão, o p95 em HM_063, HM_064 e HM_065 é de 10,5, 9,6 e 7,8 cm no *Realistic*, e de 11,1, 10,1 e 8,1 no *Responsive*, para um limite de 6 |
| 7 | Escadas revisadas | Busca do piso e testes de rampa e escada | PASS WITH LIMITATIONS no *Realistic*: 9 aprovados, e HM_078 e HM_084 com ressalva. FAIL no *Responsive*: HM_084 é falha funcional. Na rampa de 30°, a pelve desce a 309 cm/s, para um limite de 300; o original faz 302. Passada em escada: KNOWN ASSET LIMITATION |
| 8 | Baseline controlada | Configurações com velocidades iguais e ablações | PASS. Na versão final, em tempo real: 216 resultados em seis configurações e 156 nas ablações. Com tudo desligado, o personagem repete o original: nos 12 testes, nenhuma mediana de deslizamento difere em mais de 0,03 cm |
| 9 | Sistema de percepção espacial operacional | `UHMSpatialAwarenessComponent` | PASS. HM_100 e HM_102 aprovados nos dois perfis |
| 10 | Seleção de alvos funcional | Notas, histerese e prioridade | PASS. HM_100 e HM_101 aprovados nos dois perfis |
| 11 | Avaliação biomecânica de alcance | `HMReachSolver`, com limites de articulação | PASS. Testes de unidade aprovados, e HM_115 aprovado nos dois perfis |
| 12 | Suporte aos dois braços | As duas mãos, uma por vez | PASS WITH LIMITATIONS. HM_090 a HM_093 aprovados. HM_112 falha no *Responsive*: a preferência pela direita perdeu para o custo |
| 13 | Planejamento de aproximação | `HMStancePlanner`, com conferência no mundo | PASS. HM_095, HM_109 e HM_110 aprovados nos dois perfis |
| 14 | Reposicionamento controlado | Três modos, até três aproximações por pedido | PASS. HM_094 e HM_096 aprovados nos dois perfis |
| 15 | Alcance de corpo inteiro | Braço, tronco, pelve e joelhos | PASS WITH LIMITATIONS. HM_088 e HM_089 aprovados nos dois perfis, mas os alvos a 190 cm são recusados, e o de 20 cm só é tocado no *Responsive* |
| 16 | Distribuição de movimento corporal | Repartição do tronco igual na conta e na pose | PASS WITH LIMITATIONS. Giro pedido ao tronco de até 69,1° e pelve deslocada até 40,4 cm no *Realistic*; 75,8° e 45,8 cm no *Responsive*. Medido nos ossos, o peito girou até 35,2° e 42,9° sobre a pelve. Nas cenas finais, dois revisores ainda acharam o tronco inclinado demais em alvos próximos |
| 17 | Transferência de peso | A conta leva a pelve para o pé do lado do alvo, até 5 cm; margem de equilíbrio prevista | PASS WITH LIMITATIONS. A margem só foi conferida nos testes de unidade, e não na pose. O efeito lateral é pequeno: em 42 toques no lugar do *Realistic* com o alvo a 30° ou mais (14 casos, 3 execuções), a pelve foi para o lado dele em 24. Nos outros 18, todos à direita, foi até 0,9 cm para o lado oposto. Mediana de 0,9 cm |
| 18 | Antecipação da cabeça e tronco | `GazeLead` e `TrunkLead`, menores em alcances fáceis | NOT TESTED. Nada grava quando a cabeça começa a virar. O tronco foi medido pelos ossos, nos toques no lugar que lhe pedem 10° ou mais, descontado o movimento que o corpo já tinha: sai antes da mão em 168 de 168 no *Realistic* (mediana de 0,09 s) e em 40 de 49 no *Responsive*. A partida é contada a 10% do pico de velocidade |
| 19 | Trajetória natural da mão | Curva com pico de velocidade antes do meio e chegada pela normal | PASS WITH LIMITATIONS. Salto de até 2,3 cm num quadro. O pico de velocidade do punho, em relação à pelve, vem a 36% do tempo (mediana), contado desde que ele anda 1 cm até o contato. Vem antes do meio nos 219 toques no lugar do *Realistic* e em 74 de 77 do *Responsive*. Nas cenas finais, o caminho não atravessa objetos, mas o punho ainda dobra muito acima de alguns alvos |
| 20 | Contato medido na palma | Medido na pose final e conferido à parte pelo osso do punho | PASS. Nos toques concluídos, até 0,70 cm na palma e 0,22 pelo osso do punho |
| 21 | Recolhimento e recuperação | Volta do meio do caminho, sem pose fixa | PASS. HM_104 a HM_111 aprovados nos dois perfis, com o corpo livre em até 1,22 s. Na bateria inteira, em até 1,50 s no *Realistic* e 1,55 no *Responsive* |
| 22 | Detecção de obstáculos | Corpo, cabeça, mão e braço antes de sair; mão e braço durante a ida; só o braço em contato | PASS WITH LIMITATIONS. HM_097 a HM_099 aprovados nos dois perfis. No *Responsive*, o braço entra numa caixa além do limite de 2 cm em HM_117: 5,3 cm. A 120 quadros por segundo, o *Realistic* também passa dele, em HM_087 e HM_117: 2,04 e 2,16 cm. Tronco e pernas não são conferidos |
| 23 | Recusa de interações impossíveis | Motivo para cada recusa | PASS. 36 recusas corretas nos dois perfis, com motivo, e nenhuma falsa aceitação |
| 24 | Cancelamento funcional | Em todas as etapas, com devolução das regiões | PASS. HM_104 a HM_108 e HM_119 aprovados nos dois perfis, sem sobras |
| 25 | Integração com controle corporal | Só pelo árbitro, com prioridade 20 | PASS WITH LIMITATIONS. HM_108 e os testes de unidade aprovados. A disputa entre três sistemas só tem um caso |
| 26 | Laboratório ampliado | Dez estações, geradas por script | PASS. A bateria tocou alvos das dez estações, nos dois perfis |
| 27 | Debug visual | HUD e cinco vistas | PASS. Gravado na versão final (vídeo 20). No jogo empacotado, uma das vistas foi ligada por tecla em 26/12, num pacote anterior ao final |
| 28 | Testes automatizados | 168 de unidade e 119 de movimento no total | PASS WITH LIMITATIONS. De unidade, 168 de 168. De movimento, a 60 quadros por segundo: no *Realistic*, 95 aprovados, 2 com limitação conhecida, 22 com ressalva e nenhuma falha funcional; no *Responsive*, 94, 5, 18 e **2 falhas funcionais, HM_084 e HM_112**. Fora de 60, HM_033 falha no *Realistic* com quadro de 100 ms. Foram 1.127 execuções na versão final, 20 delas de aquecimento |
| 29 | Performance medida | Benchmark, contadores e capturas do Insights | PASS WITH LIMITATIONS. Medida com 1, 5, 10 e 20 personagens, em 24 blocos cada. Os orçamentos da *game thread* e da animação foram cumpridos com 1. Há uma só captura do Insights por configuração, tudo é do editor, e uma chamada isolada do avaliador não tem contador |
| 30 | Revisão visual iterativa | Método em [20](20_VisualReview.md) | PASS WITH LIMITATIONS. Quatro ciclos e a conferência independente do que mudou depois. Restam 2 cenas com defeito em 59. Ninguém além de revisores de IA e do autor viu o resultado |
| 31 | Compilação validada | `Tools\Build-HumanMotion.ps1` | PASS. Compilação completa da versão final em 27/12, com 27 etapas e sem erro. O único aviso é do plugin `Fab`, da Epic |
| 32 | Reinicialização validada quando possível | Procedimento das fases anteriores | PASS. Com o editor reaberto depois da compilação completa: 168 de 168 de unidade, e 13 testes de movimento com a mesma situação da bateria final. Contra a execução mais parecida da bateria, a maior diferença nas medidas foi de 0,08 °/s. A bateria inteira não foi repetida |
| 33 | Assets originais preservados | Nada alterado em `Content/`, `Config/` ou no `.uproject` | PASS. `Test-Integrity.ps1`: 3.909 arquivos, nenhum modificado, removido ou novo |
| 34 | Documentação atualizada | Documentos da fase 2.1 e da fase 3 | PASS. Nenhum documento das duas fases espera medição, e todos os links internos levam a um destino que existe |
| 35 | Commits locais organizados | Commits por funcionalidade ou correção, alguns com mais de uma, desde `c649c6c`, e a tag `humanmotion-phase-2-1` | PASS. `Test-PublishSafety.ps1` aprovou cada um. Nada foi enviado ao repositório remoto |
| 36 | Pacote de revisão gerado | `HumanMotion_Phase_2_1_And_3_Review.zip`, na raiz do projeto: relatório, documentos, vídeos, medições, evidências e código | PASS. Aberto depois de gerado: todos os arquivos lidos e todos os vídeos decodificados |
| 37 | Limitações documentadas honestamente | [21](21_KnownLimitations.md) e [09 da fase 2.1](../Phase2_1/09_KnownLimitations.md) | PASS. Conferido contra os resultados finais: cada falha funcional, e cada ressalva da interação, está em uma das duas listas. Ressalvas menores da locomoção só aparecem em [06 da fase 2.1](../Phase2_1/06_RegressionTests.md) |

Fora da lista da especificação:

| Item | Classificação |
|---|---|
| Jogo empacotado | PASS WITH LIMITATIONS. A versão final foi empacotada em Win64 Development, sem erro. O único aviso é o do plugin `Fab`, como na compilação. No laboratório, andou, recusou alvos com o motivo, aproximou-se, tocou, cancelou e mudou de perfil. Os testes automáticos e as medidas de custo são só do editor |
| Controle físico | NOT TESTED |
| Rede | NOT TESTED. A interação não tem código de replicação |
| Avaliação humana | NOT TESTED até que o proprietário veja os vídeos |

## 10. Limites

Os principais. A lista completa está em [21_KnownLimitations.md](21_KnownLimitations.md).

- **Termina no toque.** Não pega, não carrega, não empurra e não fecha os dedos.
- **Uma mão por vez.**
- **Não navega.** A aproximação é uma reta livre: até 60 cm no modo assistido e 320 cm no automático.
- **Não alcança andando.** O corpo para e assenta antes. Andar durante o toque cancela.
- **Agachado não se aproxima.** O alcance no lugar, agachado, não foi validado.
- **No *Responsive*, o braço ainda entra num objeto.** Foram 5,3 cm na frente de uma caixa, com limite de 2. A 120 quadros por segundo, o *Realistic* também passa do limite, por até 0,16 cm. No *Responsive*, a mão preferida pode não ser a usada.
- **Só vê colisão simples.** Uma malha sem ela é invisível, e a mão a atravessa.
- **Tronco, pelve e pernas não são conferidos contra obstáculos ao se inclinar.** Só a cabeça, a mão e o braço.
- **Um esqueleto só.** Todos os testes usam o personagem do template.
- **O perfil de locomoção *Original* fica fora dos testes.** Nele, HM_087 a HM_119 saem como `Unsupported`.
- **O equilíbrio é uma conta geométrica**, sem forças.

As animações que fariam diferença estão em [22_AssetRequirements.md](22_AssetRequirements.md).

## 11. Próximos passos

As medições finais deste relatório e do da fase 2.1 estão feitas. Antes de abrir a fase 4:

1. Ouvir o proprietário sobre os vídeos. É a avaliação que decide.
2. Decidir sobre o *Responsive*. HM_084, HM_112 e HM_117 estão registrados como limites, sem correção. Falta corrigi-los ou aceitá-los.
3. Medir o custo no jogo empacotado, e testar o alcance agachado e a disputa entre três sistemas.

A fase 4 é a manipulação: dedos, pegar e soltar, prender o objeto à mão, peso e duas mãos. O que recomendo, em que ordem e por quê está em [23_NextPhaseRecommendation.md](23_NextPhaseRecommendation.md).

## 12. Desligar e voltar

Sem um pedido em andamento, nada da interação move o corpo.

| Para | Faça |
|---|---|
| Não perceber alvos | `SetPerceptionEnabled(false)`, em `HM Spatial Awareness` |
| Nunca sair do lugar | Modo manual, tecla **Z** ou `SetMode` |
| Tirar a interação do personagem | Remover `HM Interaction`, `HM Reach` e `HM Spatial Awareness` |
| Andar como no template | Tecla **L** até *Original* |

Para voltar o repositório à fase 2, sem perder esta branch:

```powershell
git switch --detach humanmotion-phase-2-complete
```

Tudo está em commits locais na branch `feature/humanmotion-spatial-interaction`, cada um aprovado por `Test-PublishSafety.ps1`. Nada foi enviado ao repositório remoto.
