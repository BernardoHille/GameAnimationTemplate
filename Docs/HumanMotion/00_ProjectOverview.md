# HumanMotion: visão geral

## O que é

HumanMotion é um framework para desenvolver movimento humano na Unreal Engine 5.9 com base em medição. As referências de qualidade são jogos como The Last of Us Part II, The Division 2 e Red Dead Redemption 2, mas a implementação é original.

O projeto parte do Game Animation Sample da Epic, que já oferece uma locomoção por Motion Matching de bom nível. A auditoria técnica (pasta `Audit/`, local) recomendou continuar nesse template e construir o HumanMotion como plugins próprios, sem editar assets da Epic.

## O que as fases 0 e 1 entregam

| Entrega | Onde |
|---|---|
| Proteção do original: backup, manifesto SHA-256, política de publicação | [09_GitAndRecovery.md](09_GitAndRecovery.md) |
| Plugin C++ com módulos Runtime, Editor e Testes | [02_Architecture.md](02_Architecture.md) |
| Personagem e GameMode derivados, sem alterar os originais | [02_Architecture.md](02_Architecture.md) |
| Laboratório em escala real com nove zonas | [03_AnimationLab.md](03_AnimationLab.md) |
| Telemetria e métrica de foot sliding | [04_Telemetry.md](04_Telemetry.md) |
| 30 testes de movimento e testes de unidade | [05_AutomatedTests.md](05_AutomatedTests.md) |
| Matriz do que o MCP do Unreal consegue escrever | [06_MCPWriteCapabilities.md](06_MCPWriteCapabilities.md) |
| Baseline do original e custo da telemetria | [07_PerformanceBaseline.md](07_PerformanceBaseline.md) |

## As fases seguintes

| Fase | O que acrescenta | Comece por |
|---|---|---|
| 2 | Perfis de locomoção, frenagem e viradas casadas com a animação, pés em degraus, controle por região do corpo | [00_ExecutiveSummary.md](Phase2/00_ExecutiveSummary.md) |
| 2.1 | Paradas e viradas revistas, deslocamento até um ponto exato, relógio sintético nos testes | [PHASE_2_1_COMPLETION_REPORT.md](Phase2_1/PHASE_2_1_COMPLETION_REPORT.md) |
| 3 | Percepção, alcance de corpo inteiro e toque em objetos | [PHASE_3_COMPLETION_REPORT.md](Phase3/PHASE_3_COMPLETION_REPORT.md) |

O relatório de cada fase diz o que foi medido e o que falta. Os documentos numerados desta pasta são das fases 0 e 1.

## Princípios

1. **Medir antes de mudar.** Nenhum defeito da locomoção original foi corrigido nas fases 0 e 1; eles estão documentados em [08_KnownIssues.md](08_KnownIssues.md).
2. **Somente leitura.** A telemetria observa. Desligá-la não altera o movimento.
3. **Dado ausente é declarado.** Célula vazia no CSV, `null` no JSON e traço no HUD, nunca zero.
4. **Sem nota de realismo.** As métricas são objetivas; a avaliação artística é humana e fica separada.
5. **Núcleo independente.** `Plugins/HumanMotion` não conhece o template. Tudo que depende dele está em `Plugins/HumanMotionGASP`.

## Fora do escopo das fases 0 e 1

Mudanças na locomoção, novos estilos de caminhada, manipulação de objetos, dedos procedurais, cobertura, armas, combate, inventário, física de equilíbrio, MetaHuman, câmera cinematográfica e migração de projeto. As mudanças na locomoção vieram na fase 2; o toque em objetos, sem pegá-los, na fase 3.
