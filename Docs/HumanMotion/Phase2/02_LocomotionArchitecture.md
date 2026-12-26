# Arquitetura da locomoção

A base do template continua: CharacterMovement, Motion Matching, Pose Search, Choosers, Foot Placement, Leg IK, Offset Root Bone e Enhanced Input. O HumanMotion entra em quatro pontos, sem copiar nem editar nenhum asset da Epic.

```
Enhanced Input ──> personagem do template ──> CharacterMovement ──> Animation Blueprint ──> pós-processo
                          │                        ▲                       ▲                    ▲
                          ▼                        │ 1                     │ 2 e 3              │ 4
                    UHMLocomotionComponent ────────┴───────────────────────┴────────────────────┘
                          ▲                                                                     ▲
                    UHMCharacterLocomotionProfile                         UHMBodyControlComponent
```

| # | Ponto de entrada | O que muda |
|---|---|---|
| 1 | `UHMLocomotionComponent` roda depois do template escrever o CharacterMovement e antes de ele se mover | velocidade, aceleração, frenagem, atrito e marcha |
| 2 | `ABP_HM_Character`, filho do Animation Blueprint do template, sobrescreve quatro funções | bancos de animação, tempo de mistura, trajetória prevista e reinício da busca |
| 3 | O componente troca valores de propriedades do Animation Blueprint enquanto o perfil está ativo e os devolve depois | trava dos pés, mola da pelve e suspensão da busca durante uma manobra |
| 4 | `ABP_HM_PostProcess`, com o nó `HMBodyMechanics`, substitui o pós-processo da malha | inclinação, postura, respiração, cabeça, pés em degraus e controle corporal |

## Um quadro

1. O personagem do template calcula marcha e escreve `MaxWalkSpeed`, `MaxAcceleration`, frenagem e atrito.
2. `UHMBodyControlComponent` resolve os pedidos de controle das regiões do corpo.
3. `UHMLocomotionComponent` lê a entrada, mede a cinemática, examina o piso à frente e escreve o CharacterMovement conforme o perfil.
4. O CharacterMovement move a cápsula.
5. O Animation Blueprint escolhe a pose, e o Foot Placement trava os pés.
6. O nó `HMBodyMechanics` lê uma fotografia do componente, feita no passo 3, e ajusta a pose na thread de animação.

A ordem é garantida por pré-requisitos de tick. O template acrescenta os dele depois do `BeginPlay` dos componentes, então a sincronização é refeita quando muda.

## Módulos e responsabilidades

| Pasta | Responsabilidade |
|---|---|
| `HumanMotion/Locomotion` | perfil, componente, contas puras (`HumanMotion::Locomotion`), troca reversível de propriedades |
| `HumanMotion/Animation` | conjunto de movimento, funções de Motion Matching para o Animation Blueprint, nó de pose |
| `HumanMotion/BodyControl` | árbitro puro, tipos e componente |
| `HumanMotionAnimGraph` | versão de editor do nó de pose. Não vai para o jogo empacotado |
| `HumanMotionGASP` | perfis, conjunto de movimento, Animation Blueprints e personagem |

O núcleo não referencia nenhum asset ou classe do template. Bancos, animações, variáveis e nós vêm de assets do `HumanMotionGASP`. Ele traz como padrão, e o perfil de esqueleto pode trocar, os nomes de ossos e curvas do esqueleto UEFN. São fixas em código as etiquetas de banco `Stops`, `Pivots` e `TurnInPlace`.

## Decisões

**Um filho do Animation Blueprint, não uma cópia.** Uma cópia pararia de receber correções da Epic e publicaria conteúdo dela. O filho tem uma limitação: funções ligadas a pinos por *Property Access* são resolvidas na classe-pai, e sobrescrevê-las não tem efeito. Foi por isso que o tempo de mistura passou a ser ajustado na função chamada entre a busca e a mistura.

**Troca de estilo inteiro.** O perfil *Realistic* usa os bancos Relaxed da Epic em pé, com partida, ciclo, parada, giro, salto e aterrissagem, quando o corpo se orienta pelo movimento. Agachado e em *strafe*, valem os bancos do Chooser original.

**A cápsula imita a animação nas manobras.** O personagem não anda por *root motion*: a cápsula manda e a pose acompanha. O pé só fica parado no chão se as duas tiverem a mesma velocidade a cada instante, e não só no fim.

- *Parada.* `FStopFollower` lê quanto a animação escolhida ainda anda e faz a cápsula seguir a curva de velocidade dela. Casar só a distância deixava a cápsula até 23 cm atrás no meio da parada, o mesmo tanto que o pé arrastava. Fora dos limites do perfil, volta à desaceleração constante. A distância percorrida é medida em relação à base, para a parada funcionar também sobre uma plataforma em movimento.
- *Virada fechada.* `StepPivot` leva a velocidade em linha reta da atual para a pedida, com a frenagem e a retomada medidas nas animações de cada estilo. Na corrida Relaxed são 1300 e 750 cm/s².

Nos dois casos, qualquer entrada nova vale no mesmo quadro.

**Trajetória encurvada.** A previsão da engine supõe direção constante. Numa curva contínua ela sai pela tangente, e a busca escolhe passos laterais. A trajetória é encurvada com o giro medido.

**Contas puras separadas do componente.** Mola, histerese, frenagem e atrito são funções sem estado de mundo, testadas em `HumanMotion.Core` sem abrir o jogo.

**Pós-processo instalado uma vez.** Trocá-lo durante o jogo reiniciaria a pose. Ele é instalado no `BeginPlay` e controlado por pesos. Com o perfil *Original* o peso é zero e a pose passa intacta.

**Sem trava de pé própria.** O Foot Placement já trava os pés; o defeito era o limiar. Duas travas disputariam o mesmo pé.

## O que o perfil *Original* garante

Com ele ativo, o componente não escreve no CharacterMovement nem no Animation Blueprint, e o nó de pose não altera nenhum osso. A comparação medida entre a classe da Epic e a nossa com esse perfil está em `09_AutomatedTests.md`.
