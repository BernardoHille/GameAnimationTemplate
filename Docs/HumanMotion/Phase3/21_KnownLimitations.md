# Limitações conhecidas da fase 3

O que o alcance ainda não faz, faz por aproximação ou nunca teve conferido. As limitações da locomoção estão em [Phase2/12_KnownLimitations.md](../Phase2/12_KnownLimitations.md) e [Phase2_1/09_KnownLimitations.md](../Phase2_1/09_KnownLimitations.md); aqui só voltam as que aparecem durante uma interação.

Os documentos 01 a 18 trazem, no fim, os limites menores de cada parte. Esta página reúne os que mudam o que se vê ou o que se pode prometer.

| Tipo | O que quer dizer |
|---|---|
| **Sistema** | O código simplifica ou não trata o caso. Resolve-se com código |
| **Asset** | Falta uma animação no template. O código só disfarça. O que falta está em [22_AssetRequirements.md](22_AssetRequirements.md) |
| **Não testado** | Pode funcionar. Ninguém conferiu, então não se afirma nada |

Os arquivos citados ficam em `Plugins/HumanMotion/Source/HumanMotion`, em `Public` ou `Private`.

## Corpo e equilíbrio

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | Perto do limite, uma postura pode ser recusada sem necessidade, ou aceita com menos folga do que a prevista | O centro de massa previsto trata a cabeça e o braço livre como rígidos com o tórax. Na pose, o braço livre desfaz 75% da inclinação e a cabeça, 50% | `MakeModel` e `EstimateCenterOfMass`, em `HMReachSolver.cpp`; `HangingArmShare` e `TrunkGazeShare`, em `AnimNode_HMBodyMechanics.cpp` | Usar no avaliador as mesmas frações da pose |
| Sistema | O personagem não cambaleia, não dá um passo de recuperação e não cede a um empurrão | O equilíbrio é uma conta parada: a distância do centro de massa estimado à borda dos pés. Não há física, inércia nem força | `MakeSupport` e `MinBalanceMargin` (1,5 cm) | Uma camada de reação, com animações próprias. Está fora do escopo desta fase |
| Sistema | A mão apoiada numa mesa não deixa o corpo ir mais longe. Um objeto na mão também não muda a postura | Só os pés contam como apoio, e a mão pesa sempre o mesmo | `MakeSupport`; `HandMass`, em `HMReachSolver.cpp` | Pontos de apoio e carga como entradas do avaliador |
| Sistema | Alvos muito baixos ou muito altos são recusados, embora uma pessoa os alcançasse | Os pés não saem do lugar: não há joelho no chão, ponta dos pés nem passo parcial | `Solve`, em `HMReachSolver.cpp` | Posturas novas no avaliador, com as poses correspondentes |
| Sistema | Diante de uma mesa próxima ou de um alvo que circula, o tronco se inclina mais do que o de uma pessoa | Visto na revisão das gravações, nas cenas mesa15 e circulo_movel. A causa não foi apurada, e nenhum teste mede isso | [20_VisualReview.md](20_VisualReview.md) | Apurar a causa antes de mexer nos pesos do avaliador |
| Não testado | A diferença entre a margem prevista e a da pose | Nenhum teste mede o centro de massa da pose final | [08_WeightShiftAndBalance.md](08_WeightShiftAndBalance.md) | Não medido: os resultados não guardam a margem prevista nem o centro de massa da pose. Falta gravar os dois |
| Não testado | A recusa por `Unbalanced` | Nenhum teste a provoca | [08_WeightShiftAndBalance.md](08_WeightShiftAndBalance.md) | Um caso de unidade em que só o equilíbrio falhe |

### Até que altura ele alcança

Não há um número único. A altura possível muda com a distância, com a orientação pedida à palma e com o que está em volta.

- **O avaliador** recusa um alvo a 0 cm do piso como `TooLow` e um a 260 cm como `TooHigh`, os dois a 40 cm do corpo (`HumanMotion.Core.Reach.Classes`). Onde fica a fronteira entre esses extremos não foi medido.
- **Na estação B**, o alvo de 190 cm foi recusado nos dois perfis de locomoção, por motivos diferentes: os dados não separam a altura da falta de posição. No de 20 cm, o limite não é a altura. No *Realistic* a cabeça bateria em algo, e no *Responsive* ele foi tocado depois de um passo de 18 cm. O teste aceita as duas recusas.

| Medida | Valor |
|---|---|
| Resultado e motivo a 20 e 190 cm | A 20 cm: `BodyObstructed` no *Realistic* (3 de 3), tocado no *Responsive* (1 de 1). A 190 cm: `NoStance` no *Realistic*, `TooHigh` no *Responsive* |
| Menor e maior altura alcançável sem obstáculo | Não medido: os testes de unidade varrem alturas, mas não guardam onde o alcance acaba. A 35 cm do corpo, o avaliador alcança todo o trecho de 60 a 175 cm (`HumanMotion.Core.Reach.Continuity`). Na estação B, foram tocados os alvos de 40 a 170 cm no *Realistic* e de 20 a 170 cm no *Responsive* |

## Motivos de recusa

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | `TooHigh` ou `TooLow` num alvo que não parece alto nem baixo demais | Quando nenhum lugar resolve e o punho não é a causa, o motivo sai só da altura do alvo em relação ao ombro. O que falta pode ser equilíbrio ou espaço para o braço | Fim de `Solve`, em `HMReachSolver.cpp` | Guardar qual limite impediu a melhor tentativa |
| Sistema | `PathObstructed` não diz se foi a mão ou o corpo que não passou | O mesmo motivo serve à varredura da mão, do lugar atual, e ao caminho dos pés. Na procura de posição a mão vira `ArmObstructed`, mas fora dela não | `PlanPathFrom`, em `HMReachComponent.cpp`; `PlanApproach`, em `HMInteractionComponent.cpp` | Um motivo próprio para o caminho dos pés |
| Sistema | Um alvo recusado por equilíbrio sai como `TooFar` | Sem procurar reposicionamento, o avaliador não distingue os dois | `Solve`, com `bFindReposition` falso | O mesmo do primeiro item |
| Sistema | Um lugar apertado é recusado como obstruído, sem se saber que faltou orçamento de consultas | Com o orçamento esgotado, a resposta é "não está livre". Só o log avisa | `FHMSpatialQueries::IsExhausted`; `WarnIfExhausted`, em `HMInteractionComponent.cpp` | Um motivo próprio |

Enquanto isso não muda, o jogo não deve usar o motivo para dizer ao jogador o que fazer. `TooLow` não garante que agachar ajudaria.

## Escolher onde ficar

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | Com uma parede ou um móvel no meio, o pedido é recusado, embora houvesse um caminho em volta | A aproximação é uma linha reta. Uma coluna só é vencida quando outra posição tem reta livre até ela. Não há malha de navegação | `FHMSpatialQueries::IsPathClear`; `FHMPreciseMove`, em `HMPreciseMove.h` | Pedir o caminho à navegação do jogo e usar a reta só no último trecho |
| Sistema | Algo que entra na frente durante o caminho faz o personagem parar encostado, por 0,6 s em HM_099, antes de tentar de novo ou desistir | O caminho é conferido uma vez, no planejamento. Depois, só a falta de avanço é percebida | `StallTime`, em `HMPreciseMove.cpp` | Conferir o trecho que falta durante o movimento |
| Sistema | No modo `Assisted`, aumentar só `AssistedDistance` não faz a seleção oferecer alvos mais distantes | Ver abaixo | `GetReachRoom`, em `HMTargetSelection.cpp` | Comparar a distância com `AssistedDistance`, e não a classe |
| Sistema | Um alvo baixo pode ser dado como distante sem que se tente um lugar mais afastado | Ver abaixo | `MeasureEffort`, em `HMStancePlanner.cpp` | Distinguir equilíbrio de distância também sem reposicionamento |
| Sistema | Um alvo no fundo de uma mesa, na borda do alcance, é recusado num perfil de locomoção e tocado no outro | A mesa impede o passo. Em HM_087, com o alvo a 60 cm da borda e a cerca de 100 cm do corpo, o *Realistic* recusa com `NoStance` nas três execuções, e o *Responsive* toca. A 80 cm, os dois recusam. A conta de geometria do teste diz que o alvo está ao alcance nos dois casos, e o teste aceita as duas respostas. Por que o avaliador discorda dela não foi apurado | `Solve`, em `HMReachSolver.cpp`; `PlanApproach`, em `HMInteractionComponent.cpp` | Gravar qual limite impediu a postura |
| Sistema | Num espaço muito apertado, a recusa pode sair mesmo com um lugar livre | A procura para depois de `MaxValidated` (10) posições recusadas pelo mundo | `FHMApproachSettings`, em `HMReachProfile.h` | Subir o limite, com custo maior |

**`Assisted` e `StepDistance`.** O avaliador chama de `RequiresApproach` o que exige mais que `StepDistance`, e a seleção descarta essa classe no modo `Assisted`. `StepDistance` e `AssistedDistance` valem 60 cm nos dois perfis, então hoje os dois limites coincidem. Quem subir um precisa subir o outro. Um pedido direto, por `InteractWith`, não passa pela seleção e usa `AssistedDistance` sozinho.

**Alvo baixo dado como distante.** Para prever o esforço, o planejador experimenta distâncias, da mais próxima à mais afastada. Se a primeira falha porque o corpo está perto demais ou por causa do punho, ele segue adiante. Se falha por equilíbrio, a resposta que recebe é `TooFar`, e ele para ali. Uma distância maior, em que o corpo se equilibrasse, não é experimentada. Isto vem da leitura do código e não foi visto em jogo: na bateria final, nenhum alvo abaixo de 60 cm foi recusado como `TooFar`.

## Caminho da mão e obstáculos

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | Ao se inclinar, o peito, a barriga ou o ombro livre podem atravessar uma quina | Só a cabeça, o braço que alcança e a mão são conferidos. O tronco, a pelve, as pernas e o braço livre, não | `PlanPathFrom` e `IsHeadClear`, em `HMReachComponent.cpp` | Cápsulas para o tronco, varridas da pose atual à postura escolhida |
| Sistema | Uma barra de 1 ou 2 cm pode atravessar o antebraço no meio do gesto | A mão é varrida entre as amostras, mas o braço é conferido parado, em poses separadas por até 12 cm, com no máximo 4 por trecho | `CheckReach`, `MaxArmStep` e `MaxArmChecks`, em `HMSpatialQueries.cpp` | Varrer o antebraço, ou mais poses, com mais consultas |
| Sistema | A ponta dos dedos pode raspar no que está ao lado do caminho | Os dedos só fazem preferir um caminho a outro. Não impedem | `CheckReach` | Contar os dedos como obstáculo, o que recusaria alcances hoje aceitáveis |
| Sistema | Com o corpo rente a uma mesa, o cotovelo ainda se ergue antes de a mão avançar, e de novo na volta se só a que recua estiver livre | O caminho direto bate na borda. O seguinte sobe por inteiro antes, com o cotovelo alto | `KeepOffSurface`, em `HMReachMotion.cpp`; `PlanPathFrom` | Caminhos intermediários entre os dois, com mais consultas |
| Sistema | A mão que cruza para o outro lado pode entrar no tronco quando a superfície está rente ao corpo | O caminho dá a volta pela frente do tronco, mas para a 3 cm da superfície. Sem espaço entre os dois, a volta não cabe | `KeepOffBody` e `LimitPush`, em `HMReachMotion.cpp` | Recuar o corpo antes, ou usar a outra mão |
| Sistema | Com o tronco inclinado ou agachado, a mão pode passar por dentro do peito ou da coxa | Para afastar a mão, o tronco é uma elipse em pé no eixo do corpo. Não acompanha a inclinação e não tem pernas | `KeepOffBody` | Usar o tronco da postura escolhida e incluir as coxas |
| Sistema | O braço entra num objeto por poucos quadros, na ida ou na volta | Não apurada. No perfil de locomoção *Responsive*, o comprimento de osso dentro do objeto chegou a 5,3 cm em HM_117, ao tocar a frente da caixa, acima do limite de 2 cm: o teste saiu como `QualityConcern`. Os outros testes com esse critério ficaram em até 1,7 cm. No *Realistic*, o maior valor foi de 1,9 cm a 60 quadros por segundo. A 120, HM_087 chegou a 2,04 cm e HM_117, a 2,16, e os dois saíram com ressalva | `CheckPath` e `PlanReturn`, em `HMReachComponent.cpp` | Achar que conferência deixou passar, antes de mexer nos raios |
| Sistema | O cotovelo fica aberto para o lado perto de uma parede ou num alvo alto | É o desvio que cabe ali. Visto nas cenas perto_parede e alto130 | [20_VisualReview.md](20_VisualReview.md) | Mais desvios para escolher, com mais consultas |
| Sistema | Uma malha sem colisão simples é atravessada | As consultas não usam a colisão complexa | `FHMSpatialQueries` | Colisão simples no objeto |
| Sistema | Um obstáculo que surge diante do rosto com a mão a caminho é atravessado. O mesmo vale para o que surge depois de a volta começar | A cabeça é conferida uma vez, no planejamento. A volta, uma vez, quando começa | `CheckPath` e `PlanReturn`, em `HMReachComponent.cpp` | Repetir as conferências, com mais consultas |
| Sistema | O braço atravessa outro personagem | As cápsulas ignoram o canal Visibility, que é o do braço | `SightChannel`, em `HMSpatialAwarenessComponent.h` | Um canal próprio para corpos |

**Superfície rente ao corpo.** O semieixo da elipse à frente é 9,5% da altura do ombro: 12,5 cm com o ombro a 132 cm. Somados os 3 cm da superfície, a volta precisa de uns 16 cm. A curva não passa exatamente pelo ponto de passagem, então na prática precisa de mais; a estimativa do desenvolvimento é de uns 20 cm. Uma parede que detém o corpo não chega a tanto, porque a cápsula tem 30 cm de raio. O caso aparece com objetos que não bloqueiam o canal Pawn. A distância mínima não foi medida: nenhum teste a varia.

## Alvos que se movem

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | Num elevador ou veículo rápido, um botão parado em relação ao personagem conta como alvo em fuga, e a interação termina como `TargetMoved` | A velocidade comparada com `MaxTargetSpeed` (75 cm/s, por mais de 0,25 s) é a do mundo. A da plataforma que leva o personagem não é descontada | `CheckInterruptions`, em `HMInteractionComponent.cpp` | Descontar a velocidade da base do personagem |
| Sistema | A mão persegue um alvo em movimento em vez de ir ao encontro dele, e o gesto muda no meio do caminho | O destino é o lugar de agora. A velocidade do alvo serve para acompanhá-lo, e não para prever onde ele estará | `SetGoal` e `AdvanceReach`, em `HMReachComponent.cpp` | Prever o ponto de encontro ao começar |
| Sistema | Sobre uma plataforma móvel, os pés podem escorregar durante o alcance | A trava dos pés é desligada sobre uma base dinâmica, porque ela os prende ao mundo | `CanPlantFeet`, em `HMReachComponent.cpp` | Travar os pés no referencial da base |
| Não testado | Alcançar de cima de uma plataforma em movimento | Nenhuma estação ou teste cobre o caso. HM_103 move o alvo, e não o personagem | [16_InteractionLaboratory.md](16_InteractionLaboratory.md) | Não medido. Falta uma plataforma móvel no laboratório |

## Mão e contato

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | A mão encosta aberta. Um puxador é tocado, e não segurado; numa superfície curva, só parte da palma encosta | A mão é uma forma só, com um ponto de contato: a palma ou a ponta dos dedos. Nenhum osso de dedo é escrito pelo alcance | `FHMHandContactSetup`, em `HMReachComponent.h`; `EHMHandContact` | É o assunto da próxima fase: [23_NextPhaseRecommendation.md](23_NextPhaseRecommendation.md). A especificação deixa os dedos fora desta |
| Sistema | O personagem não usa as duas mãos, nem segura com uma e alcança com a outra | Há uma solução, um caminho e um pedido de braço por vez | `BeginReach` e `ArmHandle`, em `HMReachComponent.cpp` | Um estado por mão, com a postura do tronco combinada |
| Sistema | Um pedido com `PreferRight` ou `PreferLeft` pode ser tocado com a outra mão | A preferência é um desconto no custo, e não uma ordem. Em HM_112, no perfil de locomoção *Responsive*, o corpo partiu 11,6° mais virado, com o alvo a 18,5° para a esquerda, e `PreferRight` usou a esquerda. O teste exige a mão pedida e falhou | `SolveHands`, em `HMReachSolver.cpp` | Decidir se o teste ou o peso está errado. Quando a mão importa, use `OnlyRight` ou `OnlyLeft` |
| Sistema | Marcar um ponto como `Press` ou `Rest` não muda o gesto | `Kind` é um rótulo para quem recebe o contato. Nenhum código do sistema o lê | `FHMInteractionPoint::Kind`, em `HMInteractionTypes.h` | Associar o tipo a uma pose e a uma forma de contato |
| Sistema | A mão encosta no ponto declarado, mesmo que o objeto não esteja ali | O sistema confia no transform do ponto e não procura a superfície | `FHMInteractionPoint::Transform` | Conferir a superfície ao criar o ponto, no editor |
| Não testado | Superfícies inclinadas ou curvas | No laboratório, todas as normais são verticais ou horizontais | [16_InteractionLaboratory.md](16_InteractionLaboratory.md) | Não medido. Falta um alvo inclinado no laboratório |

## Agachado

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | Agachado, o personagem não se aproxima: o pedido que exige sair do lugar é recusado | `MoveTo` recusa quem está agachado e cancela se ele se agacha no caminho | `MoveTo`, em `HMLocomotionComponent.cpp` | Aceitar o deslocamento agachado, depois de medir a precisão da parada nessa postura |
| Não testado | O alcance no lugar, agachado | Nada o impede no código, e nenhum teste o faz. O tronco já dobrado da animação entra na conta como ponto de partida | `UHMInteractionComponent` e `UHMReachComponent` não consultam a postura | Não medido. Falta o teste. Até lá, o jogo deve recusar o pedido por conta própria |

## Controle corporal

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Sistema | Com o perfil de locomoção *Original*, o personagem ainda alcança, vira o rosto e se inclina | O perfil desliga os efeitos da locomoção. Os pedidos de região dependem de outro recurso, `BodyControl` | `BuildBodyInput` e `UpdateComponentSpaceInput`, em `HMLocomotionComponent.cpp` | É de propósito, e nenhum teste mede o alcance nesse perfil. Para comparar com o template sem nada, desligue também esse recurso, ou use o personagem original |
| Sistema | Um `Exclusive` fraco no braço livre deixa o alcance sem o tronco, embora ele fosse ceder | A conta é cautelosa: o que vale agora é descontado | `GetLimits`, em `HMReachComponent.cpp` | Refazer a disputa como se o alcance já tivesse o braço. Para segurar algo na mão livre, use `Override` |
| Sistema | Se outro sistema toma o tronco no meio, a mão pode parar antes do alvo, e o motivo não diz quem tomou | A postura é refeita com o que sobrou, mas o corpo não dá um passo para compensar | `AdvanceReach`, em `HMReachComponent.cpp` | Voltar a procurar posição |
| Não testado | A disputa com três sistemas | `HumanMotion.Core.BodyControl.RegionFree` cobre todas as combinações de dois e um só caso de três: quem espera pelo braço que o alcance segura | `HMLocomotionPhase21CoreTests.cpp` | O mesmo teste, com todas as combinações de três |

As regras completas estão em [14_BodyControlIntegration.md](14_BodyControlIntegration.md).

## Pés e animação

Aqui o código escolhe e corrige, mas o movimento vem dos clipes. Nenhum destes casos se resolve por completo sem animação nova.

| Tipo | O que se vê | Causa | Onde | O que resolveria |
|---|---|---|---|---|
| Asset | Em viradas, sobretudo de 120 a 150°, um pé ainda pode arrastar | O estilo Relaxed só tem viradas de 90 e 180°. As outras tocam uma delas cortada ou esticada | Bancos de virada, em `Tools/Unreal/build_locomotion.py` | Viradas de 45 e 135° |
| Asset | Ao sair correndo de um toque para trás, os pés deslizam, o esquerdo mais | O clipe `M_Relaxed_Run_Reface_Start_180_L_Rfoot`, do template, em oito das nove saídas de HM_105 no *Realistic*. Com ele tocando, o p95 vai a 34 cm/s no pé esquerdo e 24 no direito, com pico de 47 no esquerdo. No teste inteiro, 20,7 e 15,7 cm/s, dentro do limite de 30 | O mesmo conjunto. No *Responsive*, o clipe é outro, e uma das aproximações termina com um passo em falso: com o corpo quase parado, o pé esquerdo sobe 7 cm e recua 41. Ele ainda está no ar quando o jogador manda sair, e pousa 22 cm adiante | Um clipe corrigido |
| Asset | No fim de uma aproximação, o último passo é longo demais: um pé pousa à frente e volta rente ao chão até a pose de repouso | O corpo para com os pés em outro lugar, e não há animação de parada para distâncias curtas. Na cena aprox200, os dois pés ficam sem apoio na última passada | [Phase2_1/04_MicroLocomotion.md](../Phase2_1/04_MicroLocomotion.md) | Passos de 10 a 30 cm |
| Sistema | Quando algo barra a aproximação, o pé esquerdo escorrega por até 0,4 s em volta do instante em que o personagem desiste | Causa não apurada. Em HM_099, com quadros de duração variável, o p95 do pé esquerdo é de 71 cm/s, para um limite de 30: `QualityConcern`. A 30, 60 e 120 quadros por segundo o escorregão também existe, mas é curto e o p95 fica em até 18 cm/s | Visto em `frames.csv` de HM_099 | Apurar a causa antes de mudar a parada |
| Asset | Agachar-se para um alvo baixo parece mecânico: os joelhos dobram, e os pés não se rearrumam | O gesto inteiro é procedural. O template não tem clipe de alcance em pé | `HMReachSolver.cpp` | Poses de alcance por altura |
| Asset | O mesmo alvo, do mesmo lugar, dá sempre o mesmo gesto | Não há variação de tempo nem de curva, e não há clipe que a traga | `HMReachMotion.cpp` | Poses alternativas, ou variação controlada no código |
| Sistema | Andando ou virando ao lado de um móvel, a mão atravessa a borda, a estante ou o corrimão | O balanço dos braços vem da animação, e só o braço que alcança é conferido. O pé, sim, para diante do que encontra | `AnimNode_HMBodyMechanics.cpp` | Conferir as mãos contra o cenário também na caminhada |
| Asset | Ao descer andando ou correndo, o pé de apoio pode ficar alguns quadros acima do degrau. Ao parar no meio da escada, o pé que desceu volta ao degrau de cima, e o calcanhar encosta no espelho | A passada é a do piso plano | [Phase2_1/05_StairsAndGroundAdaptation.md](../Phase2_1/05_StairsAndGroundAdaptation.md) | Animação de escada, um degrau por passo |

O alcance espera os pés assentarem antes de mover a mão, então o arrasto aparece antes ou depois do toque, e não durante.

## O que ninguém conferiu

| Item | Situação |
|---|---|
| Jogo empacotado | Os testes e as medidas são do editor. A versão final empacotada foi aberta e usada à mão: tocou, recusou e cancelou |
| Interação em outros relógios | Medida no *Realistic* a 30, 60 e 120 quadros por segundo e com quadro variável, sempre com relógio sintético. Não há medida a 24, 45, 75, 90 e 144, com engasgos, em tempo real, nem do *Responsive* fora de 60 |
| Custo isolado do avaliador e do caminho da mão | Não medido: só há contador do tick de cada componente, da percepção e do plano inteiro. Da visão só há captura do Insights: 0,007 ms por consulta |
| Custo com muitos personagens | Medido só no editor, parado e com o caminho livre. Com 1 e com 5 personagens, não se distingue de zero. Com 10, a interação soma cerca de 0,8 ms por quadro (0,2 a 1,2), e com 20, cerca de 1 ms (0,7 a 1,4). Acima disso, não medido |
| Rede | Não há código de replicação na interação. Cada máquina veria só os pedidos feitos nela |
| Controle físico | Nenhum aparelho foi usado. As teclas da interação também não são exercitadas pelos testes |
| Outros esqueletos e tamanhos | O alcance mede o corpo, e os limites são proporcionais. Todos os testes usam o personagem do template |
| Dois personagens no mesmo objeto | A reserva tem teste de unidade. Não foi vista em cena |
| Alvo em outro nível de piso | O alcance é recalculado para o piso do destino. Todas as estações estão no mesmo piso |
| Braço dentro do cenário numa interrupção | HM_104 a HM_108 e HM_119 não têm esse critério. Em HM_119, uma placa de 4 cm nasce atravessada no antebraço, com até 5,4 cm do osso dentro dela no *Realistic* e 5,9 cm no *Responsive* |
| Aprovação visual | Um toque pode passar em todos os critérios e parecer estranho. Os testes não julgam isso. Agentes de IA viram as gravações, e 2 das 59 cenas seguem com defeito. A avaliação do proprietário ainda não foi feita. Ver [20_VisualReview.md](20_VisualReview.md) |

A lista do que cada teste deixa de fora está em [18_AutomatedTests.md](18_AutomatedTests.md).
