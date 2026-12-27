# HumanMotion

Movimento humano realista na Unreal Engine 5.9, sobre o Game Animation Sample da Epic: perfis de locomoção, contato dos pés, mecânica corporal, alcance e toque com o corpo inteiro, controle por região do corpo, telemetria e laboratório de testes.

Este repositório contém **apenas código e conteúdo próprios**. O template original da Epic não está incluído e precisa ser instalado à parte.

## Objetivo

Antes de melhorar a locomoção é preciso medi-la. As fases 0 e 1 entregaram essa base:

- um componente C++ que mede o que o personagem realmente fez, depois do AnimGraph e do IK;
- uma métrica de foot sliding que separa rolamento e pivô naturais de deslizamento;
- um laboratório em escala real com nove zonas;
- testes automatizados que conduzem o personagem por Enhanced Input, hoje 119;
- comparação de desempenho e comportamento entre o personagem original e o derivado.

A fase 2 muda o movimento, sem substituir o Motion Matching e sem tocar em nenhum asset da Epic:

- três perfis trocáveis durante o jogo: *Original*, *Realistic* e *Responsive*;
- velocidades, aceleração, frenagem e viradas ajustadas às animações, para o pé não deslizar;
- pés que acompanham degraus e rampas, inclinação nas curvas, postura, respiração e repouso;
- um árbitro que entrega uma região do corpo, como o braço direito, a outro sistema enquanto o personagem anda.

Cada parte pode ser desligada separadamente. Resultados, limites e revisão visual em [Docs/HumanMotion/Phase2](Docs/HumanMotion/Phase2/PHASE_2_COMPLETION_REPORT.md).

A fase 2.1 corrige a parada que dependia da taxa de quadros e acrescenta um deslocamento que para num ponto exato. O arrasto dos pés nas viradas continua acima da meta. A fase 3 usa esse corpo para tocar o mundo:

- percebe pontos de interação, escolhe um e decide se o alcança, com que mão e com quanto do corpo;
- dá os passos que faltam, assenta os pés, leva a palma em curva, toca e recolhe;
- desvia o braço, a mão e a cabeça de obstáculos, recusa com um motivo o que não dá para alcançar e cancela em qualquer etapa.

Ela termina no toque: não pega objetos nem fecha os dedos. Resultados e limites em [Phase2_1](Docs/HumanMotion/Phase2_1/PHASE_2_1_COMPLETION_REPORT.md) e [Phase3](Docs/HumanMotion/Phase3/PHASE_3_COMPLETION_REPORT.md).

## Requisitos

| Item | Versão usada |
|---|---|
| Unreal Engine | 5.9.0 |
| Projeto base | Game Animation Sample para 5.9 (Epic Games, obtido pela Fab/Epic Games Launcher) |
| Compilador | Visual Studio 2022 com MSVC 14.44 e Windows SDK 10.0.22621 ou mais novo |
| Python | 3.9 ou mais novo, somente para os relatórios |
| Git | com Git LFS |

Plugins da engine usados: Pose Search, Blend Stack e Enhanced Input, todos já ativos no template.

## Instalação sobre o template original

1. Crie o projeto a partir do Game Animation Sample e feche o editor.
2. Copie para a raiz desse projeto as pastas `Plugins`, `Tools` e `Docs` deste repositório (com `git lfs pull` já executado).
3. Compile:

   ```powershell
   powershell -ExecutionPolicy Bypass -File Tools\Build-HumanMotion.ps1
   ```

4. Abra o projeto. Os dois plugins são ativados sozinhos; o arquivo `.uproject` não precisa ser alterado.
5. Abra o mapa `/HumanMotionGASP/Maps/L_HM_AnimationLab` e pressione Play. `H` mostra os comandos.

Detalhes e solução de problemas: [Docs/HumanMotion/01_BuildAndInstallation.md](Docs/HumanMotion/01_BuildAndInstallation.md).

## Organização

| Caminho | Conteúdo |
|---|---|
| `Plugins/HumanMotion` | Núcleo reutilizável. Não referencia conteúdo do template |
| `Plugins/HumanMotion/Source/HumanMotion` | Runtime: locomoção, mecânica e controle corporal, interação, telemetria, análise, exportação, HUD, operação do laboratório |
| `Plugins/HumanMotion/Source/HumanMotionAnimGraph` | Versão de editor do nó de pose |
| `Plugins/HumanMotion/Source/HumanMotionEditor` | Editor: menu e preparação dos índices de Pose Search |
| `Plugins/HumanMotion/Source/HumanMotionTests` | Testes de unidade, testes de movimento e benchmark |
| `Plugins/HumanMotionGASP` | Integração com o template: personagem, Animation Blueprints e GameMode derivados, perfis de locomoção, estilos de alcance e mapa |
| `Tools` | Compilação, abertura do editor, integridade, construção do laboratório e relatórios |
| `Docs/HumanMotion` | Documentação técnica |

## Laboratório

1 Locomoção · 2 Rotação e pivôs · 3 Rampas · 4 Escadas · 5 Obstáculos e transposição · 6 Percepção espacial · 7 Interação com objetos · 8 Física · 9 Revisão de animação

As teclas 1 a 9 levam a cada zona. Medidas e marcações em [Docs/HumanMotion/03_AnimationLab.md](Docs/HumanMotion/03_AnimationLab.md).

## Testes

No editor, menu **HumanMotion**, ou pelo console:

```
Automation RunTests HumanMotion.Core
Automation RunTests HumanMotion.Gameplay
```

Resultados em `Saved/HumanMotion`. Relatórios HTML e Markdown:

```powershell
python Tools\HumanMotion\hm_report.py --help
```

## Limitações

- Validado somente em Windows 11, no editor, com um personagem baseado em Character Movement. A variante Mover do template não é coberta pelos testes.
- Os limites de qualidade são experimentais e ainda não foram calibrados contra captura de movimento.
- Não há pontuação de "realismo": as métricas são objetivas e a avaliação artística é separada.
- Lista completa em [Docs/HumanMotion/08_KnownIssues.md](Docs/HumanMotion/08_KnownIssues.md).

## Direitos

Copyright (c) 2026 BernardoHille. Todos os direitos reservados. Nenhuma licença de uso é concedida por este repositório.

Unreal Engine e Game Animation Sample pertencem à Epic Games e seguem os termos da própria Epic. Nenhum arquivo deles é redistribuído aqui.
