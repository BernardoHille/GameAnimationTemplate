# Perfis de alcance

Um perfil de alcance é um Data Asset, `UHMReachProfile`. Ele guarda o estilo de uma interação: quanto o corpo participa, em que ritmo a mão vai e volta, para onde a cabeça olha, como o alvo é escolhido e até onde o sistema pode levar o personagem. Ajustar um valor não exige compilar.

| Perfil | Asset | Para que serve |
|---|---|---|
| Realistic | `DA_HM_Reach_Realistic` | O corpo participa inteiro e a mão chega com cuidado. É o padrão do personagem e usa os valores padrão da classe |
| Responsive | `DA_HM_Reach_Responsive` | Mais rápido e contido: menos antecipação, menos tronco, e o controle volta antes |

Os dois obedecem às mesmas regras. Tolerância de contato, limites das articulações, pesos da seleção, distâncias de aproximação e folgas contra obstáculos são iguais. O Responsive muda o ritmo e a participação do corpo, e não o que conta como toque.

O perfil de alcance é independente do perfil de locomoção. Trocar um não troca o outro: é possível andar em *Responsive* e alcançar em *Realistic*.

## Quem lê o perfil

```mermaid
flowchart LR
	DA["UHMReachProfile<br/>(Data Asset)"] --> R["HM Reach<br/>corpo, mão, olhar"]
	R -->|"GetProfile, a cada quadro"| I["HM Interaction<br/>regras e tempos"]
	I -->|"SetProfile, a cada quadro"| S["HM Spatial Awareness<br/>raio, notas, consultas"]
	I -->|"velocidade, prazo, passo"| L["HM Locomotion<br/>MoveTo"]
```

O perfil mora em um lugar só, o componente **HM Reach**. A interação e a percepção o leem dali. Sem perfil atribuído, valem os padrões da classe, que são os do Realistic.

## Como trocar

| Onde | Como |
|---|---|
| No laboratório | Tecla **Q** percorre a lista `Profiles` do componente |
| Em Blueprint | `SetProfile` ou `SetProfileByName`, no componente **HM Reach**. O segundo procura em `Profiles` pelo `ProfileName` e devolve falso se não achar |
| Valor inicial | Propriedade `Profile` do componente, em `BP_HM_Character` |

Não há comando de console para o estilo de alcance. Os do projeto cobrem locomoção (`hm.Locomotion.Profile`, `hm.Locomotion.Feature`) e a demonstração do braço (`hm.BodyControl.Demo`).

A troca vale no quadro seguinte. Um alcance já em curso mantém o que fixou ao começar: caminho, duração, antecipação, tolerância de contato e prioridade no controle corporal. O recolhimento, a permanência e a perseguição do alvo já usam o perfil novo.

## Parâmetros

Os valores saem de `Tools/Unreal/build_interaction.py`, que cria os assets. O script parte dos padrões de `HMReachProfile.h`, aplica o que cada perfil muda e grava o resultado inteiro no asset. Nas tabelas, valores diferentes entre os dois perfis estão em negrito.

### Identificação

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `ProfileName` | Nome usado por `SetProfileByName`, pelo HUD e pelos testes | Realistic | Responsive |
| `Description` | Texto para quem abre o asset | Ver a tabela inicial | Ver a tabela inicial |
| `DominantHand` | Mão usada quando o alvo serve às duas igualmente | Right | Right |
| `DominantBias` | Quanto a mão dominante é preferida, na escala do esforço (0 a 1). Acima dessa diferença, vence a mão que se esforça menos | 0,06 | 0,06 |
| `BodyPriority` | Prioridade dos pedidos ao **HM Body Control**. Um sistema com prioridade maior toma o braço e encerra a interação | 20 | 20 |

`DominantHand`, `DominantBias` e `BodyPriority` também saem do script. Para um personagem canhoto, ponha `'dominant_hand': unreal.HMHand.LEFT` na entrada do perfil: mudado à mão no asset, o valor se perde na próxima execução.

`DominantBias` também mede as regras `Prefer…`: a mão preferida ganha duas vezes esse valor. É vantagem, e não ordem. Em HM_112, no perfil de locomoção *Responsive*, um pedido com `PreferRight` foi tocado com a esquerda, e o teste falhou. Ver [07](07_HandSelection.md).

### `Limits`: até onde o corpo vai

As distâncias do braço e da perna são frações do comprimento medido no esqueleto. O mesmo perfil serve a personagens de tamanhos diferentes.

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `ComfortableExtension` | Extensão do braço até a qual o tronco não precisa ajudar (fração do braço) | 0,80 | 0,80 |
| `MaxExtension` | Extensão máxima. O que falta até 1 mantém o cotovelo longe do braço reto, onde ele perde a direção (fração do braço) | 0,95 | 0,95 |
| `MinExtension` | Mais perto do ombro que isto, o cotovelo dobraria além da anatomia. O alvo é recusado como perto demais (fração do braço) | 0,34 | 0,34 |
| `MaxClavicle` | Elevação e avanço do ombro (graus) | 14 | 14 |
| `MaxWristFlexion` | Punho dobrado para o lado da palma (graus) | 65 | 65 |
| `MaxWristExtension` | Punho dobrado para o lado do dorso (graus) | 70 | 70 |
| `MaxWristDeviation` | Punho dobrado para os lados (graus) | 28 | 28 |
| `MaxCrossing` | Quanto a mão passa da linha média do corpo para o outro lado (fração do braço) | 0,45 | 0,45 |
| `MaxTwist` | Giro do tronco com os pés no lugar (graus) | 42 | 42 |
| `MaxForwardLean` | Inclinação para a frente (graus) | 62 | 62 |
| `MaxBackwardLean` | Inclinação para trás (graus) | 6 | 6 |
| `MaxSideLean` | Inclinação lateral (graus) | 14 | 14 |
| `MaxPelvisDrop` | Quanto a pelve desce dobrando os joelhos (fração da perna) | 0,56 | 0,56 |
| `MaxPelvisShift` | Deslocamento horizontal da pelve com os pés no lugar (cm) | 14 | 14 |
| `MinBalanceMargin` | Folga mínima entre o centro de massa e a borda da base de apoio. Abaixo dela, o alcance é recusado por equilíbrio (cm) | 1,5 | 1,5 |
| `TrunkInfluence` | Participação do tronco além do necessário (0 a 1) | 1,0 | **0,7** |
| `PelvisInfluence` | Participação da pelve além do necessário (0 a 1) | 1,0 | **0,7** |
| `ClavicleInfluence` | Participação do ombro além do necessário (0 a 1) | 1,0 | 1,0 |
| `WeightShift` | Quanto o peso vai para o pé do lado do alvo quando ele está longe do ombro. É multiplicado por `PelvisInfluence` (cm) | 5,0 | **3,0** |

As três influências mudam o estilo, e não o alcance máximo. Com `TrunkInfluence` em 0, o tronco só entra quando o braço chega a `MaxExtension`; em 1, já ajuda a partir de `ComfortableExtension`. Com `PelvisInfluence` em 0, usar a pelve custa mais caro na conta, mas continua possível quando não há outro jeito.

### `Timing`: ritmo

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `GazeLead` | Quanto o olhar sai antes da mão (s) | 0,20 | **0,08** |
| `TrunkLead` | Quanto o tronco sai antes da mão (s) | 0,10 | **0,05** |
| `ReachBase` | Parte fixa da duração do alcance (s) | 0,42 | **0,26** |
| `ReachPerMeter` | Acréscimo por metro de caminho da mão (s/m) | 0,45 | **0,32** |
| `ReachPerEffort` | Acréscimo com esforço máximo (s) | 0,40 | **0,22** |
| `MinReachTime` | Menor duração do alcance (s) | 0,45 | **0,30** |
| `MaxReachTime` | Maior duração do alcance (s) | 1,50 | **0,95** |
| `VelocityPeak` | Instante do pico de velocidade da mão, em fração da duração. Abaixo de 0,5, a chegada é mais longa que a saída | 0,40 | 0,40 |
| `HoldTime` | Permanência em contato quando nem o pedido nem o alvo definem outra (s) | 0,60 | **0,35** |
| `RetractScale` | Duração do recolhimento em fração da do alcance | 0,90 | **0,80** |
| `RecoveryTime` | Quanto o tronco demora a mais que a mão para voltar. O olhar volta um pouco antes do tronco. Não vale na volta urgente (s) | 0,25 | **0,15** |
| `PreContactDistance` | Distância da superfície, na normal, em que começa a chegada (cm) | 6 | 6 |
| `PathArc` | Curvatura do caminho em fração da distância. A partir de 60 cm (`LongestArcSpan`, em `HMReachMotion.cpp`) a curva para de crescer. A volta usa metade. Em zero ainda restam os desvios em torno do corpo e das bordas | 0,14 | **0,11** |
| `CancelTime` | Volta da mão em um cancelamento comum (s) | 0,45 | **0,28** |
| `UrgentCancelTime` | Volta em salto, queda, `Interrupt` ou sprint já em curso. É também o tempo de soltar um braço tomado por outro sistema (s) | 0,24 | **0,12** |

A duração do alcance sai desta conta, presa entre `MinReachTime` e `MaxReachTime`:

```text
duração = ReachBase + ReachPerMeter · metros + ReachPerEffort · esforço
```

Os metros são os do caminho da mão, e não os da linha reta. Para um caminho de 0,60 m com esforço 0,3, a conta dá 0,81 s no Realistic e 0,52 s no Responsive. É o tempo da mão; antes dele vem a antecipação do olhar, e antes dela a aproximação, se houver.

Quatro comportamentos não aparecem nos números:

- **A antecipação encolhe com o esforço.** Um toque ao lado do corpo não precisa de preparação. `GazeLead` e `TrunkLead` caem até 45% do valor quando o esforço é mínimo.
- **O cancelamento nunca é mais lento que o recolhimento.** Vale o menor entre `CancelTime` e a duração normal do recolhimento, com o piso de 0,15 s (`MinRetractTime`, constante em `HMReachComponent.cpp`). O tempo não depende de quanto a mão já andou. Se ela ainda não saiu, só o tronco e o olhar voltam.
- **A volta urgente tem limite de velocidade.** Se o braço está longe do corpo, a volta dura o que for preciso para a mão não passar da velocidade média de 260 cm/s (`UrgentHandSpeed`, no mesmo arquivo), medida pela curva da volta. Só com `UrgentCancelTime`, um braço estendido voltaria rápido demais.
- **A volta sem urgência confere o mundo.** Ela tenta, nesta ordem, o caminho direto, o que passa por cima da borda pela frente, o da ida e o que passa por cima dela com recuo, e fica com o primeiro livre. Um caminho em que só os dedos esticados raspam vale menos que um livre e mais que um obstruído. A volta urgente não confere nada: vai por cima da borda, com recuo.

### `Contact`: contato e alvos móveis

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `Tolerance` | Erro da palma até o qual o contato vale. Um ponto pode ter o próprio valor (cm) | 2,0 | 2,0 |
| `SurfaceMargin` | Folga entre a pele e a superfície, para a malha não atravessá-la (cm) | 0,3 | 0,3 |
| `LostContactTime` | Tempo fora da tolerância antes de o contato ser dado como perdido (s) | 0,25 | 0,25 |
| `MaxTargetSpeed` | Velocidade acima da qual o alvo deixa de ser acompanhado (cm/s) | 75 | 75 |
| `FollowFrequency` | Rapidez com que a mão corrige um alvo que saiu do lugar (rad/s) | 16 | **22** |

A mão acompanha a velocidade medida do alvo sem atraso. `FollowFrequency` cuida só do que a velocidade não explica: um tranco, uma mudança brusca de direção.

### `Gaze`: olhar

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `Weight` | Quanto a cabeça se volta para o alvo (0 a 1) | 0,85 | 0,85 |
| `MaxYaw` | Giro para os lados, em relação ao tórax (graus) | 62 | 62 |
| `MaxPitchUp` | Para cima (graus) | 38 | 38 |
| `MaxPitchDown` | Para baixo (graus) | 48 | 48 |
| `MaxSpeed` | Velocidade máxima da cabeça (graus/s) | 240 | **340** |
| `Frequency` | Rapidez da mola da cabeça (rad/s) | 9 | **13** |

O olhar move a cabeça e o pescoço. Os olhos não se movem.

### `Scoring`: escolha do alvo

Cada nota vai de 0 a 1. Os pesos dizem quanto cada uma conta e não precisam somar 1.

| Parâmetro | O que faz | Os dois perfis |
|---|---|---|
| `Radius` | Raio da percepção em volta do personagem (cm) | 350 |
| `MaxCameraAngle` | Desvio máximo entre a câmera e o alvo (graus) | 55 |
| `MaxBodyAngle` | Desvio máximo entre a frente do corpo e o alvo. Basta um dos dois ângulos caber (graus) | 110 |
| `Camera` | Peso de estar para onde a câmera aponta | 3,0 |
| `Body` | Peso de estar à frente do corpo | 1,0 |
| `Distance` | Peso de estar perto | 1,5 |
| `Reach` | Peso de exigir pouco esforço | 1,0 |
| `Priority` | Peso da prioridade declarada no ponto | 1,5 |
| `SwitchMargin` | Vantagem do alvo atual sobre os outros. Impede a troca constante entre vizinhos | 0,08 |
| `MinSelectionTime` | Tempo que o alvo atual precisa ficar superado, além de `SwitchMargin`, antes da troca. Encolhe com a vantagem do outro e some quando ela é clara (s) | 0,25 |
| `MaxQueries` | Consultas ao mundo por atualização. O que não couber fica para a seguinte | 4 |
| `IdleRate` | Atualizações por segundo sem alvo por perto (Hz) | 3 |
| `NearRate` | Atualizações por segundo com alvo por perto (Hz) | 12 |
| `ActiveRate` | Atualizações por segundo durante uma interação (Hz) | 20 |
| `VisibilityLifetime` | Validade de um resultado de visibilidade (s) | 0,35 |

### `Approach`: aproximação

| Parâmetro | O que faz | Os dois perfis |
|---|---|---|
| `AssistedDistance` | Maior deslocamento no modo assistido (cm) | 60 |
| `AssistedTurn` | Maior giro no modo assistido (graus) | 75 |
| `AutomaticDistance` | Maior deslocamento no modo automático (cm) | 320 |
| `PosturalDistance` | Abaixo disto o corpo absorve a diferença, sem dar um passo (cm) | 7 |
| `MinBodyTurn` | Parado, o corpo só dá passos para virar a partir disto; abaixo, quem gira é o tronco (graus) | 25 |
| `StepDistance` | Até aqui o deslocamento conta como um ou dois passos; além, como aproximação (cm) | 60 |
| `PreferredEffort` | Esforço que a posição escolhida procura: 0 = colado ao alvo, 1 = no limite | 0,22 |
| `BodyClearance` | Folga entre a cápsula e a geometria na posição escolhida (cm) | 4 |
| `MaxSpeed` | Velocidade máxima da aproximação (cm/s) | 165 |
| `CancelInput` | Entrada do jogador que cancela a interação, da aproximação ao fim do toque, se ela não for `Locked` (deflexão, 0 a 1) | 0,3 |
| `Timeout` | Prazo de cada deslocamento (s) | 6 |
| `MaxCandidates` | Posições avaliadas por planejamento | 48 |
| `MaxValidated` | Quantas delas são conferidas no mundo | 10 |

Um pedido feito andando tem 0,40 s (`InputGrace`, em `HMInteractionComponent.cpp`) para a entrada cair abaixo de `CancelInput`. Depois disso é recusado, com `PlayerMoved`.

A aproximação é uma reta livre. Não há navegação: com uma parede no meio, o sistema procura outra posição e, se não houver, recusa.

### `Clearance`: obstáculos

| Parâmetro | O que faz | Os dois perfis |
|---|---|---|
| `HandRadius` | Raio da mão na conferência (cm) | 5 |
| `ForearmRadius` | Raio do antebraço (cm) | 4 |
| `UpperArmRadius` | Raio do braço (cm) | 5 |
| `HeadRadius` | Raio da cabeça, para não batê-la ao se inclinar. Zero desliga essa conferência (cm) | 11 |
| `PathSamples` | Amostras do caminho da mão, contando as duas pontas | 7 |
| `MaxDetours` | Caminhos alternativos tentados, além do natural | 6 |
| `RecheckRate` | Conferências por segundo durante a ida da mão e em contato. Zero desliga (Hz) | 12 |

O código conhece seis desvios, tentados nesta ordem: por cima de uma borda rente ao corpo, mais alto, mais por fora, alto e por fora, recolhido junto ao corpo, por dentro. O primeiro só vale para superfícies viradas para cima; nas outras é igual ao natural, e é pulado. Com `MaxDetours` em 6, os dois perfis podem tentar todos. A procura para no primeiro em que a mão, o braço e os dedos esticados passam. Se em nenhum os dedos passam, vale o primeiro em que só eles raspam. Um valor menor corta os últimos e poupa consultas ao mundo num alcance difícil. Ao escolher onde parar, só os três primeiros são tentados, qualquer que seja o valor (`StanceDetours`, em `HMInteractionComponent.cpp`).

## Criar outro perfil

Pelo editor, para experimentar:

1. Duplique `DA_HM_Reach_Realistic` em `/HumanMotionGASP/Data` e mude `ProfileName`.
2. Ajuste os valores.
3. Acrescente o asset à lista `Profiles` do componente **HM Reach**, em `BP_HM_Character`. A tecla **Q** e `SetProfileByName` passam a encontrá-lo.

Isso basta para testar, mas não dura: `build_interaction.py` reescreve a lista `Profiles` do personagem. Para o perfil permanecer, leve-o ao script:

1. Acrescente uma entrada em `PROFILES`, só com o que difere dos padrões da classe. As seções aceitas são `limits`, `timing`, `contact`, `gaze`, `scoring`, `approach` e `clearance`, e as chaves são os nomes das propriedades em minúsculas com sublinhado. Fora das seções, no nível da entrada, valem `description`, que é obrigatória, `dominant_hand`, `dominant_bias` e `body_priority`:

```python
'Careful': {
    'description': 'Chega devagar e fica mais tempo.',
    'timing': {'reach_base': 0.60, 'max_reach_time': 2.0, 'hold_time': 1.0},
    'contact': {'tolerance': 1.5},
},
```

2. Acrescente o nome à tupla `('Realistic', 'Responsive')` da função `character`. Ela é fixa: sem isso, o asset é criado, mas o personagem não o recebe.

## Regenerar

Pela ferramenta `execute_python` do MCP, fora do PIE, com os plugins compilados e depois de `build_locomotion.py`. `CAMINHO` é o caminho completo do script:

```python
g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); g['build']()
```

O script cria ou atualiza os dois assets e garante os componentes **HM Spatial Awareness**, **HM Reach** e **HM Interaction** em `BP_HM_Character`. Rodar de novo devolve os assets a estes números: uma chave retirada do script volta ao padrão da classe, em vez de ficar com o valor antigo. Um valor ajustado à mão no asset se perde.

## O que o perfil não controla

| Tema | Onde está |
|---|---|
| Normal, dedos, tolerância, permanência e limites de cada alvo | No ponto de interação, `FHMInteractionPoint` |
| Modo, mão e prioridade de cada pedido | Em `FHMInteractionOptions`, no componente **HM Interaction** |
| Lugar da palma e da ponta dos dedos em relação ao osso | `LeftHand` e `RightHand`, no componente **HM Reach** |
| Velocidade ao andar por conta do jogador | No [perfil de locomoção](../Phase2/03_LocomotionProfiles.md) |
| Número de aproximações, replanejamentos e esperas internas | Constantes em `HMInteractionComponent.cpp` |

## Comparar os dois perfis

HM_113 toca o mesmo alvo a 45 e a 90 cm em cada estilo, com os mesmos limites para os dois. Que o Responsive chega antes, ele só confere a 45 cm. HM_119 troca de estilo com a mão a caminho e exige que o toque termine. Ver [testes automatizados](18_AutomatedTests.md).

As colunas são os estilos de alcance. Os números vêm do perfil de locomoção *Realistic*, em três execuções iguais. A 45 cm, o *Realistic* tocou com a direita e o *Responsive*, com a esquerda. O erro médio é a própria folga de `SurfaceMargin`. O custo é do benchmark `reach_*`: a diferença de `game_ms` para o sistema desligado, com intervalo de 95%. Os intervalos dos dois estilos se sobrepõem. Com um personagem, nenhum dos dois se distingue de zero.

| Medida | Realistic | Responsive |
|---|---|---|
| Do pedido ao contato, a 45 cm | 1,03 s | 0,58 s |
| Do pedido ao contato, a 90 cm | 2,43 s | 2,05 s |
| Erro médio de contato | 0,3 cm | 0,3 cm |
| Custo por personagem tocando em ciclo | 0,05 ms por quadro (0,04 a 0,07), com 20 personagens | 0,04 ms por quadro (0,03 a 0,06), com 20 personagens |
