# Perfis de locomoção

Um perfil é um Data Asset, `UHMCharacterLocomotionProfile`. Ele guarda tudo que distingue uma forma de se mover da outra: velocidades, aceleração, frenagem, curvas, estilo de animação e camada de pose. Ajustar um valor não exige compilar.

| Perfil | Asset | Para que serve |
|---|---|---|
| Original | `DA_HM_Locomotion_Original` | Não escreve nada. É o personagem do Game Animation Sample, para comparar |
| Realistic | `DA_HM_Locomotion_Realistic` | Peso e inércia de um adulto saudável, com o estilo Relaxed e as velocidades nativas dessas animações |
| Responsive | `DA_HM_Locomotion_Responsive` | As velocidades originais, com o contato dos pés, as curvas e o corpo do HumanMotion |

O Responsive existe também para separar efeitos. Parte do ganho do Realistic vem de andar e correr mais devagar; o que o Responsive melhora não pode ser atribuído à velocidade.

**Fase 2.1.** Os valores deste documento continuam os mesmos. Entraram um parâmetro, `StepOutLift`, e duas propriedades do Animation Blueprint. Alguns parâmetros passaram a agir de outro jeito, e isso está anotado junto de cada tabela. As causas e as medidas estão em [Phase2_1](../Phase2_1/PHASE_2_1_COMPLETION_REPORT.md).

## Como trocar

| Onde | Como |
|---|---|
| No laboratório | Tecla **L** percorre os perfis. **I** escolhe uma funcionalidade e **Y** a liga ou desliga |
| No console | `hm.Locomotion.Profile Realistic` e `hm.Locomotion.Feature Breathing 0` |
| Em Blueprint | `SetProfile`, `SetProfileByName` e `SetFeatureEnabled`, no componente **HM Locomotion** |
| Valor inicial | Propriedade `Initial Profile` do componente, em `BP_HM_Character` |

A troca vale na hora e não reinicia o movimento. Os efeitos de pose entram e saem suavizados.

## Velocidades

A especificação pede sete faixas. O perfil Realistic as cobre assim:

| Faixa pedida | cm/s | Como se chega a ela |
|---|---|---|
| Muito lenta | 60 a 90 | Fora do perfil: não há animação para ela. Ver `13_AssetRequirements.md` |
| Relaxada | 100 a 135 | Alavanca parcial, com cadência reduzida |
| Normal | 135 a 165 | Alavanca parcial até o limite da caminhada, ou modo de caminhada no teclado |
| Rápida | 165 a 200 | Só no Responsive, até 200 |
| Trote | 250 a 350 | Alavanca parcial na corrida. Até 319 não há animação própria: é a corrida desacelerada |
| Corrida | 350 a 500 | 375 no Realistic, 500 no Responsive |
| Sprint | 550 a 750 | 585 no Realistic, 700 no Responsive |

No teclado, as três marchas continuam nos controles do template: a corrida é o padrão, a tecla de caminhada alterna e a de sprint se mantém pressionada.

**Fase 2.1.** Com o modo de caminhada ligado, a velocidade cresce até o fim do curso da alavanca. Antes ela já chegava ao máximo em `RunEnter`, o ponto em que começaria uma corrida que esse modo não permite. Sem o modo de caminhada, nada mudou.

## Parâmetros

Os valores saem de `Tools/Unreal/build_locomotion.py`, que cria os assets. Rodar o construtor de novo devolve os assets a estes números.

### Caminhada

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `Speed` | Velocidade para a frente com entrada total. Deve coincidir com a velocidade nativa das animações do conjunto. (cm/s) | 165 | 200 |
| `MinSpeed` | Menor velocidade que as animações desta marcha acompanham. Limite inferior da entrada analógica. (cm/s) | 85 | 80 |
| `Acceleration` | Aceleração ao sair do repouso. cm/s². | 500 | 800 |
| `AccelerationAtSpeed` | Aceleração ao chegar à velocidade da marcha: ninguém acelera igual no começo e no fim. cm/s². | 420 | 800 |
| `BrakingDeceleration` | Frenagem sem entrada, a partir da velocidade desta marcha. Entre duas marchas o valor é interpolado pela velocidade. cm/s². | 640 | 1500 |
| `SlowdownDeceleration` | Frenagem com entrada, quando a velocidade está acima da desejada (passar de corrida para caminhada). cm/s². | 320 | 500 |
| `TurnAcceleration` | Limite da aceleração lateral que as pernas produzem nas curvas. Zero = sem limite, só o atrito. cm/s². | 0 | 0 |
| `GroundFriction` | Atrito de chão do CharacterMovement: a rapidez com que a velocidade se alinha à entrada. | 6 | 6 |
| `LateralSpeedScale` | Fração da velocidade mantida de lado e de costas, quando o corpo segue a câmera. Deve acompanhar as animações do conjunto: nem todo estilo anda mais devagar nessas direções. Zero = a proporção que o personagem já usa. | 0,95 | 0 |
| `BackwardSpeedScale` | O mesmo que LateralSpeedScale, de costas. | 0,85 | 0 |
| `PivotDeceleration` | Virada em ângulo fechado: quem corre freia, firma o pé e retoma noutra direção. A velocidade vai em linha reta da atual para a pedida, perdendo a primeira e ganhando a segunda nestes ritmos, que devem ser os das animações de virada e de inversão do conjunto. PivotDeceleration zero = sem fase própria, só o atrito. cm/s². | 710 | 1250 |
| `PivotAcceleration` | Ritmo em que a virada ganha a velocidade nova. Ver PivotDeceleration. cm/s². | 390 | 800 |

### Corrida

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `Speed` | Velocidade para a frente com entrada total. Deve coincidir com a velocidade nativa das animações do conjunto. (cm/s) | 375 | 500 |
| `MinSpeed` | Menor velocidade que as animações desta marcha acompanham. Limite inferior da entrada analógica. (cm/s) | 230 | 300 |
| `Acceleration` | Aceleração ao sair do repouso. cm/s². | 750 | 800 |
| `AccelerationAtSpeed` | Aceleração ao chegar à velocidade da marcha: ninguém acelera igual no começo e no fim. cm/s². | 520 | 800 |
| `BrakingDeceleration` | Frenagem sem entrada, a partir da velocidade desta marcha. Entre duas marchas o valor é interpolado pela velocidade. cm/s². | 900 | 1800 |
| `SlowdownDeceleration` | Frenagem com entrada, quando a velocidade está acima da desejada (passar de corrida para caminhada). cm/s². | 340 | 500 |
| `TurnAcceleration` | Limite da aceleração lateral que as pernas produzem nas curvas. Zero = sem limite, só o atrito. cm/s². | 1000 | 1400 |
| `GroundFriction` | Atrito de chão do CharacterMovement: a rapidez com que a velocidade se alinha à entrada. | 6 | 6 |
| `LateralSpeedScale` | Fração da velocidade mantida de lado e de costas, quando o corpo segue a câmera. Deve acompanhar as animações do conjunto: nem todo estilo anda mais devagar nessas direções. Zero = a proporção que o personagem já usa. | 0,9 | 0 |
| `BackwardSpeedScale` | O mesmo que LateralSpeedScale, de costas. | 0,8 | 0 |
| `PivotDeceleration` | Virada em ângulo fechado: quem corre freia, firma o pé e retoma noutra direção. A velocidade vai em linha reta da atual para a pedida, perdendo a primeira e ganhando a segunda nestes ritmos, que devem ser os das animações de virada e de inversão do conjunto. PivotDeceleration zero = sem fase própria, só o atrito. cm/s². | 1300 | 2450 |
| `PivotAcceleration` | Ritmo em que a virada ganha a velocidade nova. Ver PivotDeceleration. cm/s². | 750 | 800 |
| `PivotDepth` | Quanto a virada de 135° se aproxima da parada antes de retomar. 0 = velocidade em linha reta, que nesse ângulo só cai a 0,38 da inicial; 1 = para por completo. Age aos poucos a partir de 80°. Há animações que quase param: sem isto, a cápsula passa delas e arrasta o pé de apoio. | 0 | 0,75 |

### Sprint

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `Speed` | Velocidade para a frente com entrada total. Deve coincidir com a velocidade nativa das animações do conjunto. (cm/s) | 585 | 700 |
| `MinSpeed` | Menor velocidade que as animações desta marcha acompanham. Limite inferior da entrada analógica. (cm/s) | 480 | 590 |
| `Acceleration` | Aceleração ao sair do repouso. cm/s². | 800 | 800 |
| `AccelerationAtSpeed` | Aceleração ao chegar à velocidade da marcha: ninguém acelera igual no começo e no fim. cm/s². | 420 | 400 |
| `BrakingDeceleration` | Frenagem sem entrada, a partir da velocidade desta marcha. Entre duas marchas o valor é interpolado pela velocidade. cm/s². | 950 | 1800 |
| `SlowdownDeceleration` | Frenagem com entrada, quando a velocidade está acima da desejada (passar de corrida para caminhada). cm/s². | 480 | 600 |
| `TurnAcceleration` | Limite da aceleração lateral que as pernas produzem nas curvas. Zero = sem limite, só o atrito. cm/s². | 1100 | 1400 |
| `GroundFriction` | Atrito de chão do CharacterMovement: a rapidez com que a velocidade se alinha à entrada. | 4 | 4 |
| `PivotDeceleration` | Virada em ângulo fechado: quem corre freia, firma o pé e retoma noutra direção. A velocidade vai em linha reta da atual para a pedida, perdendo a primeira e ganhando a segunda nestes ritmos, que devem ser os das animações de virada e de inversão do conjunto. PivotDeceleration zero = sem fase própria, só o atrito. cm/s². | 1500 | 2050 |
| `PivotAcceleration` | Ritmo em que a virada ganha a velocidade nova. Ver PivotDeceleration. cm/s². | 610 | 600 |

### Entrada analógica

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `bEnabled` | Liga a leitura da deflexão da alavanca. | sim | sim |
| `DeadZone` | Abaixo disto a deflexão é ruído. Soma-se à zona morta das Input Actions, então deve ser pequena. | 0,05 | 0,05 |
| `Saturation` | Deflexão que já vale como total. | 0,95 | 0,95 |
| `Exponent` | Curva de resposta: maior que 1 dá mais precisão nas velocidades baixas. | 1,4 | 1,2 |
| `RunEnter` | Resposta em que a caminhada vira corrida. | 0,7 | 0,65 |
| `RunExit` | Resposta em que a corrida volta a ser caminhada. | 0,55 | 0,5 |
| `DownshiftDelay` | Tempo abaixo de RunExit antes de voltar a caminhar. Só vale para descer de marcha; subir e parar são imediatos. (s) | 0,15 | 0,1 |

### Frenagem

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `bMatchStopAnimation` | Ajusta a frenagem à distância que falta na animação de parada escolhida, para o corpo parar onde os pés param. | sim | não |
| `MinMatchScale` | Menor frenagem média do ajuste, em relação à da marcha. | 0,65 | 0,65 |
| `MaxMatchScale` | Maior frenagem média do ajuste, em relação à da marcha. O pico instantâneo pode chegar ao dobro disso. | 1,6 | 1,6 |
| `StepWait` | Se a entrada é solta a menos que isto do apoio de um pé, a parada só começa com ele no chão, e até lá o corpo mantém a velocidade. Sem isso a busca escolhe uma parada curta demais, já perto do fim, e o pé que pousa é arrastado. (s) | 0,05 | 0 |
| `GaitStepSettle` | Entre a caminhada e a corrida, a animação só troca depois que o pé que acabou de pousar, ou que pousa dentro de StepWait, passa este tempo no chão. A velocidade muda na hora. Sem isso, a animação que sai leva o pé apoiado para a frente durante a mistura. (s) | 0,14 | 0 |

**Fase 2.1.** `MinMatchScale` não vale mais em qualquer parada. Quem andou até 15 cm desde o repouso freia com a desaceleração da marcha; dali até 45 cm o mínimo desce aos poucos, e só então chega ao valor da tabela. E, se a animação pede menos da metade desse mínimo, a frenagem volta à da marcha: a parada dela está longe demais para casar. O alongamento depois de um toque curto era a causa da falha do HM_033. Ver [02_FrameRateIndependence.md](../Phase2_1/02_FrameRateIndependence.md).

### Curvas

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `SharpAngleStart` | Ângulo entre entrada e velocidade a partir do qual a curva vira manobra: a velocidade passa a imitar a das animações de virada. (graus) | 50 | 50 |
| `TrajectoryCurvature` | Faz a trajetória prevista acompanhar a curva em vez de sair pela tangente. 0 = original, 1 = giro medido inteiro. | 1 | 1 |

**Fase 2.1.** Duas mudanças que não têm parâmetro aqui:

- Acima da velocidade pedida, o corpo também faz curva. O componente aplica o termo de giro que o CharacterMovement pula nesse caso, com `GroundFriction` e `TurnAcceleration` da marcha a que a velocidade pertence. Vale nos dois perfis.
- No Realistic, cada banco de virada vale numa faixa de velocidade, gravada em `DA_HM_MotionSet_Relaxed`. A tabela das faixas está em [03_PivotAndDirectionReversal.md](../Phase2_1/03_PivotAndDirectionReversal.md). O Responsive continua com os bancos do template.

### Escadas

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `UpSpeedScale` | Fração da velocidade mantida ao subir degraus. | 0,86 | 0,95 |
| `DownSpeedScale` | Fração da velocidade mantida ao descer degraus. | 0,82 | 0,92 |

### Mistura por transição

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `StopBlendTime` | Mistura ao entrar numa parada. | 0,25 | 0,2 |
| `PivotBlendTime` | Mistura ao entrar num pivô. | 0,25 | 0,2 |
| `StartBlendTime` | Mistura ao entrar numa partida. | 0,25 | 0,2 |
| `LoopBlendTime` | Mistura entre ciclos. Zero = a do template. | 0,4 | 0 |

### Inclinação

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `LateralScale` | Fração do ângulo físico nas curvas. | 0,4 | 0,3 |
| `MaxLateral` | Limite nas curvas. (graus) | 12 | 9 |
| `LongitudinalScale` | Fração do ângulo físico ao acelerar e ao frear. | 0,1 | 0,1 |
| `MaxForward` | Limite ao acelerar. (graus) | 2 | 2 |
| `MaxBackward` | Limite ao frear. (graus) | 4 | 3 |
| `Frequency` | Frequência da mola. rad/s. | 8 | 12 |
| `PelvisShare` | Parte da inclinação feita pela pelve, com os pés no lugar; o resto se distribui pela coluna. | 0,35 | 0,35 |
| `PelvisShiftPerDegree` | Deslocamento da pelve para dentro da curva por grau de inclinação. cm. | 0,7 | 0,6 |

### Postura

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `ComfortPitchSlow` | Inclinação do tronco, da pelve ao pescoço, a partir da qual a correção age com o corpo parado. (graus) | 14 | 14 |
| `ComfortPitchFast` | O mesmo, na corrida rápida. (graus) | 24 | 26 |
| `FastSpeed` | Velocidade em que ComfortPitchFast vale por inteiro. (cm/s) | 585 | 700 |
| `ExcessRemoval` | Fração do excesso removida. | 0,6 | 0,6 |
| `MaxCorrection` | Maior correção. (graus) | 18 | 22 |

### Pés

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `bObstacleClearance` | Ergue o pé em balanço que atravessaria um degrau. | sim | sim |
| `SwingClearance` | Folga entre a sola e a quina durante o balanço. (cm) | 4 | 4 |
| `MaxLift` | Maior elevação do pé. (cm) | 28 | 28 |
| `MaxReach` | Quanto a perna pode se esticar para alcançar o degrau de baixo. (cm) | 26 | 26 |
| `StepOutLift` | **Fase 2.1.** Quanto o pé se ergue quando a trava desiste e a animação o leva embora ainda apoiado: vira um passo curto, em vez de raspar no chão. Zero = não erguer. (cm) | 5 | 5 |
| `RaiseFrequency` | Frequência da mola ao erguer o pé. rad/s. | 32 | 36 |
| `LowerFrequency` | Frequência da mola ao baixar o pé. rad/s. | 14 | 16 |

### Pelve

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `MaxDrop` | Quanto a pelve pode baixar para um pé apoiado alcançar o piso. (cm) | 9 | 9 |
| `Frequency` | Frequência da mola. rad/s. | 16 | 18 |
| `WeightShift` | Transferência de peso: deslocamento lateral para o pé apoiado, andando. (cm) | 0,8 | 0 |

### Movimento secundário

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `HipYaw` | Giro extra do quadril acompanhando a passada. (graus) | 1,5 | 0 |
| `ThoraxYaw` | Giro do tórax no sentido contrário. (graus) | 2 | 0 |
| `HeadLead` | Fração do ângulo pedido pela entrada que a cabeça antecipa. | 0,35 | 0,25 |
| `MaxHeadLead` | Limite da antecipação. (graus) | 28 | 24 |
| `ChestLeadShare` | Quanto o tórax acompanha a cabeça na antecipação. | 0,35 | 0,3 |
| `LeadFrequency` | Frequência da mola da antecipação. rad/s. | 8 | 11 |
| `HeadStabilization` | Fração da oscilação da cabeça (arfagem e rolagem) removida, para o olhar ficar estável. | 0,35 | 0,25 |
| `ShoulderFrequency` | Frequência própria dos ombros na inclinação, menor que a do tronco. rad/s. | 6 | 9 |
| `ShoulderLag` | Quanto do atraso dos ombros é aplicado. | 0,5 | 0,35 |

### Respiração

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `Intensity` | Intensidade geral. Zero desliga. | 1 | 1 |
| `RestPeriod` | Duração do ciclo em repouso. (s) | 3,3 | 3,3 |
| `EffortPeriod` | Duração do ciclo no esforço máximo. (s) | 1,5 | 1,5 |
| `RestAngle` | Abertura do tórax em repouso, somada à respiração que a animação já tem. (graus) | 0,4 | 0,3 |
| `EffortAngle` | Abertura do tórax no esforço máximo. (graus) | 3,2 | 2,6 |
| `ClavicleShare` | Elevação das clavículas em relação à abertura do tórax. | 0,8 | 0,8 |
| `BuildUpTime` | Tempo de corrida rápida até quase o esforço máximo. (s) | 14 | 14 |
| `RecoveryTime` | Tempo de descanso até quase zero. (s) | 28 | 24 |

### Repouso

| Parâmetro | O que faz | Realistic | Responsive |
|---|---|---|---|
| `SwayAmplitude` | Balanço lateral contínuo da pelve, com os pés no lugar. (cm) | 0,8 | 0,6 |
| `SwayPeriod` | Período do balanço. (s) | 7 | 7 |
| `HeadDrift` | Deriva lenta da cabeça. (graus) | 1,5 | 1 |
| `BreakMinDelay` | Menor tempo parado antes de uma variação. (s) | 8 | 8 |
| `BreakMaxDelay` | Maior tempo parado antes de uma variação. (s) | 16 | 16 |
| `BreakBlendTime` | Mistura ao entrar e sair da variação. (s) | 0,45 | 0,45 |
| `BreakInterruptTime` | Saída quando o jogador volta a se mover. (s) | 0,18 | 0,12 |

## Ajustes no Animation Blueprint

Propriedades do Animation Blueprint original que o perfil muda enquanto está ativo e devolve ao sair. Os assets da Epic não são tocados.

| Funcionalidade | Nó ou variável | Propriedade | Realistic | Responsive |
|---|---|---|---|---|
| feet | Animation Blueprint | `PlantSettings_Default.SpeedThreshold` | 20.0 | 20.0 |
| feet | Animation Blueprint | `PlantSettings_Default.UnplantRadius` | 40.0 | 40.0 |
| feet | Animation Blueprint | `PlantSettings_Default.ReplantRadiusRatio` | 0.5 | 0.5 |
| feet | Animation Blueprint | `PlantSettings_Stops.SpeedThreshold` | 20.0 | 20.0 |
| feet | Animation Blueprint | `PlantSettings_Stops.UnplantRadius` | 40.0 | 40.0 |
| feet | Animation Blueprint | `PlantSettings_Stops.ReplantRadiusRatio` | 0.5 | 0.5 |
| feet | Animation Blueprint | `InterpolationSettings_Stops.UnplantLinearStiffness` (fase 2.1) | 100.0 | 100.0 |
| feet | `AnimNode_FootPlacement` | `TraceSettings.StartOffset` (fase 2.1) | -50.0 | -50.0 |
| pelvis | `AnimNode_FootPlacement` | `PelvisSettings.LinearStiffness` | 170.0 | 170.0 |
| matching | `AnimNode_MotionMatching` | `PlayRate.Min` | 0.7 | original |

As duas linhas da fase 2.1: a rigidez da mola que devolve o pé solto, nas paradas, era 250, e o pé atravessava 35 cm num tranco; a busca do piso partia de 75 cm acima do pé, e ele subia em mesas ao lado. Ver [03_PivotAndDirectionReversal.md](../Phase2_1/03_PivotAndDirectionReversal.md) e [05_StairsAndGroundAdaptation.md](../Phase2_1/05_StairsAndGroundAdaptation.md).
