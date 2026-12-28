# Testes automatizados da fase 3

Os testes desta fase cobrem duas coisas: as viradas, paradas e deslocamentos precisos de que a aproximação depende (HM_051 a HM_086) e a interação completa, do pedido à mão recolhida (HM_087 a HM_119). O executor, os estados e os vereditos são os da fase 1, em [Testes automatizados](../05_AutomatedTests.md); as configurações do personagem e os testes HM_031 a HM_050, em [Testes da fase 2](../Phase2/09_AutomatedTests.md).

| Grupo | Testes | O que exercita | Precisa de PIE |
|---|---|---|---|
| `HumanMotion.Core` | 168, dos quais 94 das fases 2.1 e 3 | Contas isoladas, sem personagem | Não |
| `HumanMotion.Gameplay`, HM_051 a HM_086 | 36 | Viradas, microdeslocamentos, escadas e rampas | Sim, abre sozinho |
| `HumanMotion.Gameplay`, HM_087 a HM_119 | 33 | Percepção, alcance, aproximação, contato e cancelamento | Sim, abre sozinho |

## Testes de unidade

Rodam sem mapa. Os de `SpatialAwareness` e `Lab` criam um mundo de teste próprio e o descartam.

| Grupo | Testes | O que conferem |
|---|---|---|
| `Core.Reach` | 14 | O avaliador: classes de alcance, esforço, equilíbrio, escolha da mão, simetria entre os lados, dados inválidos. `Forearm`: é o antebraço que vira a palma, até o fim de curso dele. `Held`: com o corpo balançando, os dedos ficam no lado já escolhido. `Consistency` varre o espaço em volta do corpo e recusa qualquer solução com defeito; `Continuity` confere que tronco, pelve e cotovelo não saltam entre alvos vizinhos; `Reposition`, que virar ou andar o que o avaliador diz resolve de fato |
| `Core.ReachMotion` | 13 | O caminho da mão: perfil de velocidade, duração, interrupção sem tranco, independência da taxa de quadros, chegada pela normal, borda da mesa, volta em torno do tronco e do ombro, desvios e recolhimento. `RetractInFront`: quem solta um corrimão não leva a mão para trás do ombro. `RetractTucked`: na volta, o braço não se abre para o lado |
| `Core.TargetSelection` | 5 | Notas, rejeições, histerese e empates. `Noise` mexe a câmera com ruído e exige que a seleção não oscile |
| `Core.StancePlanner` | 11 | Posições em volta da mesa e da parede, limites do modo, recusas, alvos baixos, giros e passos pequenos, corredor estreito. `Arrived`: quem chegou não volta a andar. `Fingers`: com a direção dos dedos pedida, dá a volta em vez de recusar. `Repeatable`: a mesma entrada dá o mesmo plano |
| `Core.Perception` | 8 | Relógio de atualização, regras de mão, limites do ponto, orçamento de consultas, seleção, câmera ao ombro, alvos que oscilam no limite, dados ruins |
| `Core.SpatialAwareness` | 2 | As consultas de visão, piso, corpo e braço; registro, reserva e destruição de alvos |
| `Core.PreciseMove` | 9 | `HMPreciseMove`: chegada em várias taxas de quadros, frenagem, giro, escala, troca de destino, desistência, cancelamento e valores inválidos |
| `Core.Lab` | 5 | Os atores do laboratório: alvos que se movem e mudam de velocidade, contagem de toques e alvos que somem ou fogem |
| `Core.TestLibrary` | 14 | As próprias verificações. Ver abaixo |
| Locomoção e pose | 13 | `Trajectory.Stop`, `Trajectory.Turn`, `Locomotion.TurnAboveSpeed`, `Locomotion.WalkOnlyAnalog`, `Locomotion.StrideCommitment`, `BodyMechanics.StepOut`, `BodyMechanics.ElbowSide`, `BodyMechanics.WristRelief`, `BodyMechanics.FootPlant`, `BodyMechanics.HeelRise`, `BodyMechanics.ReachableDescent`, `BodyControl.RegionFree`, `MotionSet.PivotStart` |

### Quem testa os testes

Uma verificação que nunca falha não prova nada. Por isso `Core.TestLibrary` alimenta as verificações com movimento sintético, de dois jeitos:

- **Ideal.** `Phase21IdealMotion` e `InteractionIdealMotion` geram um movimento correto. As verificações têm de aprová-lo. Só podem sair puladas as de qualidade que dependem do resumo da telemetria, que ali não existe. O primeiro vai de HM_051 a HM_075, sem os trajetos de escada e rampa. O da interação cobre HM_087 a HM_119, a 24, 60 e 144 quadros por segundo.
- **Com defeito.** `Phase21TurnFaults`, `Phase21Drag`, `Phase21PreciseFaults`, `Phase21RestFaults`, `InteractionContactFaults`, `InteractionVerdictFaults`, `InteractionReturnFaults`, `InteractionCancelFaults` e `InteractionPerceptionFaults` estragam uma coisa de cada vez. Só as verificações correspondentes podem acusar.

Dois testes conferem as definições. Os dois exigem rótulos únicos em cada teste.

- `Phase21Definitions`: duração de até 62 s, percurso do mapa valendo para todos os perfis nos trajetos de escada e rampa e, de HM_051 a HM_060, os nove ângulos para os dois lados, com o ângulo pedido igual ao escrito no rótulo.
- `InteractionDefinitions`: exigência dos componentes de interação, no máximo um pedido por passo, pedido em todo passo que espera a interação e alvos que existem perto do marcador de partida.

`ReachVerdict` confere o cálculo do veredito esperado.

Uma verificação sem dado para decidir não aprova. Ela sai como pulada. Se foi uma verificação funcional, e nenhuma outra falhou, o teste termina em `NotEvaluated`.

## HM_051 a HM_086: viradas, precisão e terreno

### O que se mede

| Medida | Limite | Tipo |
|---|---|---|
| Velocidade ao começar cada virada | A da marcha, ± 10% | Funcional |
| Resposta a cada virada | Ao menos 10 cm/s no sentido novo em até 0,15 s | Funcional |
| Chega à direção pedida | Erro de até 15° em até 0,35 s mais 0,0045 s por grau | Funcional |
| Não trava ao virar | Até 0,25 s abaixo de 20 cm/s; nunca, em viradas de até 60°. Em HM_051, HM_058 e HM_060 a entrada parte do repouso ou passa por zero, e só vale o limite de 0,25 s | Funcional |
| Chega a cada ponto | Até 7 cm e 5° no fim da pausa | Funcional |
| Sem oscilar em volta do ponto | Passa até 3 cm do ponto e anda até 8 cm a mais que a reta | Funcional |
| Precisão da posição | Até 2 cm, nos pedidos acima de 7 cm | Qualidade |
| Corpo alinhado à câmera depois de parar | Até 15° | Qualidade |
| Arrasto dos pés por apoio, nas janelas medidas | Média 3 cm, p95 6 cm, pior caso 10 cm. O p95 é repetido só com a sola a até 2 cm do piso | Qualidade |

Somam-se as verificações comuns das fases anteriores: integridade dos dados, deslizamento e penetração dos pés, parada no fim e personagem no chão.

O arrasto é medido em todos os testes desta seção, menos nos de toque curto (HM_066), caminhada lenta (HM_073) e nos trajetos de escada e rampa sem virada (HM_076 a HM_078, HM_080, HM_081, HM_083 a HM_086).

### Viradas

Cada teste de HM_051 a HM_060 faz dezoito viradas: 15, 30, 45, 60, 90, 120, 135, 150 e 180° para os dois lados. A de 180° pede 179°, para que o lado seja o escolhido pelo teste, e não um empate.

| Teste | Movimento | O que precisa acontecer |
|---|---|---|
| HM_051 | Saída do repouso em outra direção, andando | Sai na hora na direção pedida e para em até 0,8 s |
| HM_052 | Viradas andando | Responde, assume a direção e não trava |
| HM_053 | Viradas de andar para correr | Idem, e chega à velocidade da corrida |
| HM_054 | Viradas de correr para andar | Idem, e desce à velocidade da caminhada |
| HM_055 | Viradas correndo | Responde, assume a direção e não trava |
| HM_056 | Viradas de sprint para andar | Idem, e desce à velocidade da caminhada |
| HM_057 | Parada de sprint com mudança de direção: pede a nova por 0,2 s e solta | Começa a virar e para em até 1,2 s |
| HM_058 | Parada seguida de nova direção: solta por 0,35 s e volta a correr | Abandona a parada na hora |
| HM_059 | Entrada desfeita logo em seguida: pede por 0,4 s e volta | Responde às duas mudanças |
| HM_060 | Viradas com a alavanca passando pelo centro | Vira como na mudança instantânea |
| HM_061 | Direção que gira aos poucos: 90 e 180°, a 90, 180 e 360 °/s | Acompanha em curva, sem parar |
| HM_062 | Seis mudanças seguidas, de 180 e 90°, a cada 0,5, 0,3, 0,2 e 0,1 s | Continua controlável e retoma a corrida depois de cada sequência |

### Deslocamentos precisos

HM_063 a HM_065 chamam `MoveTo`, do **HM Locomotion**, a mesma função da aproximação. Exigem um perfil de locomoção que atue; no original saem como `Unsupported`.

| Teste | Movimento | O que precisa acontecer |
|---|---|---|
| HM_063 | Microdeslocamentos à frente e atrás: 5, 10, 20, 30, 50, 75, 100 e 150 cm | Chega ao ponto, sem passar dele nem oscilar |
| HM_064 | Microdeslocamentos laterais, nas mesmas distâncias | Idem, sem mudar a orientação |
| HM_065 | Microdeslocamentos com orientação final: gira no lugar e anda a pontos em volta | Chega à posição e à orientação |
| HM_066 | Toques curtos na entrada, de 0,05 a 0,3 s | Cada toque desloca um pouco, e ele para antes do seguinte |

### Marcha, paradas e câmera

| Teste | Movimento | O que precisa acontecer |
|---|---|---|
| HM_067 | Mudanças de marcha em curva | Chega a cada velocidade sem sair da curva |
| HM_068 | Cancelamento de sprint, para corrida e caminhada | Desce à marcha pedida sem parar nem desviar |
| HM_069 | Círculos pequenos, andando e correndo | Fecha as voltas sem parar |
| HM_070 | Oito pequeno, andando e correndo | Troca o lado da curva sem parar |
| HM_071 | Zigue-zague curto em cada marcha | Assume cada direção antes da seguinte |
| HM_072 | Parada com mudança de orientação: a câmera gira 45, 90 e 179° | Para, alinha o corpo à câmera e sai na direção nova |
| HM_073 | Caminhada lenta com câmera livre, com a alavanca a 60% | Anda devagar, e olhar em volta não muda o caminho |
| HM_074 | Paradas em cada fase da passada, correndo: oito arrancadas de duração crescente | Para em até 1 s, em qualquer fase |
| HM_075 | Paradas em cada fase da passada, andando | Para em até 0,8 s, em qualquer fase |

### Escadas e rampas

| Teste | Movimento | O que precisa acontecer |
|---|---|---|
| HM_076 | Escada correndo | Sobe, para na plataforma e desce, sem sair do chão |
| HM_077 | Escada em sprint | Idem |
| HM_078 | Paradas no meio da escada | Fica no degrau, sem escorregar |
| HM_079 | Meia-volta no meio da escada | Vira sobre os degraus sem travar |
| HM_080 | Escada em diagonal, a 20° do eixo | Mantém a diagonal |
| HM_081 | Rampa em sprint, de 15° | Acompanha a inclinação sem sair do chão |
| HM_082 | Meia-volta e parada na rampa | Para na inclinação e a atravessa de lado |
| HM_083 | Rampa em diagonal, a 30° do eixo | Mantém a diagonal nos dois sentidos |
| HM_084 | Rampa de 30 graus | Sobe e desce sem perder o chão |
| HM_085 | Escada de degraus altos, de 25 cm | Alcança cada degrau sem tropeço da pelve |
| HM_086 | Escada de degraus baixos, de 10 cm | Passa quase como no plano |

Conforme o trajeto, conferem-se a altura em que ele para, a direção seguida, a inclinação do piso e a velocidade vertical da pelve. Andando, a pelve pode subir ou descer a até 300 cm/s; correndo, a 600; em sprint, a 720.

## HM_087 a HM_119: interação

Todos exigem os componentes de percepção, alcance e interação, um perfil de locomoção que atue e a funcionalidade *Body Control* ligada. Sem isso, o teste sai como `Unsupported`. É o que acontece com o personagem original do template.

### Como um caso é montado

Quase todo caso são dois passos. `<Caso>_Place` põe o personagem no marcador e espera 2 s, porque o corpo leva um tempo para assentar depois de um teleporte. O passo seguinte, com o nome do caso, faz o pedido e termina quando a interação acaba e o braço volta. A duração escrita no passo é só um limite: 7 s, 5 s em cada toque de HM_111, 12 s com aproximação e 24 s no caso em que a aproximação é bloqueada.

O teste chama a interação por função, com opções próprias. O jogador é simulado por Enhanced Input quando o caso precisa que ele ande, corra ou pule. Ao fim, o executor retira os obstáculos que criou e devolve o modo, a mão, o estilo, a percepção, o controle corporal e os alvos ao que eram.

### Contato e distância

*Pela geometria* quer dizer que o teste não declara o resultado: ele sai da conta descrita em [Como o resultado esperado é calculado](#como-o-resultado-esperado-é-calculado).

| Teste | O que cobre | Resultado esperado |
|---|---|---|
| HM_087 | Mesa de referência, a 15, 30, 45, 60 e 80 cm da borda | Toca até 45 cm. A 60 e 80 cm, qualquer dos dois |
| HM_088 | Alturas baixas: 20, 40, 60, 75 e 90 cm. A coluna não deixa o corpo chegar mais perto | Pela geometria, sem contar com um passo |
| HM_089 | Alturas altas: 110, 130, 150, 170 e 190 cm, na mesma coluna | Idem |
| HM_090 | Alvos à frente e à direita: 0, 45, 90 e 135° | Vira-se quando precisa e toca todos. A 45°, com a mão direita |
| HM_091 | Alvos à esquerda e atrás: 45, 90, 135 e 180° | Idem. A 45°, com a mão esquerda |
| HM_092 | Partida virada, alvo à direita: 15, 30, 60, 120 e 150° | Toca todos. A 30°, com a mão direita |
| HM_093 | Partida virada, alvo à esquerda, nos mesmos ângulos | Toca todos. A 30°, com a mão esquerda |
| HM_094 | Distâncias curtas, com assistência: 30 a 90 cm | Pela geometria, com um passo quando precisa |
| HM_095 | Distâncias longas, com aproximação: 120 a 300 cm | Pela geometria, andando até o alvo |
| HM_096 | Os três modos de aproximação | Só sai do lugar quando o modo permite. Longe demais para o modo, recusa por `TooFar` |
| HM_109 | Aproximação de 1, 2 e 3 m, e por uma passagem estreita | Anda até o alvo e toca |
| HM_110 | Quatro partidas para o mesmo alvo: duas de frente para ele, uma de lado e uma de costas | Chega e toca de todas |
| HM_115 | Dez distâncias, em modo manual | Pela geometria |
| HM_116 | Oito direções, em modo manual, mais uma mesa e um painel | Pela geometria; toca na mesa e recusa o painel |

### Obstáculos e percepção

| Teste | O que cobre | Resultado esperado |
|---|---|---|
| HM_097 | Painel, prateleira e nicho | Recusa o do painel, que não tem solução, por obstáculo ou por falta de posição. Toca os outros dois |
| HM_098 | Barra, parede e coluna | Toca os três: desvia, troca de mão ou contorna |
| HM_099 | Uma placa que surge antes do pedido, com a mão a caminho e com o corpo a caminho, e depois some | Antes do pedido, recusa. Com a mão a caminho, desiste em até 0,35 s. Com o corpo a caminho, conclui ou desiste com motivo. Sem a placa, volta a tocar |
| HM_100 | Seleção entre vários alvos | Não oscila, não escolhe o escondido, respeita a prioridade e passa ao seguinte |
| HM_101 | Seleção pela câmera | Escolhe o alvo para onde ela aponta |
| HM_102 | Alvo coberto, descoberto, que some, que é substituído ou destruído; percepção desligada e religada; longe demais; de costas | Deixa de escolher na hora certa, e com o motivo certo |
| HM_103 | Alvo em movimento: 5, 15, 30 e 60 cm/s, em círculo, que escapa e rápido demais | Acompanha os lentos e desiste dos outros |

### Interrupções

| Teste | O que cobre | Resultado esperado |
|---|---|---|
| HM_104 | Cancelar em cada etapa, da avaliação à recuperação | `PlayerCancelled` em até 0,05 s. Com o braço já voltando, nada muda |
| HM_105 | Sair andando em cada etapa, da aproximação à recuperação | `PlayerMoved` em até 0,1 s, e ao menos 100 cm/s no fim do passo |
| HM_106 | Pulo, sprint e queda | `Falling` ou `PlayerMoved` em até 0,1 s |
| HM_107 | Alvo que some, foge ou é destruído | `TargetDisabled`, `TargetMoved` ou `TargetDestroyed`. A fuga tem até 0,7 s para ser notada |
| HM_108 | Segundo pedido com prioridade igual, maior e menor; pedido travado; outro sistema que toma o braço | Igual ou maior substitui, menor é ignorado, o travado termina. Com o braço tomado, `Interrupted` em até 0,1 s |
| HM_119 | Mudanças no meio: uma placa surge no lugar do antebraço, com a mão no alvo; o personagem renasce em outro lugar; o controle corporal é desligado; o estilo é trocado e a percepção é desligada com a mão a caminho | Com a placa, falha por obstáculo em até 0,35 s. Ao renascer, `Interrupted` em até 0,05 s. Sem controle corporal, `TargetMoved` em até 1 s. Nas duas últimas mudanças, toca mesmo assim. Depois de todas, volta a tocar |

### Uso

| Teste | O que cobre | Resultado esperado |
|---|---|---|
| HM_111 | Vinte toques seguidos, sem espera | Todos tocam, e nada se acumula |
| HM_112 | Mão exigida e preferida | Usa a pedida. Se a exigida está do lado oposto ao alvo, alcança com ela ou recusa; nunca troca |
| HM_113 | Os estilos Realistic e Responsive | Cada passo usa o seu. A 45 cm, o Responsive chega antes |
| HM_114 | Pedir andando, correndo e ao se afastar | Espera a parada e toca. Se o jogador insiste, recusa por `PlayerMoved` |
| HM_117 | Puxador do armário, lata e caixa | Toca |
| HM_118 | Interruptor, prateleira, corrimão e copo | Toca |

### O que se mede em um toque

| Medida | Limite | Tipo |
|---|---|---|
| Falsas recusas, falsas aceitações, falhas de execução | Nenhuma | Funcional |
| Erro de contato, durante toda a permanência. A mão que sai do alvo depois de tocar conta pela distância até ele | 2 cm; 3 cm em HM_103 | Funcional |
| Precisão do contato | 1 cm; 2 cm em HM_103 | Qualidade |
| Orientação da mão no contato | 10° | Funcional |
| Punho a uma palma do alvo, medido nos ossos | 2 cm. Só com alvo parado | Funcional |
| Pés no lugar durante o alcance, medidos na bola do pé | 1 cm | Funcional |
| Cotovelo sem inversão | 900 °/s em volta do braço | Funcional |
| Mão gira sem estalo | 1.500 °/s, vista do peito | Funcional |
| Cabeça gira sem estalo | 600 °/s, vista do peito | Funcional |
| Mão sem salto | 800 cm/s em relação ao quadril, e 3 cm em um quadro que os vizinhos não expliquem | Funcional |
| Ossos sem alongar | 0,2 cm | Funcional |
| Braço sem hiperextensão, no contato | 0,98 do comprimento | Funcional |
| Aproximação andando, sem teleporte | 300 cm/s | Funcional |
| Tudo devolvido | Sem etapa, deslocamento, reserva, controle corporal ou ajuste do CharacterMovement que sobre | Funcional |
| Eventos na ordem | Cada um no máximo uma vez, e um só fim. O contato pode se perder e voltar | Funcional |
| Braço fora dos obstáculos, do ombro às pontas dos dedos | 2 cm dentro da geometria | Qualidade |
| Punho dentro da amplitude, entre o antebraço e os dedos | 75° | Qualidade |
| Tornozelo dentro da amplitude: quanto a canela tomba sobre o pé | 45° | Qualidade |
| Cabeça dentro da amplitude, em relação ao peito | 80° | Qualidade |

O erro vem da pose final, depois de toda a animação, e não do alvo que o sistema deu ao braço. A verificação do punho existe para não depender da mesma conta: ela ignora a palma calculada pelo `UHMReachComponent` e mede do osso do punho ao alvo.

O pé era medido no tornozelo até a terceira revisão visual. Desde que o calcanhar sobe para agachar, o tornozelo se move com o pé parado, e a medida passou para a bola, que é o que apoia. O limite continua 1 cm. O tornozelo ganhou um critério próprio, criado depois que a revisão visual achou a canela quase deitada, com o pé plano, num alvo a 40 cm do chão.

O braço dentro dos obstáculos é medido por traços ao longo dos ossos do braço que age, nos dois sentidos, contra o que bloqueia o canal da percepção: o cenário, as caixas que o teste cria e o próprio objeto do alvo, se ele tiver colisão. O valor é o comprimento de osso que ficou dentro. HM_099 confere essa medida, mas não a amplitude do punho nem a da cabeça.

Uma mão ou uma cabeça que troca de lado num quadro não sai do lugar, e nenhuma medida de posição a acusa. Por isso o giro é medido à parte, da preparação à devolução do corpo. Os limites ficam acima do gesto rápido: segundo o comentário do código, o antebraço chega perto de 1.200 °/s, e a cabeça, de 500.

Os ajustes do CharacterMovement só são comparados com o personagem parado antes e depois, porque andando eles são os da marcha. Os casos sem essa comparação são citados no resultado da verificação.

Somam-se as verificações comuns: integridade dos dados, deslizamento e penetração dos pés. As medidas do braço também têm de ser números finitos.

A subida dos pés, o giro do peito e o cotovelo erguido são gravados em cada pedido, sem limite. O último (`elbowRaise`, em graus) é quanto o braço que age se afasta da vertical fora do contato, além do que se afasta com a mão no alvo. Um valor alto é o cotovelo que se abre como uma asa no caminho.

O salto da mão só é julgado em quadros de até 21 ms. Em um quadro mais longo, a chegada e a partida de um gesto rápido cabem no mesmo quadro e parecem um salto. O limite de velocidade vale em qualquer quadro.

Nas interrupções medem-se o resultado e o motivo, a etapa em que a causa caiu, o prazo, contado da causa ao fim da interação com um quadro de folga, e a volta do corpo, em até 1,5 s. Se a causa caiu em outra etapa, a verificação da etapa sai como pulada. Pés, cotovelo, mão, giro da cabeça, ossos, devolução e eventos têm os mesmos limites do toque. O braço nos obstáculos e a amplitude do punho e da cabeça são gravados, mas não julgados; a exceção é o braço em HM_099.

`ContactErrorMax`, `ObstaclePenetration`, `WristBend` e `HeadTurn` não têm valor de referência do personagem original, porque ele não toca em nada. Passar desses limites é sempre `QualityConcern`, e nunca `KnownLimitation`.

## Como o resultado esperado é calculado

Um teste que pergunta ao avaliador se o alvo é alcançável, e depois confere se o sistema obedeceu, só prova que o sistema concorda consigo mesmo. Aqui o esperado vem de outra conta, em `HMReachMeasures.cpp`, que não chama o avaliador, o planejador nem a percepção.

Cada pedido declara o que espera:

| `EHMReachExpectation` | Significado |
|---|---|
| `Geometry` | O padrão: decide a conta abaixo |
| `Touch` | Tem de tocar |
| `Refuse` | Tem de recusar, com motivo |
| `Either` | Qualquer dos dois, desde que termine bem ou recuse com motivo |
| `Interrupted`, `Ignored` | O caso é cortado ou ignorado de propósito, e não entra na conta de acertos |

Com `Geometry`, a função `JudgeReach` lê os ossos da pose final no instante do pedido: pés, quadril, ombros, comprimento dos braços e da mão. O deslocamento e o giro permitidos vêm do modo e do perfil. Em seguida responde a duas perguntas simples:

1. **É impossível?** Nem com tronco, braço e mão em linha reta, com folga no quadril e no ombro, o corpo chega ao alvo.
2. **É fácil?** Existe um lugar permitido em que o tronco, reto e inclinado até 45°, com o quadril até 20 cm mais baixo, deixa o alvo a no máximo 90% do braço, sem torcer o corpo nem cruzar o braço.

```mermaid
flowchart TD
	A[Pose final no pedido] --> B{O alvo cabe no corpo<br>todo esticado?}
	B -- não --> U[Unreachable<br>tem de recusar]
	B -- sim --> C{Há um lugar permitido<br>em que o toque é fácil?}
	C -- sim --> R[Reachable<br>tem de tocar]
	C -- não --> D[Undecided<br>vale tocar ou recusar]
```

Entre o impossível e o fácil a resposta é `Undecided`. É uma escolha: perto do limite, uma conta simples não tem autoridade para reprovar o sistema. Esses casos aparecem no relatório como *no limite*, separados dos acertos.

A conta não conhece obstáculos. Nos cenários com obstáculos, o esperado é escrito à mão no teste.

| Resultado | Quando |
|---|---|
| `correctTouch`, `correctRefusal` | Fez o que se esperava |
| `limitTouch`, `limitRefusal` | Esperava-se `Either` |
| `falseRefusal` | Tinha de tocar e recusou |
| `falseAcceptance` | Tinha de recusar e começou |
| `executionFailure` | Aceitou e não completou, ou parou sem motivo |
| `notCounted` | Interrompido ou ignorado de propósito |

Um toque só conta se o alvo também o registrou: o contador de `AHMTouchTarget` tem de subir. A exceção é o alvo destruído ou reiniciado antes da conferência.

## Executar no editor

1. Abra o editor com `Tools/Start-Editor.ps1`. Feche o PIE.
2. **Tools > Session Frontend > Automation**.
3. Filtre por `HumanMotion.Core` ou `HumanMotion.Gameplay`. Para um só, use o número: `HM_104`.
4. Marque e pressione **Start Tests**.

O teste abre o mapa indicado em `LabMap`, de `UHMTestSettings`, e usa o personagem do GameMode dele. Na primeira vez, os índices do Pose Search ainda estão sendo construídos; o teste espera até 90 s e, depois disso, termina como `Blocked`.

Pelo MCP, use `RunTests` do `AutomationTestToolset`. Os detalhes estão em [Testes automatizados](../05_AutomatedTests.md).

## Executar por script

Com `L_HM_AnimationLab` aberto e fora do PIE. As chamadas voltam na hora: os testes seguem em segundo plano.

```python
import sys, unreal
sys.path.append(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Tools/Unreal")
import run_phase21

# Só a interação, três vezes, no perfil Realistic.
run_phase21.start_reach(3)
```

| Função | O que faz | Pasta em `Reports` |
|---|---|---|
| `start_comparable` | Compara o original, o desligado, os dois perfis e duas referências controladas | `Phase21` |
| `start_ablations` | O Realistic sem uma funcionalidade de cada vez | `Phase21Ablations` |
| `start_clocks` | Relógio sintético | `Phase21Clocks` |
| `start_reach` | A interação, HM_087 a HM_119, em relógio sintético | `Phase3` |
| `start_rates` | Tempo real, com tetos de quadros diferentes | `Phase21Rates` |
| `stop` | Encerra | |

`start_reach` usa o Realistic a 60 quadros por segundo e grava na subpasta `C_Realistic_S060`. Para os dois perfis:

```python
run_phase21.start_reach(3, configurations=("C_Realistic", "D_Responsive"))
```

Para a interação em tempo real, com o resultado em `Phase21`:

```python
run_phase21.start_comparable(3, tests=run_phase21.REACH_TESTS, configurations=["C_Realistic"])
```

Sem `tests`, as outras funções rodam uma seleção de testes de locomoção, escrita no início de `run_phase21.py`. Nelas, os testes de interação só entram quando pedidos.

As referências controladas separam causa e efeito. `E_RealisticFast` é a mecânica do Realistic nas velocidades do original; `F_OriginalSlow`, o original nas velocidades do Realistic. Uma melhora que só aparece no perfil mais lento vem da velocidade, e não da mecânica.

As configurações trocam o perfil de **locomoção**. O estilo de alcance continua o do personagem, e só HM_113 e HM_119 o trocam. Para medir o custo dos dois estilos, use `run_baseline.start_reach_benchmark()`, que roda com 1, 5, 10 e 20 personagens e grava em `Saved/HumanMotion/Benchmarks`.

## Relógio sintético

Uma máquina que não sustenta 144 quadros por segundo não consegue testar 144 quadros por segundo em tempo real. `UHMSyntheticTimeStep` resolve isso: entrega ao jogo uma lista de durações de quadro, tão depressa quanto a máquina conseguir. O jogo vê quadros de 6,94 ms, mesmo que cada um leve mais que isso para ser produzido.

```python
run_phase21.start_clocks(3, tests=["HM_087", "HM_104"], configurations=("C_Realistic",), clocks=["S030", "S144", "SHitch100"])
```

| Relógio | Quadros |
|---|---|
| `S024`, `S030`, `S045`, `S060`, `S075`, `S090`, `S120`, `S144` | Iguais, na taxa do nome. O primeiro muda a cada repetição, para que os comandos caiam em outro ponto do quadro |
| `SVar` | Entre 24 e 144 por segundo, com variação lenta e ruído |
| `SHitch050`, `SHitch100` | 60 por segundo, com um quadro de 50 ou 100 ms de vez em quando |

A lista vai em `FrameTimes`, de `FHMTestOptions`, em segundos. Cada duração tem de estar entre 0,001 e 0,5. A lista se repete em ciclo.

O que muda em relação ao tempo real:

| | Tempo real | Sintético |
|---|---|---|
| Quem define o quadro | A máquina, até `MaxFPS` | A lista |
| Quadro acima de 0,1 s | Descarta a tentativa e repete, até três tentativas | Faz parte do teste |
| No resultado | `maxFps` | `clock`, com `kind` igual a `synthetic` |

O relógio sintético não substitui o tempo real: a entrada, a renderização e as esperas da máquina ficam de fora. Os resultados vão para uma pasta própria, e `hm_report.py` avisa se encontra os dois tipos juntos. O teste termina como `Blocked` se o motor já estiver sob outro relógio.

## Resultados

Cada teste grava `<Id>_run<N>.json`. Os de interação têm nele um campo `interaction`:

| Campo | Conteúdo |
|---|---|
| `attempts` | Um item por pedido: alvo, modo, esperado, veredito, resultado, motivo, medidas, tempo de cada etapa e o que sobrou no fim |
| `events` | Eventos do componente, com o tempo |
| `actions` | O que o teste fez, e em que etapa a interação estava |
| `steps` | Quando cada passo começou, com a etapa e o número da interação |
| `candidates` | O que a seleção via no fim de cada passo, com nota e motivo da rejeição |
| `frames` | Nome da tabela por quadro: `reach.csv`, na pasta da sessão de telemetria |

Ao lado de `events`, `actions`, `steps` e `candidates`, que são tabelas, há a lista das colunas: `eventColumns`, `actionColumns`, `stepColumns` e `candidateColumns`.

`reach.csv` tem uma linha por quadro, com a palma, o alvo, o erro, ombro, cotovelo, punho, pés, pelve, giro do tronco, osso do braço dentro do cenário (`arm_inside_cm`), dobra do punho (`wrist_bend_deg`), deslocamento em curso, controles corporais vivos, etapa e alvo selecionado. É por ele que se descobre em que quadro uma verificação falhou. O giro da mão e o da cabeça não estão nele: deles só há o pior valor de cada pedido, em `attempts`.

## Relatórios

Os três são Python puro, sem dependências, e rodam fora do editor. Sem `--root`, leem `Saved/HumanMotion`; sem `--out`, gravam na pasta `Reports` da raiz lida.

```powershell
python -X utf8 Tools\HumanMotion\hm_reach.py
```

```powershell
python -X utf8 Tools\HumanMotion\hm_pivots.py Phase21 --infer
```

```powershell
python -X utf8 Tools\HumanMotion\hm_report.py --help
```

| Ferramenta | Para quê | Saída |
|---|---|---|
| `hm_reach.py` | Interação: resultado de cada teste com o que reprovou ou foi pulado, esperado e observado, recusas no limite com o alvo ao alcance pela geometria, classes de alcance, medidas, interrupções por etapa, devolução do corpo, caso a caso | `reach_<pasta>.md`, `.html` e `.csv`, com uma linha por pedido |
| `hm_pivots.py` | Viradas: arrasto por apoio, tempo até a direção, velocidade mínima e quanto passou do ângulo, por transição e por ângulo | `pivots_<pasta>.md`, `.html` e `.csv`, e `pivots_<pasta>_turns.csv`, com uma linha por virada |
| `hm_report.py` | O resto: uma sessão, uma configuração inteira, comparação entre configurações, desempenho, diário e índice | Depende do comando |

Três cuidados:

- **Sem pasta, `hm_reach.py` lê `Reports/Phase3`**, onde `start_reach` grava. Para os resultados das outras funções, informe a pasta: `Phase21` ou `Phase21Clocks`. Para os testes rodados pelo Session Frontend, use `Automation`: ele abre a rodada mais recente de `Reports/Runs`.
- **`hm_reach.py` não recalcula nada.** Ele mostra o que o executor mediu. Uma célula vazia é medida indisponível, e não zero. O giro da mão, o da cabeça e o cotovelo erguido (`hand_rate_deg_s`, `head_rate_deg_s` e `elbow_raise_deg` no CSV) aparecem como "sem meta". Os limites dos dois primeiros são os dos testes, e o resultado está na coluna das reprovadas.
- **`--infer` serve para comparar com a fase 2.** HM_051 a HM_061 trazem as viradas marcadas nos rótulos dos passos. Os testes antigos não: a opção deduz as viradas das mudanças de direção.

As ferramentas têm testes próprios:

```powershell
python -X utf8 Tools\HumanMotion\test_hm_report.py
```

```powershell
python -X utf8 Tools\HumanMotion\test_hm_reach.py
```

```powershell
python -X utf8 Tools\HumanMotion\test_hm_pivots.py
```

## Resultados da bateria

| Situação das execuções | HM_051 a HM_086 | HM_087 a HM_119 |
|---|---|---|
| Aprovadas | Original 3 de 36, Realistic 48 de 108, Responsive 18 de 36 | Realistic 99 de 99, Responsive 31 de 33 |
| Limitação conhecida | 0 nos três | 0 nos dois |
| Atenção de qualidade | Original 27, Realistic 60, Responsive 17 | Realistic 0, Responsive 1: em HM_117 o braço entrou 5,3 cm numa caixa. O limite é 2 cm |
| Falha funcional | Original 3: HM_056, HM_073 e HM_084. Realistic 0. Responsive 1: em HM_084, a pelve desce a rampa a 309 cm/s. O limite é 300 | Realistic 0, Responsive 1: em HM_112, o pedido que prefere a direita usou a esquerda |

As ressalvas do Realistic em HM_051 a HM_086 são os mesmos 20 testes nas três execuções. Dos 180 critérios de qualidade excedidos, 174 são de arrasto ou deslizamento dos pés. Das 36 execuções do Original, 3 ficaram sem avaliação, de HM_063 a HM_065: ele não tem o deslocamento preciso.

| Medida da interação | Realistic | Responsive |
|---|---|---|
| Resultados corretos, sobre os pedidos com resposta definida | 363 de 363: 336 toques e 27 recusas | 121 de 121: 112 toques e 9 recusas |
| Pedidos no limite | 48: tocou em 24, recusou 24 | 16: tocou em 10, recusou 6 |
| Erro de contato, alvo parado: média e máximo | 0,31 e 0,57 cm (1,20) | 0,31 e 0,70 cm (1,01) |
| Erro de contato, alvo em movimento: máximo | 0,59 cm, em 15 toques (0,77) | 0,52 cm, em 5 toques (0,55) |
| Recusas no limite com o alvo ao alcance pela geometria | 6: HM_087 a 60 e a 80 cm, nas 3 execuções, por `NoStance` | 1: HM_087 a 80 cm, por `NoStance` |
| Osso do braço dentro do cenário, maior valor em um toque | 1,9 cm, em HM_087 a 45 cm (5,4) | **5,3 cm**, na frente da caixa de HM_117 (5,9) |
| Dobra do punho, maior valor em um toque | 72,0° | 71,6° |
| Giro da cabeça em relação ao peito, maior valor em um toque | 70,4° | 75,9° |
| Velocidade do giro da mão, vista do peito, maior valor em um toque | 1.084 °/s | 1.107 °/s (1.277) |
| Velocidade do giro da cabeça, vista do peito, maior valor em um toque | 351 °/s (353) | 343 °/s (504) |
| Cotovelo erguido além do que o contato pede, mediana e maior valor | 10° e 17° (59°) | 11° e 29° (71°) |
| Do cancelamento ao fim da interação | No mesmo quadro, em 24 cancelamentos | No mesmo quadro, em 8 cancelamentos |
| Do fim da interação ao corpo livre | Mediana 1,13 s, maior 1,50 s. Cortada antes do fim, até 0,78 s | Mediana 1,12 s, maior 1,55 s. Cortada antes do fim, até 0,78 s |

As colunas são os perfis de locomoção `C_Realistic` e `D_Responsive`, no commit 07acacd, com relógio sintético de 60 quadros por segundo. O Realistic soma 3 execuções de cada teste, e o Responsive tem 1. As três execuções são quase iguais: 151 dos 180 pedidos repetiram todas as medidas, com diferença menor que 0,05. As outras diferenças estão sobretudo em HM_103 e HM_111.

Os valores são dos toques concluídos. Entre parênteses está o maior valor contando também os pedidos interrompidos, quando ele passa do primeiro. O erro de 1,20 cm é de HM_119: o controle corporal é desligado, e a mão sai do alvo. Os 5,4 e 5,9 cm são o comprimento de osso dentro de uma placa de 4 cm, no mesmo teste: ela surge onde o antebraço já está. Nenhum critério de HM_119 cobre o braço.

A falha de HM_112 no Responsive é de preferência. O corpo parte 11,6° mais virado do que no Realistic, o alvo fica a 18,5° para a esquerda, e o custo da mão esquerda vence a preferência pela direita. A regra é uma preferência, mas o teste exige a mão pedida.

| Medida das viradas | Original | Realistic | Responsive |
|---|---|---|---|
| Arrasto por apoio, HM_051 a HM_061: média, p95 e pior | 4,5, 20,8 e 86,5 cm | 2,9, 8,4 e 78,5 cm | 2,1, 5,4 e 73,1 cm |
| Erro de posição, HM_063 a HM_065 | Não suportado | 0,5 cm. O pedido de 5 cm fica a 5 cm: a postura absorve a diferença, e o corpo não anda | O mesmo |

Outros relógios sintéticos, na versão final:

| Relógio | HM_087 a HM_119, Realistic, uma execução | HM_003, HM_006, HM_010, HM_023 e HM_033 |
|---|---|---|
| `S030` | 33 de 33 aprovados | Realistic aprovado. Responsive sem falha funcional |
| `S120` | 31 de 33. Ressalva em HM_087 e HM_117: 2,04 e 2,16 cm de osso do braço dentro do objeto, para um limite de 2 | O mesmo |
| `SVar` | 32 de 33. Ressalva em HM_099: ao parar contra a barreira, o pé esquerdo escorrega, com p95 de 71 cm/s para um limite de 30 | O mesmo |
| `S024`, `S045`, `S075`, `S090`, `S144`, `SHitch050` | Não medido | O mesmo |
| `SHitch100` | Não medido | **Realistic falha em HM_033, nas 3 execuções.** Responsive sem falha funcional |

Nos três primeiros, cada um dos 180 pedidos terminou com o mesmo resultado de 60 quadros por segundo. Três mudaram no detalhe: em `S030`, a recusa de `E_Panel` saiu como `BodyObstructed`, e não `NoStance`, e `J_Box_Front` foi tocada com a esquerda, e não com a direita; em `S120` e `SVar`, `G_5` foi tocado com a direita, e não com a esquerda.

No Responsive, HM_010 é limitação conhecida nos onze relógios, contando `S060`, e HM_023 e HM_033, em parte deles. HM_023 saiu com ressalva em `S024` e `SVar`: o pé direito escorrega, com p95 de 52 e 49 cm/s para um limite de 30.

Tempo de parede de HM_051 a HM_119 no Realistic, com relógio sintético: 32,6 minutos na primeira repetição e 26,6 e 26,7 nas outras duas.

## O que os testes não cobrem

- **Controle físico.** Nenhum aparelho foi usado, e as teclas da interação também não são exercitadas.
- **A espessura do corpo contra o cenário.** O braço é medido pela linha dos ossos, do ombro às pontas dos dedos, na colisão simples dos objetos. A grossura do braço, cada dedo, o tronco e o outro braço ficam de fora: um cotovelo que raspa numa parede pode passar. Nas interrupções, menos em HM_099, o valor é só gravado.
- **Pedido em espera que se perde.** Nenhum teste em jogo descarta um pedido por tempo, por `Cancel` ou por outro pedido.
- **Direção presa em interação travada.** HM_108 confere que a travada resiste a `Cancel`. Que ela ignora o jogador andando não tem teste.
- **Outros esqueletos.** Todos os testes usam o personagem do template.
- **Dois personagens no mesmo alvo.** A reserva é conferida nos testes de unidade, e não com dois personagens em cena.
- **Aparência.** Um toque pode passar em tudo e ainda parecer estranho. Isso se julga olhando.
