# Recomendação para a próxima fase: mãos e preensão

A fase 3 leva a palma até um ponto e mede o contato. A próxima deve fazer a mão se fechar em volta do que tocou, segurar e soltar. Nada daqui foi implementado, e nada aqui é promessa de resultado.

## Em resumo

- **O sistema está pronto para receber a preensão, e não para fazê-la.** Escolher o alvo, posicionar o corpo, alcançar, manter o contato e cancelar já têm estrutura. Dedos, pega e objeto carregado não existem.
- **O maior risco não é o código.** Sem poses de mão, um fechamento calculado tende a parecer uma garra. As poses vêm antes.
- **Começar pequeno.** Um objeto fixo, uma mão, três formas de pega. Depois, um objeto leve preso à mão, sem física.

## O que já serve

| Classe ou função | O que se aproveita |
|---|---|
| `UHMInteractionTargetComponent` | Pontos por objeto, transform com normal e direção dos dedos, regra de mão, reserva, avisos de toque e de fim |
| `UHMInteractionComponent` | Etapas até `Holding`, permanência sem prazo com `bHoldUntilReleased` e `Release`, prioridade, cancelamento em todas as etapas e uma saída única, `Finish` |
| `HumanMotion::Reach::Solve` e `PlanStance` | A postura e o lugar para a mão chegar a uma orientação pedida. Não dependem do que a mão fará depois |
| `UHMReachComponent` | Chegada pela normal, orientação da palma, acompanhamento de alvo em movimento, volta conferida |
| `UHMBodyControlComponent` e `FHMBodyControlArbiter` | Disputa por região, com `LeftHand` e `RightHand` já previstas, transições e devolução |
| `FHMHandContactSetup` | Referencial da palma tirado do esqueleto, sem depender dos eixos do osso |
| `HandlePoseFinalized` | Medida do contato na pose final, e não no que se pediu |
| `UHMReachProfile` | Estilos em asset, gerados por `Tools/Unreal/build_interaction.py` |
| Laboratório e testes | A estação J já tem lata, caixa, copo, puxador e corrimão. O executor mede contato, salto da mão, pés e o que ficou preso no fim |

O esqueleto do personagem tem todos os ossos dos dedos, com metacarpos.

## O que precisa mudar

| Onde | Hoje | O que a preensão pede |
|---|---|---|
| `FHMInteractionPoint` | `Kind` é um rótulo que o sistema não lê. O ponto não diz a forma do objeto | Uma descrição da pega: forma, eixo, tamanho, abertura da mão e por onde ela entra. O ponto simples continua válido |
| `EHMHandContact` | `Palm` ou `Fingertips` | Um contato de pega, em que a referência é o eixo do objeto, e não a superfície |
| `FAnimNode_HMBodyMechanics` | Gira dedos só como soma de rotações pedidas por outro sistema (`BoneRotations`) | Uma etapa própria de mão, depois do braço: uma pose de dedos e quanto cada dedo fecha |
| `FHMReachStatus` e `HandlePoseFinalized` | Um ponto de contato por mão | Distância por dedo e da palma. Um único número não diz se a pega fechou |
| `EHMInteractionState` | Depois de `Holding` vem a volta | Etapas de fechar, prender, levantar, carregar e soltar, cada uma com cancelamento definido |
| `UHMInteractionComponent::Finish` | Toda saída devolve o corpo e solta o ponto | A posse do objeto precisa sobreviver ao fim da interação. É trabalho para um componente próprio, e não para mais estados neste |
| `FHMSpatialQueries` e `FHMReachSweep` | O que está preso ao personagem fica fora de todas as consultas | O volume do objeto carregado entra na varredura contra o mundo. Sem isso, uma caixa atravessa a parede |
| `HMReachSolver.cpp`, `HandMass` | A mão pesa sempre o mesmo | A massa da carga na mão, para o equilíbrio e a escolha da postura |
| `MakeReachPath` e `MakeRetractPath` | A ida e a volta são de mão vazia | Entrada pela abertura da pega e saída que primeiro levanta o objeto do apoio |

### Três detalhes do código que decidem o desenho

**Região da mão.** `RightHand` está contida em `RightArm`. Um segundo pedido `Override` na mão disputaria com o do próprio alcance. Os dedos devem ir no mesmo pedido do braço, como campo novo de `FHMBodyControlTarget`, ou num pedido `Additive`, que só cede a um `Exclusive`.

**Ossos por pose.** A cadeia do nó, `FPoseChain`, guarda até 64 ossos, e o corpo já usa 25. As duas mãos completas são 38, com metacarpos: somam 63. Qualquer osso a mais, pedido por outro sistema, seria ignorado sem aviso. Além disso, `BoneRotations` são giros no referencial do ator, somados à animação, e uma pose de mão é feita de rotações locais. Os dedos pedem um caminho próprio, fora dessa cadeia.

**Mão que segura.** Quem carrega precisa manter o braço com `Override`, em prioridade igual ou maior que `BodyPriority` (20). Assim `MakeHandChoice` já escolhe a outra mão. Com `Exclusive`, o alcance da outra mão perde o tronco.

## Pré-requisitos

| Pré-requisito | Por quê | Situação |
|---|---|---|
| Bateria final da fase 3 | A pega começa onde o toque termina. Um erro de contato vira um dedo dentro do objeto | *Realistic*: 99 de 99 aprovados a 60 quadros por segundo; a 30, a 120 e com quadro variável, 96 de 99, com 3 ressalvas. *Responsive*: 31 de 33, com 1 ressalva (HM_117, braço 5,3 cm dentro de uma caixa) e 1 reprovado (HM_112, mão preferida) |
| Erro de contato conhecido | Define a folga com que os dedos precisam trabalhar | No *Realistic*, média de 0,31 cm. Do maior erro de cada toque, p95 de 0,54 e máximo de 0,57, em 345 toques concluídos em alvo parado. Ângulo de até 4,4°. No *Responsive*, máximo de 0,70 cm em 117 toques, e 4,5° |
| Custo do alcance conhecido | A mão acrescenta trabalho no nó de pose | Com um personagem, não se distingue de zero na *game thread*: 0,00 ms, com intervalo de 95% de −0,28 a 0,20. Com 20, 1,0 ms por quadro no total (0,7 a 1,4). O custo do nó de pose está em [06](06_FullBodyReaching.md#o-que-foi-medido) |
| Poses de mão | Sem elas não há como julgar o fechamento | Não existem. Ver [22_AssetRequirements.md](22_AssetRequirements.md#poses-de-mão) |
| Dados de mão | Eixos, limites e raios dos dedos | Não existem. Ver [22_AssetRequirements.md](22_AssetRequirements.md#dados-de-mão) |
| Alcance agachado validado ou bloqueado | Boa parte dos objetos a pegar está abaixo do joelho | Nunca testado |
| Motivos de recusa que separem mão, corpo e equilíbrio | Com objeto na mão, "obstruído" fica ainda mais ambíguo | Ver [21_KnownLimitations.md](21_KnownLimitations.md#motivos-de-recusa) |
| Disputa com três sistemas | Carregar, alcançar e uma lanterna são três | O teste de `IsFree` cobre toda combinação de dois e um caso de fila. Falta o de três |
| Medida em executável empacotado | Todo número de desempenho é do editor | Dívida desde a fase 2 |

As dívidas da fase 2 em [Phase2/14_NextPhaseRecommendation.md](../Phase2/14_NextPhaseRecommendation.md) que não aparecem aqui continuam abertas, como o controle físico e as animações de escada.

### Decisões do proprietário

| Decisão | Opções | Sugestão |
|---|---|---|
| De onde vêm as poses de mão | Criar em ferramenta 3D, capturar, ou adquirir com licença conferida | Criar: são poucas, paradas, e podem ser publicadas |
| Como o objeto fica na mão | Preso ao osso, ou segurado por restrição física | Preso, no começo |
| O que fazer com objeto pesado | Ignorar, ou mudar a postura | Ignorar até a pega leve estar aprovada |
| Rede | Dentro ou fora | Fora. A posse de um objeto é a parte mais difícil de replicar, e a interação de hoje não replica nada |

## Ordem de trabalho

Cada passo só começa com o anterior aceito.

| Passo | O que se faz | Aceite |
|---|---|---|
| 1. Fechar o que ficou aberto | Agachado, motivos separados, teste de três sistemas, velocidade da plataforma descontada | Os testes novos passam, e HM_087 a HM_119 não pioram |
| 2. Pose de mão, sem objeto | Etapa de dedos no nó de pose. Aberta, plana e indicador | A mão assume a pose ao alcançar e volta à da animação, sem salto. Com a etapa desligada, a pose é a mesma de hoje |
| 3. Toque com a pose certa | `Kind`, ou um campo novo, escolhe a pose: plana na mesa, indicador no botão | Revisão visual aprovada nas estações A e J |
| 4. Descrição da pega | Cilindro, borda e esfera, no ponto do objeto, com desenho no editor | Um objeto novo é descrito sem escrever código |
| 5. Fechar num objeto fixo | Corrimão, puxador e cabo. Mistura entre pose aberta e fechada, com parada por dedo na superfície declarada | Os critérios de dedo da tabela abaixo |
| 6. Prender e soltar | Um objeto leve, em cima da mesa, preso à mão no fechamento. Pousar no mesmo lugar | Os critérios de posse da tabela abaixo |
| 7. Carregar | Andar, virar, parar e alcançar com a outra mão | O objeto não atravessa o corpo nem o cenário nas estações do laboratório |
| 8. Peso | Massa da carga no equilíbrio, e tempo maior | Só depois de o passo 7 estar aprovado |

Os passos 2 e 3 já melhoram o que existe hoje, mesmo que a preensão não siga adiante.

## Critérios de aceitação propostos

Os números abaixo são **proposta**, para discutir antes de começar. Nenhum foi medido nem se sabe se é viável.

| Critério | Proposta |
|---|---|
| Palma em relação ao ponto de pega | Os da fase 3: até 2 cm e até 10° |
| Dedo que deveria encostar | Até 0,5 cm da superfície declarada |
| Dedo dentro do objeto | Até 0,3 cm |
| Limites das articulações | Nenhuma passa do limite, em nenhum quadro |
| Objeto em relação à palma, enquanto preso | Até 0,1 cm de variação |
| Transição ao prender e ao soltar | O objeto não salta mais que 0,5 cm num quadro |
| Cancelar em cada etapa | O objeto fica na mão ou no apoio, nunca no ar sem dono. Nada fica reservado, preso ou pedido no fim |
| Pés | Até 1 cm de deslocamento, como hoje |
| Custo | Um orçamento próprio, decidido antes e medido com o método de [19_Performance.md](19_Performance.md) |
| Regressão | Locomoção e alcance sem piora na mesma bateria e no mesmo relógio |
| Aparência | Revisão visual comparada, com vídeo. Passar nos números não basta |

## Riscos

| Risco | Efeito | O que fazer |
|---|---|---|
| Faltar pose de mão | O fechamento calculado parece uma garra | Não começar o passo 5 sem as poses do cilindro |
| Colisão simples grosseira | O dedo para no ar ou entra na malha: a caixa de colisão de uma caneca não tem alça | Fechar contra a forma declarada na pega, e não contra a colisão |
| Objeto preso fora das consultas | A caixa carregada atravessa o cenário | Levar o volume à varredura no passo 6, e não depois |
| Disputa de regiões | Pega, alcance e outro sistema no mesmo braço dão resultados que ninguém testou | O teste de três sistemas é do passo 1 |
| Cancelamento com objeto na mão | Objeto perdido, duplicado ou com reserva presa | Definir quem é o dono em cada etapa antes de escrever a etapa |
| Estados demais em `UHMInteractionComponent` | Uma classe que conduz, segura e carrega fica difícil de testar | Um componente próprio para a posse |
| Custo por personagem | Os dedos das duas mãos mais que dobram os ossos escritos pelo nó: de 25 para 63 | Só calcular com a mão em uso, e cortar por LOD |
| Escopo | Duas mãos, portas, peso e física puxam uns aos outros | Manter fora o que está na lista abaixo |

## O que fica fora

- Duas mãos no mesmo objeto. O alcance guarda uma solução, um caminho e um pedido de braço; mudar isso é outra fase.
- Portas e gavetas que se abrem, armas, escalada e arremesso.
- Objetos com física na mão, e reação do corpo ao peso ou a colisões.
- Inventário e replicação em rede.

## O que não recomendo agora

- **Gerar a pega por busca ou por simulação.** Sem uma pega simples aprovada, não há com o que comparar.
- **Física dos músculos ou corpo inteiro simulado.** O motivo é o da fase 2: sem animações de reação, o resultado seria pior do que o atual.
- **Trocar o alcance procedural por clipes.** As poses por altura melhoram os extremos, e a correção do alcance continua necessária em cima delas.
- **Migrar para o Mover.** Continua sem mudar o que se vê.
