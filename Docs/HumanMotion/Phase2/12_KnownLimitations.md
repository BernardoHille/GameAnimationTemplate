# Limitações conhecidas da fase 2

As limitações do template e da medição, anteriores a esta fase, continuam em [08_KnownIssues.md](../08_KnownIssues.md).

Este é o registro do fim da fase 2, com os números dela. O que a fase 2.1 mudou está anotado em cada linha como **Fase 2.1**, e o que a fase 3 mudou no controle corporal, como **Fase 3**. As limitações que valem hoje para a locomoção são as daqui, com essas notas, mais as de [Phase2_1/09_KnownLimitations.md](../Phase2_1/09_KnownLimitations.md).

## Movimento

| Limitação | Efeito | Por que ficou assim |
|---|---|---|
| Não há ciclo frontal em pé entre 230 e 319 cm/s | No teclado, essa faixa só é atravessada ao acelerar. Com a alavanca parcial, o Realistic pode ficar nela, usando a corrida de 375 cm/s desacelerada: não é um trote de verdade | Falta animação. Ver [13_AssetRequirements.md](13_AssetRequirements.md) |
| Abaixo de cerca de 140 cm/s a passada só fica mais lenta, não mais curta | A caminhada muito lenta parece câmera lenta | O template não tem *stride warping* nem animação própria |
| A descida de escada tem o passo longo do piso plano | A pelve sobe e desce a cada passo; no último ciclo, foi a única cena em que os revisores preferiram o original | Falta animação de escada. A pelve foi suavizada até onde o contato dos pés permite: ver [11_VisualReview.md](11_VisualReview.md). **Fase 2.1:** a escada foi medida também correndo, em sprint, em diagonal e com paradas; a animação continua faltando. Ver [05](../Phase2_1/05_StairsAndGroundAdaptation.md) |
| Agachado e em *strafe*, os estilos de animação são os do template | O perfil muda velocidades e contato dos pés, mas não a pose | O estilo Relaxed não tem conjunto completo para esses modos |
| As paradas da corrida e do sprint terminam com os joelhos flexionados | O corpo assenta cerca de meio segundo depois de parar | Está nas animações de parada, também no original |
| Uma sequência de viradas fechadas a menos de 1 s uma da outra ainda arrasta um pé por um ou dois quadros | Visível só em câmera lenta | O pé solta a trava a 40 cm; aumentar esse valor esticaria a perna. **Fase 2.1:** depois de solto, o pé é erguido até 5 cm em vez de raspar. A medida em seis alternâncias seguidas é a do HM_062, em [03](../Phase2_1/03_PivotAndDirectionReversal.md) |
| No Realistic, cada toque curto leva de 0,21 a 0,28 s para parar, conforme a taxa de quadros | Tocando a direção várias vezes, com 0,25 s entre um toque e outro, o personagem pode não chegar a parar entre eles. HM_033 passa a 60 quadros por segundo e é reprovado a 30, 90 e 120 | É a frenagem casada com a animação. Na mesma medida, o Responsive leva 0,08 s. **Corrigido na fase 2.1:** depois de um toque curto, a frenagem era alongada de 640 para 416 cm/s², e a parada durava quase a pausa inteira. Agora quem mal saiu do lugar freia com a desaceleração do perfil. A causa e o resultado em cada taxa estão em [02](../Phase2_1/02_FrameRateIndependence.md) |
| No Realistic, virar de uma vez e passar a andar, vindo da corrida, ainda pode arrastar um pé: até 46 cm ao inverter e 64 ao virar 135° | Depende do pé que está no chão. Na média, 7 e 19 cm, contra 11 e 32 do original | A animação de virada andando começa mais devagar do que o corpo vem. **Fase 2.1:** a animação passou a ser escolhida pela velocidade do corpo, e não pela marcha pedida. Entre 90 e 180° ainda falta animação no estilo Relaxed. Ver [03](../Phase2_1/03_PivotAndDirectionReversal.md) |
| No Responsive, trocar de marcha no meio de uma curva fechada arrasta o pé: 30 cm em média, 65 no pior caso | O mesmo acontece no original, com 35 e 64 cm | A espera que resolve isso no Realistic quase não ajuda nas animações Neutral. **Fase 2.1:** o Responsive continua com os bancos do template; nele mudaram a curva acima da velocidade pedida, o pé solto, que agora é erguido, e a mola das paradas. Ver [03](../Phase2_1/03_PivotAndDirectionReversal.md) |
| No Responsive, a descida de escada desliza tanto quanto no original: 23,5 contra 24,1 cm | A meta de redução de 30% só foi atingida no Realistic | A passada do Responsive é a do template, mais longa que o degrau |
| Cinco testes passam do limite no Realistic | No salto do bloco (HM_026) e na saída da rampa (HM_042), o pé anda 3,09 e 3,03 cm por apoio, na mediana; o limite é 3, e o original fica em 2,25 e 2,46. Em HM_038, o p95 do deslizamento é 32,5 cm/s para um limite de 30; o original tem 71,8. No círculo (HM_029), 35,4, contra 124,4 do original. Na sequência longa (HM_050), 30,1 na passada final, contra 59,7 do original | Mantidos como estão: o limite não foi afrouxado. **Fase 2.1:** nenhum ajuste foi feito para HM_026 e HM_042, que agora são comparados também com o original na mesma velocidade. A situação dos cinco está em [06](../Phase2_1/06_RegressionTests.md) |
| Na transposição de obstáculos o personagem é o do template | Nenhuma melhoria ali | Fora do escopo |

## Entrada

- Nenhum controle físico foi usado. A resposta analógica foi testada com deflexões injetadas nas ações de Enhanced Input.
- No teclado não há deflexão parcial: a velocidade muda por marcha, com Ctrl e Shift.

## Execução

- **Rede não foi testada.** O perfil é aplicado em cada máquina e não é replicado. Num jogo em rede, servidor e cliente precisariam do mesmo perfil, ou o servidor corrigiria a posição.
- **Nada foi medido em executável empacotado.** Todos os custos são do editor.
- O nó de pose usa a malha UEFN do template. Outra malha exige um perfil de esqueleto com os nomes dos ossos dela.
- O personagem Mover do template não recebe as melhorias: o componente trabalha com o CharacterMovement.
- **No editor, o Realistic pesa mais com vários personagens**: cerca de 0,2 ms de quadro por figurante, contra 0,05 do Responsive. A causa é uma trava da versão de editor do Motion Matching; ver [10_PerformanceComparison.md](10_PerformanceComparison.md).

## Controle corporal

- Só o braço direito tem um solicitante de demonstração. As outras regiões aceitam pedidos e passam pelos mesmos testes de arbitragem, mas não têm um uso pronto. **Fase 3:** a interação usa os dois braços, o tronco, a pelve e a cabeça. Ver [14](../Phase3/14_BodyControlIntegration.md)
- A mão converge para um ponto; não há dedos, objeto nem recusa de alvo fora de alcance. O braço para na extensão confortável. **Fase 3:** isso vale para a demonstração. A interação avalia o alcance e recusa o que não alcança, mas continua sem dedos e sem pegar objetos. Ver [21](../Phase3/21_KnownLimitations.md)

## Revisão visual

- Os revisores independentes são agentes de IA que comparam quadros parados. Ver os limites do método em [11_VisualReview.md](11_VisualReview.md).
- Nas gravações dos três ciclos, a câmera ficou sem inclinação e a iluminação deixava um resíduo leve atrás dos pés, nos dois personagens. Os vídeos entregues foram regravados sem os dois defeitos; as notas não foram refeitas.
- Vídeos lado a lado são duas gravações sincronizadas pelo comando, não pela posição: as velocidades dos perfis são diferentes.
