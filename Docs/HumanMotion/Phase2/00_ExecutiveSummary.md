# Fase 2: resumo executivo

O personagem do laboratório agora freia, vira e troca de marcha com os pés presos ao chão. Ele inclina o corpo nas curvas, apoia os pés em degraus e rampas, respira e pode ceder uma região do corpo a outro sistema. Nenhum asset da Epic foi modificado.

## Ver em dois minutos

1. Abra o editor no laboratório: `Tools\Start-Editor.ps1`.
2. Aperte **Play**. O personagem já começa com o perfil *Realistic*.
3. Aperte **L** para alternar entre *Original*, *Realistic* e *Responsive*.
4. Aperte **G** para ter o original correndo ao lado, com os mesmos comandos.
5. **I** escolhe uma funcionalidade e **Y** a liga ou desliga. **B** demonstra o braço direito. **H** mostra a ajuda.

## O que mudou

| Perfil | Para quê | Andar, correr, sprint (cm/s) |
|---|---|---|
| Original | Comparação. Não altera nada no template | 200, 500, 700 |
| **Realistic** (padrão) | Ritmo humano, com peso e inércia | 165, 375, 585 |
| Responsive | Velocidade do template, com menos deslizamento | 200, 500, 700 |

## Resultado medido

Deslizamento grave dos pés, em cm, mediana de 3 execuções:

| Teste | Meta | Original | Realistic | Responsive |
|---|---|---:|---:|---:|
| Virada de 135° (HM_010) | −40% | 65,9 | 3,2 (−95%) | 11,9 (−82%) |
| Círculo contínuo (HM_029) | −40% | 67,8 | 9,3 (−86%) | 10,0 (−85%) |
| Descida de escada (HM_023) | −30% | 24,1 | 5,8 (−76%) | 23,5 (−3%) |
| Soma de HM_001 a HM_030 | — | 582 | 97 (−83%) | 187 (−68%) |

| Outras metas | Limite | Realistic |
|---|---:|---:|
| Custo extra na *game thread*, por personagem principal | 0,30 ms | 0,13 ms |
| Custo extra na avaliação da animação | 0,75 ms | 0,37 ms |
| Atraso extra da resposta visual | 50 ms | 33 ms no pior teste |

Em avaliação às cegas, por revisores que são agentes de IA vendo quadros parados, o Realistic foi preferido em 9 de 11 cenas. Uma dividiu os votos.

## O que não ficou bom

- **Descer escada** é a cena em que os revisores ainda preferem o original. O pé desliza menos, mas o passo é o de piso plano. Falta animação.
- **O Responsive não atinge a meta na escada.**
- **Toques muito curtos** na direção podem não parar o Realistic entre um e outro.
- **No editor, muitos personagens Realistic pesam**: cerca de 0,2 ms de quadro por figurante. Há como desligar a parte cara por personagem.
- **Nada foi medido em executável empacotado**, nem com controle físico, nem em rede.

A lista completa está em [12_KnownLimitations.md](12_KnownLimitations.md).

## Onde continuar

| Pergunta | Documento |
|---|---|
| Como o original se movia, e por quê | [01_OriginalVisualAssessment.md](01_OriginalVisualAssessment.md) |
| Como o sistema é montado | [02_LocomotionArchitecture.md](02_LocomotionArchitecture.md) |
| Quais valores posso ajustar | [03_LocomotionProfiles.md](03_LocomotionProfiles.md) |
| O que foi testado | [09_AutomatedTests.md](09_AutomatedTests.md) |
| Quanto custa | [10_PerformanceComparison.md](10_PerformanceComparison.md) |
| O que vem depois | [14_NextPhaseRecommendation.md](14_NextPhaseRecommendation.md) |
| Relatório de conclusão | [PHASE_2_COMPLETION_REPORT.md](PHASE_2_COMPLETION_REPORT.md) |
