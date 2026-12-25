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

## Princípios

1. **Medir antes de mudar.** Nenhum defeito da locomoção original foi corrigido nesta fase; eles estão documentados em [08_KnownIssues.md](08_KnownIssues.md).
2. **Somente leitura.** A telemetria observa. Desligá-la não altera o movimento.
3. **Dado ausente é declarado.** Célula vazia no CSV, `null` no JSON e traço no HUD, nunca zero.
4. **Sem nota de realismo.** As métricas são objetivas; a avaliação artística é humana e fica separada.
5. **Núcleo independente.** `Plugins/HumanMotion` não conhece o template. Tudo que depende dele está em `Plugins/HumanMotionGASP`.

## Fora do escopo desta fase

Mudanças na locomoção, novos estilos de caminhada, manipulação de objetos, dedos procedurais, cobertura, armas, combate, inventário, física de equilíbrio, MetaHuman, câmera cinematográfica e migração de projeto.
