# Progresso das fases 2.1 e 3

Documento de acompanhamento, atualizado durante a execução. Os números e as conclusões ficam nos relatórios; aqui fica o que foi feito, o que falta e por que cada caminho foi escolhido.

Situações usadas: `feito`, `em andamento`, `a fazer`, `bloqueado`.

## Ponto de partida (26/12/2026)

- Marca `humanmotion-phase-2-complete` e ramo `feature/humanmotion-spatial-interaction` criados sobre `dc24c5b`. Nada enviado ao repositório remoto.
- Originais conferidos: 3.909 arquivos, nenhum modificado.
- Unreal MCP respondendo; editor no laboratório; nenhuma queda nem ocorrência do Defender desde a fase 2.

### Avaliação inicial

| Tema | Situação encontrada | Decisão |
|---|---|---|
| Executor de testes | Conduz o personagem por Enhanced Input e mede a pose final. Só roda em tempo real. | Ganha um relógio sintético opcional, para separar o efeito do tamanho do quadro do efeito da máquina. |
| HM_033 | *Realistic* passa a 60 fps e falha a 30, 90 e 120. O intervalo do teste (0,25 s) é quase igual ao tempo de parada (0,21 a 0,28 s). | Investigar com o relógio sintético antes de mexer em qualquer coisa. |
| Controle corporal | Árbitro com prioridades, por região, já ligado à pose. | É a única via para o corpo. A fase 3 o amplia; não cria outro sistema de prioridades. |
| Nó de pose | Tronco, cabeça, pés e um efetor de mão, nesta ordem, no pós-processamento. | Ganha deslocamento de pelve, giro repartido do tronco, olhar com limites e trajetória da mão. |
| Movimento | `CharacterMovement` com perfis de locomoção. | A aproximação e os microdeslocamentos passam pela mesma entrada do jogador. Nenhum teleporte. |
| Laboratório | Zonas 6 e 7 vazias de função, gerado por script. | Recebem as estações da fase 3, pelo mesmo script. |

## Fase 2.1

| Item | Situação |
|---|---|
| Relógio sintético no executor (24 a 144 fps, dt variável, quadros longos) | feito |
| Bateria "antes" das correções: HM_001 a HM_050, dois perfis, relógio sintético de 60 fps | feito: 91 aprovados, 7 limitações conhecidas, 2 ressalvas de qualidade |
| Investigação do HM_033 | feito: causa isolada e corrigida. Com quadro de 100 ms em cima da soltura, o *Realistic* ainda falha, e o limite do teste só explica parte disso |
| Frenagem em degraus nas paradas casadas com a animação | feito: descoberta e corrigida; HM_001 a HM_050 sem regressão |
| Configurações com velocidades equivalentes e ablações | medidas na versão final. Ver [Fase 2.1, 01](../Phase2_1/01_BaselineAndMethodology.md) |
| Inversões de 15° a 180° em nove transições (HM_051 a HM_062) | medidas antes e depois. Ver [Fase 2.1, 03](../Phase2_1/03_PivotAndDirectionReversal.md) |
| Microdeslocamentos de 5 a 150 cm (HM_063 a HM_066) | medidos na versão final. Ver [Fase 2.1, 04](../Phase2_1/04_MicroLocomotion.md) |
| Transições, escadas e rampas (HM_067 a HM_086) | medidas antes e depois. Ver [Fase 2.1, 05](../Phase2_1/05_StairsAndGroundAdaptation.md) |
| Validação, relatório e marca | feito: [relatório](../Phase2_1/PHASE_2_1_COMPLETION_REPORT.md) e marca `humanmotion-phase-2-1` |

### HM_033, em resumo

O teste dá toques de 0,15 s com 0,25 s de pausa e pede que o personagem pare em cada pausa. No *Realistic*, falhava a 24, 30, 45 e 90 fps e com quadros irregulares; passava a 60, 75, 120 e 144.

- **Causa.** O Motion Matching escolhia uma animação de parada que termina uma passada inteira. Num toque curto a passada nem começou, mas a frenagem era alongada para acompanhá-la: 416 em vez dos 640 cm/s² do perfil. Qual animação era escolhida dependia da fase do quadro, e daí a dependência da taxa.
- **Correção.** O alongamento passa a valer conforme a parte da primeira passada já dada (de 15 a 45 cm desde o repouso). A inércia declarada não mudou.
- **Depois.** Passa em todas as taxas de 24 a 144 fps, com quadros variáveis e com quadros longos de 50 ms, nos dois perfis. O tempo até parar é o da conta v/a: 0,16 a 0,21 s.
- **O que resta.** Com um quadro de 100 ms sobre a soltura, o comando dura mais que o pedido e o personagem solta a 155 cm/s: precisaria de 0,24 s e a pausa deixa 0,18 s. HM_066, com pausa de 1 s, cobre esse caso sem mexer no critério original.

## Fase 3

| Item | Situação |
|---|---|
| Contratos: tipos, perfil, avaliador, trajetória, seleção, posicionamento, consultas | feito |
| Alvos e registro | feito |
| Trajetória da mão | feito |
| Percepção | feito, com testes num mundo real; revista: sete defeitos medidos e corrigidos |
| Avaliador de alcance de corpo inteiro | feito |
| Seleção e posicionamento | feito |
| Pose: pelve, tronco, olhar, mão | feito |
| Estados, eventos e cancelamento | feito, testado em todas as etapas |
| Laboratório: estações A a J | feito |
| Controles, HUD e debug | feito; visto em jogo |
| Testes funcionais da interação (HM_087 a HM_119) | da primeira bateria, 9 de 32 aprovados, à décima segunda, 32 de 33 e uma ressalva. Na versão final, *Realistic* 99 de 99 e *Responsive* 31 de 33. Ver [18](18_AutomatedTests.md) |
| Revisão visual | quatro ciclos e a conferência do que mudou depois. Ver [20](20_VisualReview.md) |
| Desempenho | medido na versão final. Ver [19](19_Performance.md) |
| Jogo empacotado | feito: *Development* para Win64, aberto no laboratório e conduzido por teclado |
| Documentação | feito |
| Vídeos e pacote | feito: 22 vídeos, a demonstração e o pacote de revisão |

### Primeiros toques em jogo

Mesa a 15 cm da borda, dez alturas e oito direções. Erro de contato médio de 0,31 cm e máximo de 0,58 cm na pose final; 0,30 cm são a folga da pele, de propósito. Defeitos achados e corrigidos no caminho:

- O alinhamento exigia corpo e cápsula na mesma direção. O template mantém o corpo parado torcido até certo ângulo, então a espera nunca terminava. Agora basta o corpo parar de girar.
- Um alvo parado era dado como "movido" quando o corpo, ainda assentando, tornava a conta inalcançável por pouco.
- A cabeça podia encostar no cenário ao se inclinar. Agora ela é conferida, e a posição é trocada.

### Primeira bateria do alcance: o que falhou e por quê

HM_087 a HM_118, *Realistic*, relógio sintético de 60 fps. Em todos os toques o erro de contato médio ficou em cerca de 0,31 cm e o máximo em 0,81 cm. As falhas vieram de outra parte:

| Defeito | Causa | Correção |
|---|---|---|
| Pés andam de 7 a 37 cm durante o alcance (limite de 1 cm) | O alcance começava com o corpo ainda assentando os pés | Só começa com os dois tornozelos parados |
| Cotovelo gira a até 6.500 graus/s com o tronco muito inclinado | O ombro ultrapassa a mão; a mão passa pela direção pedida ao cotovelo e a dobra troca de lado | A dobra gira sempre pelo mesmo lado, contada a partir de trás e de fora do corpo; a curva da mão deixa de crescer em alcances longos |
| Alvo vizinho escolhido no lugar do da frente | A câmera fica sobre o ombro: o centro da tela passa ao lado do corpo | Vale o maior dos desvios, visto da câmera ou do corpo |
| Vão de 76 cm recusado sem procurar | Recusadas duas posições, uma de cada lado, o planejador dava o meio por perdido | A linha reta até o alvo só responde pelo que se viu nela |
| Alvo que foge é perseguido com o tronco | Um contador era zerado a cada mudança do alvo | Contagem própria para a fuga; a mão perde a velocidade e volta |
| Alcance interrompido por obstáculo que o plano não viu | A conferência durante o movimento cortava a curva em outros pontos | Mesmos pontos sempre, com folga um pouco menor |
| Pedido feito enquanto se anda era cancelado no quadro seguinte | O pedido chegava antes da leitura da entrada do jogador | A entrada do quadro anterior também conta: espera parar |
| Velocidade máxima "não devolvida" junto da estante | Não era vazamento: as tábuas baixas são lidas como degraus e o fator de escada age | O teste separa o efeito do piso |

### Segunda bateria do alcance

23 de 32 aprovados. As nove falhas eram de três partes, e nenhuma de precisão do contato:

| Defeito | Causa | Correção |
|---|---|---|
| Pé gira 4,9 cm em volta da ponta no meio do alcance | O corpo ainda trocava da animação de virada para a de repouso | Durante o alcance, a sola fica onde pousou. Só é solta com entrada do jogador, virada, piso que se move ou pose longe demais |
| Cotovelo gira a até 5.000 graus/s com a mão perto do ombro | A dobra era guardada como direção no espaço; com o braço muito dobrado, um pequeno passo da mão a invertia | A dobra passa a ser um ângulo em volta da linha ombro-mão, medido a partir do lugar natural. Em bancada, o maior passo do cotovelo cai de 7,8 para 0,7 cm |
| Mão salta ao pular com ela no objeto | O cancelamento vinha um quadro depois do pulo: o corpo subia e a mão ficava | O pulo pedido é visto no mesmo quadro; no recolhimento a mão acompanha o ombro, e não o chão do corpo |

Rodando de novo só as nove: 091, 093, 103, 110, 114 e 115 aprovados.

HM_118 revelou um defeito que vem do template: o pé esquerdo subia na mesa ao lado, a 80 cm do chão. A busca do piso parte de 75 cm acima do pé e aceita qualquer tampo abaixo disso, embora o personagem só suba degraus de até 45 cm. Nos perfis *Realistic* e *Responsive* ela passa a partir de 50 cm.

### Da terceira bateria em diante

| Defeito | Causa | Correção |
|---|---|---|
| Cotovelo em asa em quase toda aproximação | O caminho que passa por cima de uma borda era o único, com ou sem borda | Caminho natural, que sobe enquanto avança; o outro só quando a conferência do mundo o exige |
| Braço dentro da borda da mesa no alvo a 45 cm (6,6 cm; limite de 2) | O tronco levava a mão em repouso para baixo, e o caminho conferido não contava com isso | O deslocamento é compensado depois do primeiro quarto do caminho |
| Mão que dá a volta por trás do corpo até a prateleira | O recuo que abre lugar para os dedos valia também para alvos à altura do ombro | O recuo desaparece perto dessa altura, e a mão passa à frente do ombro |
| Cabeça e mão que trocam de lado num quadro | O giro mais curto muda de lado ao passar de meia volta | O giro continua pelo mesmo lado, e todo teste de toque mede a velocidade dele |
| Corpo atravessa o pedestal para tocar um alvo às costas | A posição escolhida ficava do outro lado, e nem todo suporte tem colisão | Um trajeto que passa por onde o alvo está é recusado |
| Pé flutua, parado na beira de um degrau | O pé só baixava 10 cm | 26 cm |
| Joelho alto diante da estante | A tábua de baixo era lida como degrau | Um desnível de mais de 26 cm com vão embaixo é uma tábua |
| Mão raspa no pedestal ao voltar (3,3 cm; limite de 2) | O tronco se ergue depois da mão | A volta é conferida 4 cm mais baixa; a ida é a segunda opção, porque não ergue o cotovelo |
| Tornozelo dobrado além do possível ao se agachar | O pé ficava inteiro no chão, por mais que o joelho avançasse | O calcanhar sobe quando a dobra passa de 38°, e a bola do pé fica no lugar |
| O pé atravessa o bloco ou entra na parede ao parar | A busca do piso parte de cima e não vê uma parede alta | Um traço na altura da ponta encurta o passo até a primeira face |

As duas últimas vieram do terceiro ciclo da revisão visual, e não dos testes, que já estavam todos aprovados.

### Depois da bateria completa

Com 99 de 99 aprovados no alcance, revisores que não conheciam o código viram as cenas de novo e acharam quatro defeitos que nenhum critério media. Cada correção obrigou a repetir a bateria inteira.

| Defeito | Causa | Correção |
|---|---|---|
| Joelho trava reto ao descer a escada | O pé procurava o degrau de baixo até o fim do curso da perna | A descida desacelera perto da perna reta, e a pelve cede antes |
| Cotovelo sobe até o ombro ao soltar o corrimão | O recuo da mão a levava para trás do ombro, onde o cotovelo só cabe levantado | Volta por cima da borda sem recuar, à frente do ombro |
| Braço se abre para o lado ao soltar um alvo perto do corpo | A mão desviava do ombro para o lado | Na volta, o desvio é para a frente |
| Parado na escada, o pé salta e volta ao mesmo degrau | A trava do template prende o pé na altura do corpo, e a correção vinha com atraso | A elevação cede no mesmo quadro |

## Decisões

1. **Contas separadas do motor.** Alcance, trajetória, seleção e posicionamento são funções puras, testadas fora do editor. O que depende do mundo recebe orçamento de consultas.
2. **Uma interface a menos.** Os alvos são um componente com vários pontos, sem uma interface paralela: todo objeto já pode recebê-lo, em C++ ou Blueprint.
3. **O tronco é girado pela mesma repartição na conta e na pose**, para o ombro previsto ser o ombro que a pose terá.
4. **Parada casada só depois de haver passada.** Vale para o personagem inteiro, e não só para o teste que revelou o problema.
5. **A raiz da animação é lida numa janela de um quadro dela.** As animações têm 30 quadros por segundo; lida a 60, a velocidade da raiz anda em degraus, e a cápsula os copiava.
6. **Os testes começam com o corpo alinhado à cápsula.** Um teleporte não desfaz a torção que o template guarda entre os dois; sem isso, um teste herdava a pose do anterior. Vale para todos os testes da versão final, e está dito nos relatórios.
