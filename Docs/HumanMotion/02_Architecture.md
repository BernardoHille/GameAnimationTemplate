# Arquitetura

> Escrito na fase 1. O personagem ganhou depois locomoção, Animation Blueprint, controle corporal e o módulo `HumanMotionAnimGraph`: ver [Phase2/02_LocomotionArchitecture.md](Phase2/02_LocomotionArchitecture.md). O que está aqui sobre plugins, telemetria e laboratório continua valendo.

## Dois plugins

| Plugin | Conteúdo | Pode referenciar o template? |
|---|---|---|
| `Plugins/HumanMotion` | Código C++ e conteúdo genérico (malhas, materiais, HUD) | **Não** |
| `Plugins/HumanMotionGASP` | Integração: personagem, GameMode, perfis, mapa. Sem código | Sim, `/Game` |

A divisão existe para que o núcleo possa ir para outro projeto. Levar o HumanMotion para outro personagem exige um novo plugin de integração, não mudanças no núcleo.

O sentido inverso é proibido pelo próprio projeto: as regras de referência de assets do template rejeitam conteúdo de `/Game` que aponte para um plugin. Isso também garante que nenhum asset da Epic passe a depender do HumanMotion.

## Módulos

| Módulo | Tipo | Responsabilidade |
|---|---|---|
| `HumanMotion` | Runtime | Telemetria, análise, exportação, HUD, desenho técnico, operação do laboratório |
| `HumanMotionEditor` | Editor | Menu HumanMotion e preparação dos índices de Pose Search |
| `HumanMotionTests` | Editor | Testes de unidade, testes de movimento, benchmark |

`HumanMotionTests` é um módulo de editor porque os testes abrem o PIE e esperam os índices de Pose Search. Nada disso vai para um jogo empacotado.

## Fluxo de um quadro

```
Movimento → AnimGraph → IK → pose final
                               │ RegisterOnBoneTransformsFinalizedDelegate
                               │ (carimba o quadro em que a pose ficou pronta)
                               ▼
       FWorldDelegates::OnWorldPostActorTick
                               │
   UHMCharacterTelemetryComponent::Collect
     ├─ movimento (CharacterMovement ou, sem ele, GetVelocity do ator)
     ├─ ossos, curvas, FHMAnimationProbe (Motion Matching, montage)
     └─ FHMFootSlideAnalyzer, um por pé
                               │
                 FHMFrameSample ──► OnSample ──► HUD e desenho técnico
                               │
                     buffer em memória
                               │ EndSession
                               ▼
        AnalyzeMotion + resumo ──► FHMTelemetryExporter (thread de trabalho)
```

Dois pontos garantem que não se meça uma pose atrasada:

1. A leitura acontece depois de todos os atores, quando a avaliação paralela da animação já terminou.
2. Se a malha não avaliou a pose naquele quadro, o carimbo não bate. A amostra é marcada inválida e nenhuma derivada a atravessa.

## Classes principais

| Classe | Papel |
|---|---|
| `UHMCharacterTelemetryComponent` | Coleta, sessão e resumo. Pode ficar no personagem ou observar outro ator com `SetObservedActor` |
| `FHMFootSlideAnalyzer` | Métrica de deslizamento por pé. Sem dependência de mundo, testável isoladamente |
| `FHMAnimationProbe` | Lê nós de Motion Matching e Blend Stack do AnimGraph por reflexão |
| `UHMSkeletonProfile` | Nomes de ossos, pontos da sola e convenção das curvas de contato |
| `UHMInputProfile` | Ações de Enhanced Input que os testes acionam |
| `AHMLabDirector` | Teleporte, câmeras, tempo, HUD, gravação, ajuda |
| `AHMLabZone`, `AHMLabMarker` | Zonas e pontos de partida nomeados |
| `UHMTestRunnerSubsystem` | Conduz o personagem e executa testes e benchmarks |
| `UHMPoseSearchWarmup` | Pede os índices de Pose Search e informa a situação, sem bloquear. Chame uma vez por quadro até deixar de ser `Building`; nos testes, o executor faz isso |

## Como o personagem é observado sem ser alterado

`BP_HM_Character` é um Blueprint filho de `SandboxCharacter_CMC`. Ele herda malha, Motion Matching, databases, Choosers, Animation Blueprint, entrada, câmera e IK. As únicas adições são dois componentes: telemetria e desenho técnico, ambos desligados por padrão.

Para medir o personagem original, o executor cria um ator auxiliar com o componente e chama `SetObservedActor` com o personagem. O original não recebe nenhum componente.

## GameMode

`BP_HM_GameMode` é filho do GameMode do template e só vale no mapa do laboratório, pelas World Settings. O mapa inicial e o GameMode global do projeto não mudaram.

O GameMode do template escolhe o personagem em uma lista, pela variável de console `DDCvar.PawnClass`, que vale para o processo inteiro. A lista do `BP_HM_GameMode` só tem o `BP_HM_Character`; por isso o laboratório abre sempre com ele, mesmo que a variável tenha sido alterada em outro mapa.

## Dependências externas ao plugin

| Dependência | Onde é declarada |
|---|---|
| Nomes de ossos e curvas, Animation Blueprint aceito, variáveis de marcha e trajetória | `DA_HM_SkeletonProfile_UEFN_CMC` |
| Ações de entrada e velocidades de referência (valores copiados do personagem por `Tools/Unreal/build_integration.py`; rode-o de novo se elas mudarem) | `DA_HM_InputProfile_CMC` |
| Mapa, perfis, pastas de databases e medidas de referência do personagem original | `Plugins/HumanMotionGASP/Config/Game.ini` |

Não há caminho absoluto nem referência a `/Game` no C++.

## Preparado, não implementado

Locomoção, interação, transposição, percepção, física e câmera próprias não têm módulo ainda. Um módulo vazio não ajuda ninguém: cada um será criado quando tiver código. O ponto de extensão que todos vão usar já existe, que é `FHMFrameSample` mais o evento `OnSample`.

## Categorias de log

`LogHumanMotion`, `LogHumanMotionTelemetry`, `LogHumanMotionLab`, `LogHumanMotionTest`.
