# Fase 4 — Mecanismos, escada e travessia

O que a fase acrescenta ao HumanMotion, sem depender de nenhum cenário. O laboratório continua a abrir sozinho, e os perfis aprovados não mudaram.

## Peças conduzidas pela mão

`UHMMechanismComponent` transforma um ator numa peça que gira ou corre: porta, tampa, gaveta. Ela só anda enquanto a mão está em contato, e leva junto o ponto de contato, a palma e a normal. Assim a interação deixou de terminar em `TargetMoved` quando era a própria mão que movia o alvo. A validação continua ligada: um movimento de outra origem ainda falha.

| Propriedade | Efeito |
|---|---|
| Eixo e curso | Dobradiça ou trilho, com os limites |
| Massa aparente e atrito | Quanto custa mover, e quanto a peça corre depois de solta |
| `Hold` | Trancada ou emperrada: a mão tenta e recolhe com `TargetLocked` |
| `ReleaseFraction` | Até onde a mão acompanha |
| Vizinhas | Peças separadas por milímetros não travam uma à outra |

O cálculo é determinístico e independe da taxa de quadros. Não há simulação física. Um vaivém abre para o lado oposto ao de quem empurra e cede ao corpo.

## Onde parar

- O planejador passa a exigir que, do lugar escolhido, a mão acompanhe a peça e ela não bata no corpo. Tenta da melhor maneira para a mais tolerante, **uma por quadro**.
- A mesma mão precisa alcançar a peça no começo, a 15 %, na metade e no fim do curso. Conferido só o fim, ela tocava com o pulso no limite e perdia a peça logo em seguida.
- Um lugar de onde o braço, na hora, não passou não é tentado de novo, nem na interação seguinte com o mesmo alvo.
- `FHMTargetScoring::bAimByScreen` escolhe só pelo centro da tela. Desligado por padrão. Ligue num jogo com a câmera sobre o ombro: de perto, a regra antiga impede escolher o que está centrado.

## Escada de mão

`UHMLadderComponent` descreve a escada; `UHMClimbComponent` a percorre, entrando por cima ou por baixo, com mãos e pés nos degraus reais. O jogador controla o ritmo, para, volta e desiste. O tronco conserva a animação de base (`FAnimNode_HMBodyMechanics`, coluna aditiva).

## Travessia

`UHMTraversalComponent` mede altura, profundidade, vão e pouso do obstáculo, escolhe uma animação do template em `DA_HM_Traversal` e a ajusta com Motion Warping. Se não houver pouso, recusa.

## Diagnóstico

`HumanMotion.Interaction.LogBlockers 1` registra cada lugar tentado, a distância, o giro e o motivo da recusa.

## Assets

`Tools/Unreal/build_traversal.py` cria `DA_HM_Traversal` e acrescenta os componentes ao personagem. Rode depois de `build_interaction.py`.

## Testes

`HMTraversalCoreTests.cpp`, no grupo `HumanMotion.Core`: mecanismo, taxa de quadros, tranca, plano da escada e obstáculos.

Resultados de 29/12/2026, com o commit `8ad4fbb`:

| Conjunto | Resultado |
|---|---|
| `HumanMotion.Core` | 176 de 176 |
| `HumanMotion.Gameplay`, HM_001 a HM_119 | 95 aprovados, 24 com ressalva de qualidade, nenhuma falha |

Perfil *Realistic*, uma repetição, com relógio sintético de 60 quadros por segundo. As 24 ressalvas são de arrasto e deslizamento dos pés, sobretudo nas viradas. Cada uma já aparecia nas fases 2 e 2.1; nenhuma é nova. Os 33 testes de interação passaram todos.

O perfil *Responsive* não foi repetido. A escada e a travessia não têm teste de movimento no laboratório: só os de `Core`.

## Limites

- A palma encosta; os dedos não fecham.
- A troca de apoio na escada tira mão e pé alguns centímetros do degrau por instantes.
- Nenhuma pessoa avaliou o movimento.
