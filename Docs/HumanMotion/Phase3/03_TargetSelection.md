# Seleção de alvo

A percepção responde a três perguntas: que pontos estão por perto, o que o corpo precisa fazer para tocar cada um e qual deles o jogador quer. Ela mora no `UHMSpatialAwarenessComponent` e não toca em nada: quem age é o `UHMInteractionComponent`.

A conta é separada do motor. `HumanMotion::Perception::FPerception` decide o que atualizar, `HumanMotion::Reach::ScoreCandidate` dá a nota e `HumanMotion::Reach::FTargetSelector` escolhe. As três rodam nos testes sem um mundo.

Os valores citados são os padrões de `FHMTargetScoring`, na seção `Scoring` do perfil de alcance. O `DA_HM_Reach_Realistic` e o `DA_HM_Reach_Responsive` usam os mesmos.

## Uma atualização

```mermaid
flowchart TD
    A[Pontos a até Radius do corpo] --> B[Medidas baratas de todos:<br/>distância, ângulos, regras do ponto]
    B --> C{Ainda pode ser<br/>escolhido?}
    C -- não --> R[Rejeitado, com o motivo]
    C -- sim --> D[Alcance: até 2 avaliações,<br/>dos que mudaram]
    D --> E[Limites do ponto:<br/>distância mínima, máxima e lado]
    E --> F{Ainda pode ser<br/>escolhido?}
    F -- não --> R
    F -- sim --> G[Visão: até MaxQueries consultas,<br/>dos vencidos ou desconhecidos]
    G --> H[Nota e escolha, com histerese]
```

A ordem existe para gastar pouco. Cada etapa só recebe quem a anterior não descartou, e o que não coube no orçamento conserva a última resposta e fica para a próxima atualização.

O raio, `Radius` (350 cm), é medido no plano, a partir do eixo do corpo. Na vertical entram os pontos a até uma altura do corpo acima ou abaixo do meio dele: bem mais do que se alcança, para o HUD poder explicar a recusa de um alvo alto demais. Fora disso o ponto nem é candidato, e não há motivo a mostrar.

Pontos do próprio personagem são ignorados: ele pode ser alvo dos outros, não de si mesmo.

## Ritmo e orçamento

| Situação | Propriedade | Atualizações por segundo |
|---|---|---|
| Nenhum ponto no raio | `IdleRate` | 3 |
| Algum ponto no raio | `NearRate` | 12 |
| Durante uma interação | `ActiveRate` | 20 |

- A taxa média é a pedida em qualquer taxa de quadros. Um quadro longo não acumula atualizações para depois.
- Personagens criados juntos começam em pontos diferentes do ciclo, para não atualizarem todos no mesmo quadro.
- Um alvo novo espera a vez. Um candidato destruído força uma atualização no próximo tick da percepção, para ninguém continuar a mostrá-lo.
- `RequestRefresh` pede uma atualização no próximo tick, com a visão conferida de novo.
- `SetPerceptionEnabled` com falso para tudo e solta o alvo escolhido.

Dentro de cada atualização há dois limites:

| Limite | Valor | O que faz com o excedente |
|---|---|---|
| `FPerception::MaxSolves` | 2 avaliações de alcance | Ficam para a próxima. Um ponto nunca avaliado usa, até lá, uma estimativa pela distância |
| `MaxQueries` | 4 consultas de visão | Ficam para a próxima. Vale a última resposta conhecida |

Na fila, quem nunca teve a vez passa na frente, do mais provável de ser escolhido ao menos. Depois, o mais antigo; o alvo já escolhido envelhece ao dobro da velocidade.

Uma avaliação de alcance só se repete quando algo mudou: uma articulação ou o alvo saiu mais de 0,25 cm do lugar, a orientação girou cerca de meio grau, uma das mãos ficou ocupada ou livre, ou mudaram a mão pedida ou o perfil. Parado diante de alvos parados, o personagem não refaz a conta. Um resultado de visão vale por `VisibilityLifetime` (0,35 s).

## As notas

Cada fator vira uma nota de 0 a 1. A nota final é a média ponderada, também de 0 a 1: os pesos não precisam somar nada em especial.

`proximidade(v, L)` é 1 quando `v` é zero e 0 quando `v` chega a `L`, em linha reta.

| Fator | Nota | Peso | Parte da nota |
|---|---|---|---|
| Câmera | proximidade(ângulo da câmera, `MaxCameraAngle`)⁴ | `Camera` = 3 | 37,5% |
| Corpo | Curva suave da proximidade(ângulo do corpo, `MaxBodyAngle`) | `Body` = 1 | 12,5% |
| Distância | proximidade(distância horizontal, `Radius`) | `Distance` = 1,5 | 18,75% |
| Alcance | Ver abaixo | `Reach` = 1 | 12,5% |
| Prioridade | `Priority` do ponto | `Priority` = 1,5 | 18,75% |

O que as duas curvas de ângulo dão com os padrões, de 55° para a câmera e 110° para o corpo:

| Desvio | 0° | 5° | 10° | 15° | 20° | 30° | 45° |
|---|---|---|---|---|---|---|---|
| Nota da câmera | 1 | 0,68 | 0,45 | 0,28 | 0,16 | 0,04 | 0 |
| Nota do corpo | 1 | 0,99 | 0,98 | 0,95 | 0,91 | 0,82 | 0,63 |

A da câmera cai depressa no centro da tela, onde o jogador separa um alvo do vizinho. A do corpo é plana no centro: a frente do corpo só importa quando está mesmo virada para outro lado.

A nota de alcance depende do que o corpo precisa fazer:

| Situação | Nota |
|---|---|
| Alcança do lugar | De 1, sem esforço, a 0,5, no limite do corpo |
| Alcança depois de virar ou andar | 0,5, reduzida pelo que falta andar e pelo que falta girar |
| Não alcança | 0 |

As notas parciais (`CameraScore`, `BodyScore`, `DistanceScore`, `ReachScore`, `PriorityScore`) ficam em `FHMInteractionCandidate`, também nos rejeitados. Quando uma das medidas não é um número, todas ficam em zero. A nota final de um rejeitado é sempre zero.

## Escolha pela câmera

O ângulo da câmera é o maior entre dois desvios:

1. O que há entre o centro da tela e o alvo, visto da câmera.
2. O que há, no plano, entre a direção da câmera e a direção do corpo ao alvo.

O segundo existe por causa da câmera sobre o ombro. O centro da tela passa ao lado do corpo, e só com o primeiro o escolhido seria o vizinho do alvo que está à frente. Ele não entra quando a câmera olha quase na vertical, para baixo ou para cima, onde não há lado, nem quando o eixo do corpo está a menos de 5 cm do ponto.

Basta um dos dois cones para o alvo ser aceito: até `MaxCameraAngle` (55°) da câmera, ou até `MaxBodyAngle` (110°) da frente do corpo. Olhar para trás com a câmera é uma intenção explícita, e o que está à frente do corpo não exige olhar.

Um personagem sem `PlayerController` usa a direção de `GetActorEyesViewPoint` e a posição dos próprios olhos. A seleção funciona do mesmo jeito.

A visão é outra coisa. A consulta que decide `Occluded` parte dos olhos do personagem, e não da câmera: o alvo que o jogador vê por cima de um muro, e o personagem não, é recusado. O eixo é o do corpo e a altura é a da cabeça, ou a do olhar do peão se for mais baixa.

## Três prioridades diferentes

| Propriedade | Tipo | Onde vale |
|---|---|---|
| `FHMInteractionPoint::Priority` | 0 a 1 | Na nota da seleção |
| `FHMInteractionOptions::Priority` | Inteiro | Entre pedidos: um maior substitui o que está em andamento. Um igual também, se o `Interrupt` do que está em andamento for `Anytime`, o padrão. A mesma regra vale para o pedido que espera o braço anterior voltar |
| `UHMReachProfile::BodyPriority` | Inteiro, 20 | Entre sistemas que disputam o corpo. Ver [controle corporal](../Phase2/08_BodyControlArchitecture.md) |

A prioridade do ponto pesa, não manda. Com os padrões, a distância entre 0 e 1 vale 0,19 na nota, o mesmo que uns 9° de desvio da câmera. Ela decide entre vizinhos que o jogador não separou com o olhar, e perde para um alvo que ele encara. Uma diferença de 0,4 vale 0,075: menos que `SwitchMargin`, então ela decide a primeira escolha, mas não troca um alvo já escolhido.

## Histerese

Sem folga, dois vizinhos com notas parecidas se alternariam a cada oscilação da câmera. São três defesas:

```mermaid
stateDiagram-v2
    [*] --> Nenhum
    Nenhum --> Escolhido: o melhor já visto e com folga nos limites
    Escolhido --> Escolhido: ninguém supera por mais que SwitchMargin
    Escolhido --> Superado: outro passa da margem
    Superado --> Escolhido: a vantagem some
    Superado --> OutroEscolhido: passou o tempo de espera
    Escolhido --> Nenhum: rejeitado, sem substituto
    Escolhido --> OutroEscolhido: rejeitado, com substituto
```

1. **Margem.** Um concorrente precisa passar a nota do atual em mais de `SwitchMargin` (0,08). Com os padrões, são uns 4° de câmera entre os dois.
2. **Tempo.** Passada a margem, ainda espera até `MinSelectionTime` (0,25 s). A espera encolhe com a vantagem e chega a zero quando ela é 0,16 maior que a margem, o que equivale a olhar para outro alvo a uns 13° deste. Conta o tempo em que o atual está superado, por quem for: dois concorrentes que se alternam na frente não seguram a troca.
3. **Folga de entrada.** Um alvo novo precisa estar com folga dentro dos limites: 10 cm no raio, 5° nos cones, 5 cm no que falta andar e 5° no que falta girar. Quando o personagem não pode sair do lugar, por causa do modo ou do ponto, o esforço também precisa ficar até 0,9. Quem está dentro por pouco (`bMarginal`) continua escolhido se já era, mas não entra.

Um alvo novo também precisa ter sido visto (`bVisibilityKnown`): antes da primeira consulta ele pode estar atrás de uma parede. Um atual rejeitado sai na mesma atualização, sem espera.

Empates têm ordem fixa: nota, distância, nome do ponto e posição. A ordem da lista não decide.

## Motivos de rejeição

São conferidos nesta ordem, do que o jogador não pode mudar para o que ele resolve andando. Vale o primeiro.

| Motivo | Causa | Texto no HUD |
|---|---|---|
| `InvalidData` | Uma medida ou a prioridade do ponto não é um número. Com o transform assim, o ponto nem chega a ser candidato | dados inválidos |
| `TargetDisabled` | Alvo ou ponto desligado | alvo desativado |
| `MissingRequirement` | O personagem não tem a etiqueta de `RequiredTag` | falta um requisito do alvo |
| `TargetReserved` | Outro personagem usa o ponto | alvo em uso por outro personagem |
| `TooFar` | Fora de `Radius` | longe demais |
| `Occluded` | Há geometria entre os olhos e o ponto, ou a superfície, a até 45° da vertical, dá as costas para eles | alvo encoberto |
| `OutOfView` | Fora do cone da câmera e do cone do corpo | fora do campo de visão |
| O do alcance | Ver a tabela seguinte | |

Se o alvo passa por tudo isso, resta o alcance. Um ponto que não se toca do lugar é aceito se o modo permite mover o personagem o bastante; senão, é rejeitado com o motivo da avaliação:

| Motivo | Causa |
|---|---|
| `HandNotAllowed` | O ponto e o pedido exigem mãos opostas |
| `HandBusy` | A mão permitida está em uso por outro sistema |
| `TooFar`, `TooClose` | Longe ou perto demais do corpo, ou fora de `MinDistance` e `MaxDistance` |
| `TooHigh`, `TooLow` | Nenhum lugar resolve: a altura não é alcançável |
| `BehindBody` | Precisa virar o corpo mais do que o modo deixa. No HUD: "fora do giro confortável do tronco" |
| `WrongSide` | Fora de `MaxAngle`, ou a superfície dá as costas para o ombro |
| `WristLimit` | O punho não chega à orientação pedida |
| `Unbalanced` | O centro de massa sairia da base de apoio |

O modo de aproximação decide quanto movimento é aceitável:

| Modo | Aceita na seleção |
|---|---|
| `Manual` | Só o que se alcança do lugar |
| `Assisted` | Também virar e dar um ou dois passos: até `Approach.AssistedDistance` (60 cm) e `Approach.AssistedTurn` (75°) |
| `Automatic` | Também uma aproximação de até `Approach.AutomaticDistance` (320 cm), com qualquer giro |

Um ponto com `bAllowApproach` falso se comporta como em `Manual`, seja qual for o modo.

Os demais valores de `EHMReachReason` (`PathObstructed`, `ArmObstructed`, `BodyObstructed`, `NoStance`, `TargetMoved` e outros) não aparecem na seleção. Eles vêm do pedido e da execução, e ficam em `FHMInteractionRecord::Reason`.

## Selecionado não quer dizer garantido

A seleção confere a linha de visão. Não confere se o braço passa, se o corpo cabe nem se há caminho: isso custa muito mais e só interessa a um alvo, o que foi pedido. Por isso um alvo destacado ainda pode ser recusado ao pressionar **F**, com um motivo de obstáculo. Ver [12_ObstacleAwareness.md](12_ObstacleAwareness.md).

O contrário também vale. `Interact` usa o alvo selecionado; `InteractWith` recebe o alvo de quem chama e não passa pela seleção. Raio, cones e visão não são conferidos nesse caso. Valem as regras do ponto, o alcance e a geometria no caminho.

Durante uma interação a escolha continua a ser feita, à taxa de `ActiveRate`. O pedido em andamento guarda o próprio alvo e não muda com ela.

## Custo por fator

| Fator | De onde sai | Quando é calculado | Limite |
|---|---|---|---|
| Câmera, corpo, distância, prioridade | Contas com ângulos e distâncias, sem consulta ao mundo | Toda atualização, para todo ponto no raio | Nenhum: cresce com o número de pontos |
| Alcance, ponto distante | Estimativa pela distância e pela altura | Toda atualização | Nenhum |
| Alcance, ponto próximo | Avaliação de corpo inteiro | Só quando algo mudou | `MaxSolves`, 2 por atualização |
| Visão | Uma linha contra a geometria | Só para quem ainda pode ser escolhido, com resposta vencida | `MaxQueries`, 4 por atualização |

O limite de avaliações é o menor porque o desenho supõe que cada uma, que cobre as mãos permitidas, custe mais que todas as consultas de visão da mesma atualização. Os tetos que a configuração impõe, por personagem, sem contar as atualizações pedidas por `RequestRefresh` ou por um candidato destruído:

| Situação | Avaliações por segundo | Consultas de visão por segundo |
|---|---|---|
| Alvo por perto | 24 | 48 |
| Durante uma interação | 40 | 80 |

São limites, não medições. O que foi medido:

| Medida | Valor |
|---|---|
| Atualização sem candidatos | 0,02 ms em média e 0,03 no máximo, em 53 atualizações de uma captura do Insights |
| Atualização com um alvo por perto, parado | 0,11 ms em média, percentil 95 de 0,16 e máximo de 0,49, em 298 atualizações do benchmark `reach_01` |
| Atualização na estação F, parado e em movimento | Não medido: os testes não gravam o custo da percepção |
| Uma consulta de visão | 0,007 ms em média e 0,012 no máximo, em 50 consultas de uma captura do Insights, com o personagem parado |
| Uma avaliação de alcance | Não medido em separado: não tem contador nem trecho próprio. O tempo dela está dentro do da atualização |
| Consultas de visão por segundo, com um alvo por perto | 2,4, no mesmo benchmark |
| Consultas por segundo na estação F | Não medido: os testes não gravam a contagem de consultas |

Em C++, `GetStats` devolve as consultas, as avaliações e o tempo da última atualização, a taxa medida no último segundo e os totais de atualizações e de consultas desde o início. No Unreal Insights, o trecho se chama `HumanMotion::Perception`.

## Como ver no laboratório

| Onde | O que mostra |
|---|---|
| Destaque no objeto | O alvo escolhido se acende em laranja |
| HUD, modo técnico (tecla **U**) | Alvo, classe, motivo e `N de M aceitos`. Da última atualização, consultas, avaliações e custo, e quantas atualizações houve por segundo |
| Vista essencial (tecla **,**) | Em cada ponto, nota, distância e classe. Nos rejeitados, o motivo no lugar da nota |
| Vista de aproximação (tecla **,**) | As linhas de visão da última atualização: verdes livres, vermelhas barradas |

Sem alvo escolhido, o HUD mostra o motivo do ponto mais próximo do centro da câmera, a até 25°. Os encobertos e os desativados não contam: o jogador não pergunta por eles.

A estação F tem cinco objetos na mesma mesa, com `Priority` de 0,5, 0,9, 0,5, 0,2 e 0,5. O quinto fica atrás de um anteparo e não pode ser escolhido. A troca pela câmera se vê melhor na estação C, com alvos em volta do personagem.

## Ajustar

| Para | Mude |
|---|---|
| Escolher só o que está no centro da tela | Suba `Camera`, desça `MaxCameraAngle` e `MaxBodyAngle` |
| Escolher sem olhar, pelo que está à frente | Suba `Body` e `Distance`, desça `Camera` |
| Trocar com menos esforço | Desça `SwitchMargin` e `MinSelectionTime` |
| Menos troca entre vizinhos colados | Suba `SwitchMargin` |
| Muitos personagens no nível | Desça `NearRate`, `ActiveRate` e `MaxQueries` |

Os perfis saem de `Tools/Unreal/build_interaction.py`. Um valor ajustado à mão no asset se perde na próxima execução: leve-o para o script.

## Testes

| Teste | O que cobre |
|---|---|
| `HM_100` | Cinco alvos, com prioridade, oclusão e o escolhido que some |
| `HM_101` | Troca pela câmera, sem oscilar |
| `HM_102` | Detecção, oclusão, destruição, percepção desligada, longe demais e de costas |
| `HM_108` | Troca de alvo e prioridade entre pedidos |
| `HM_119` | Entre outras mudanças, a percepção desligada com a mão a caminho: o toque termina do mesmo jeito |
| `HumanMotion.Core.TargetSelection` | Notas, motivos, histerese, ruído e ordem dos empates |
| `HumanMotion.Core.Perception` | Ritmo, orçamento, regras de mão, limites do ponto, câmera sobre o ombro e dados inválidos |

Trocas de alvo com o personagem parado diante da estação F, na etapa de observação de 3 s: nenhuma, nas três execuções de HM_100 no *Realistic* e na do *Responsive*. O escolhido foi `Touch_F_2`, o de maior prioridade, nos 180 quadros de cada uma.

## Limites

- **A visão é uma linha só.** Ela vai dos olhos ao ponto. Um alvo quase todo encoberto, com o ponto à vista, é aceito; um quase todo à vista, com o ponto encoberto, é recusado.
- **A resposta pode ter até 0,35 s.** Uma porta que se fecha na frente do alvo leva até `VisibilityLifetime`, mais uma atualização, para tirá-lo da escolha.
- **O segundo colocado não fica guardado.** A seleção entrega um alvo. Para percorrer os candidatos com uma tecla, use `GetCandidates` em C++ e chame `InteractWith`.
- **Não há lista de candidatos em Blueprint.** `GetSelected` e `OnSelectionChanged` são o que ele recebe.
- **O destaque é de quem usa.** O componente avisa qual é o alvo; acender o objeto é trabalho do jogo. No laboratório, quem faz isso é o `AHMLabDirector`.
