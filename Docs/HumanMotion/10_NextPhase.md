# Próxima fase

> Escrito ao fim da fase 1. A fase 2 foi feita com outro escopo, a locomoção e o corpo, e incluiu o árbitro descrito abaixo. A recomendação atual está em [Phase2/14_NextPhaseRecommendation.md](Phase2/14_NextPhaseRecommendation.md).

As fases 0 e 1 entregaram a base: projeto protegido, plugin compilando, laboratório, medição e testes. Nenhum movimento foi alterado. A fase 2 é a primeira que muda o personagem.

## Recomendação: núcleo de controle do corpo

Criar a camada que decide **quem controla cada parte do corpo em cada instante**, antes de qualquer interação com objeto. Hoje a locomoção, a transposição, a mira e o IK agem sem um árbitro comum. Uma mão que alcança uma garrafa enquanto o personagem anda precisa de alguém que resolva o conflito.

| Peça | Papel |
|---|---|
| Intenção | O que o jogador ou a IA quer: mover, olhar, alcançar, transpor |
| Árbitro do corpo | Dá e retira o controle de braços, tronco, cabeça, pelve e pernas, com prioridade e transição |
| Perfil de esqueleto | Já existe. Ganha as cadeias de IK |
| Contatos | Já existe como medição. Passa a ser também uma entrada: pé ou mão presos a uma superfície |

### Critérios de aceite

1. Trocar o dono de um braço durante uma corrida sem salto visível, medido como velocidade e aceleração da mão.
2. Nenhum teste HM_001 a HM_030 piora em relação à baseline.
3. Custo adicional medido no mesmo benchmark.
4. Nenhuma referência a classes do template no núcleo.
5. Revisão artística feita por uma pessoa, registrada à parte das métricas.

## Depois

| Ordem | Fase | Depende de |
|---|---|---|
| 3 | Protótipo da garrafa: olhar, alcançar, pegar, erguer, devolver, sobre a mesa de 75 cm da zona 7 | Núcleo e **animações de mão** |
| 4 | Olhar e consciência espacial: paredes, portas, pessoas | Núcleo |
| 5 | Mais objetos, transposição em geometria comum, reações físicas | Fases 3 e 4 |

O roteiro completo e os riscos estão em `Audit/10_DEVELOPMENT_ROADMAP.md`.

## O que pode ser melhorado na locomoção

A baseline aponta situações em que a locomoção original perde qualidade. Os valores estão em [07_PerformanceBaseline.md](07_PerformanceBaseline.md) e a lista em [08_KnownIssues.md](08_KnownIssues.md). Elas **não foram corrigidas de propósito**: a referência precisava ser medida como é.

O pé desliza nas **transições**, e não nos ciclos: curvas de 135° e 180°, paradas depois de corrida e sprint, e passagem de andar para correr. Comece pela parada em `M_Neutral_Run_Stop_F_Rfoot`: ela aparece em vários testes, dura 5 ou 6 quadros e é fácil de reproduzir com o HM_003.

Trate cada uma como uma mudança isolada, com comparação antes e depois.

> **Os passos abaixo valem só para a baseline da fase 1.** `C_TelemetryOn` usa agora o perfil *Original*, com tudo desligado: o antes e o depois sairiam iguais. Para avaliar uma mudança nos perfis, use `run_baseline.start_phase2` e `hm_report.py phase2`: ver [Phase2/09_AutomatedTests.md](Phase2/09_AutomatedTests.md).

1. Meça com `run_baseline.py`.
2. Guarde o resultado: renomeie `Saved/HumanMotion/Reports/Baseline/C_TelemetryOn` para `C_Antes`. A próxima medição grava nos mesmos nomes de arquivo.
3. Mude uma coisa, em uma cópia própria do asset.
4. Meça de novo e compare com `python Tools\HumanMotion\hm_report.py compare Baseline/C_Antes Baseline/C_TelemetryOn`.
5. Só mantenha se a métrica e a revisão visual concordarem.

## Decisões que dependem do proprietário

| Decisão | Por que importa |
|---|---|
| Publicar o repositório | Nada foi enviado. A lista de arquivos está em [PHASE_0_1_COMPLETION_REPORT.md](PHASE_0_1_COMPLETION_REPORT.md) |
| Licença | Sem licença, ninguém mais pode usar o código. Isso é seguro como padrão |
| Origem das animações de mão | O template não tem alcance nem pega. É preciso capturar, animar ou comprar |
| CMC ou Mover | A recomendação é continuar no CMC. O Mover custa mais por personagem e ainda muda entre versões |

## Antes de começar

1. Leia `CLAUDE.md`.
2. Rode `Tools/Test-Integrity.ps1` e os testes `HumanMotion.Core`.
3. Crie uma branch a partir de `feature/humanmotion-realistic-locomotion`.
