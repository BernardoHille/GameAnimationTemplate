# Animações, poses e dados que faltam para alcançar melhor

O alcance desta fase é todo procedural: nenhum clipe foi feito para ele. Esta página diz que material melhoraria o resultado, para que serve cada peça, como precisa ser entregue e o que o sistema faz hoje sem ela.

Nada foi comprado, baixado, importado nem criado. A lista de locomoção da fase 2 continua valendo, com a ordem dela, em [Phase2/13_AssetRequirements.md](../Phase2/13_AssetRequirements.md). Aqui entra o que a interação acrescenta.

## O que o template já tem

Do levantamento da fase 2, sobre as 1.879 sequências do template:

| Item | Situação |
|---|---|
| Giros parados de 45, 90, 135 e 180° | Existem, para os dois lados, nos estilos Neutral e Relaxed |
| Viradas em movimento, estilo Relaxed | Só 90 e 180° |
| Passos curtos a partir do repouso | 12 clipes `Avoidance`, estilo Neutral, sem uso: 60 cm em 8 direções e 100 cm em 4, com um só pé por direção |
| Agachado | Conjunto Neutral com repouso. No Relaxed, partidas, laços e paradas a 165 cm/s, sem repouso próprio |
| Escada | Nada |
| Alcance com a mão | Só durante quedas |
| Pegar, segurar, soltar | Nada |
| Poses de mão | Nenhuma para o esqueleto do personagem. Os rigs de outros esqueletos trazem sequências curtas de punho, junto com as de cotovelo, joelho e ombro. Pelo conjunto, são correções de deformação, e não pegas; o conteúdo não foi examinado |
| Ossos dos dedos | O esqueleto tem todos, com metacarpos |

## Requisitos comuns

Valem para todo clipe de corpo inteiro. São os mesmos da fase 2, com o que a interação exige a mais.

| Requisito | Valor | Por quê |
|---|---|---|
| Esqueleto | UEFN Mannequin, o do personagem do template | O Pose Search compara poses do mesmo esqueleto |
| Taxa | 30 quadros por segundo ou mais. 60 nos passos de até 30 cm | Num passo de 0,4 s, a 30 há só 12 quadros. A recomendação de 60 é julgamento, e não medida |
| Raiz | Com movimento, no plano, sem corte. O deslocamento da raiz é o do corpo | O Motion Matching procura a trajetória pela raiz |
| `contact_l`, `contact_r` | De 0 a 1 no asset. Exatamente 1 durante todo o apoio | A trava do pé só age com contato acima de 0,99. O Animation Blueprint transforma a curva em `(1 - contato) * 100` ao rodar: o clipe não deve vir assim |
| `movedata_speed`, `enable_warping` | Como nos clipes de locomoção do template | Os clipes de deslocamento do template as trazem. Um novo sem elas ficaria diferente dos vizinhos |
| `Phase` | Nos clipes do estilo Relaxed | O estilo a usa para casar as passadas |
| Começo e fim | Exatamente na pose de repouso do estilo, com os pés nos mesmos lugares | É a diferença entre as duas poses que arrasta o pé hoje |
| Pés | As duas versões: começando com o esquerdo e com o direito | O comando chega com qualquer um dos pés no chão. A mesma virada de 120°, andando, arrasta 3 cm à direita e 55 à esquerda, com clipes diferentes (HM_052) |
| Estilo | Relaxed para o perfil *Realistic*, Neutral para o *Responsive* | Os dois têm a abertura dos pés diferente. Misturar clipe a clipe aparece |
| Nome | `M_<Estilo>_<Marcha>_<Ação>_<Direção>_<Pé>` | O script e os bancos escolhem pelo nome |

As poses de mão têm requisitos próprios, mais abaixo.

## Resumo e prioridade

| Prioridade | Item | O que melhora |
|---|---|---|
| Alta | [Passos de ajuste de 10 a 30 cm](#passos-de-ajuste) | O fim de quase toda aproximação |
| Alta, para a próxima fase | [Poses de mão](#poses-de-mão) e [dados de mão](#dados-de-mão) | Sem elas não há preensão convincente |
| Alta | [Descida e subida de escada](#escada) | A cena em que o original ainda foi preferido |
| Média | [Alcance baixo com agachamento](#alcance-baixo) | Alvos abaixo do joelho |
| Média | [Viradas de 45 e 135°, e viradas com redução de marcha](#viradas) | Chegar ao alvo vindo de outra direção |
| Média | [Pegar e soltar](#pegar-e-soltar) | A próxima fase, com objetos de verdade |
| Baixa | [Alcance alto](#alcance-alto) | Alvos acima da cabeça |
| Baixa | [Correção da saída correndo para trás](#saída-correndo-para-trás) | Um caso só |

A fase 2 pôs a caminhada lenta e a escada na frente dos passos de ajuste, e para a locomoção isso não muda. Para a interação os passos sobem, porque o personagem para diante de um objeto muito mais vezes do que desce uma escada.

## Passos de ajuste

| | |
|---|---|
| Para que serve | Pôr o corpo no lugar escolhido pelo planejador, com os pés terminando onde o repouso os quer |
| Formato | Clipes únicos, não laços. Distâncias de 10, 20 e 30 cm, em 8 direções, com o corpo sempre voltado para a frente. Cada um com o pé esquerdo e com o direito: 48 por estilo. Se for preciso escolher, frente, trás e lados, a 20 cm: 8 |
| Esqueleto | UEFN Mannequin |
| Técnica | Raiz com o deslocamento exato. Contato em 1 no pé de apoio, 0 no que viaja. O segundo pé se junta ao primeiro no fim. De 0,4 a 0,8 s, por estimativa |
| Complemento útil | O mesmo passo com giro de 45 e 90°, para quem precisa andar e virar ao mesmo tempo |
| O que o sistema faz hoje | Até 7 cm a cápsula não anda. De 7 a 60 cm o corpo vai de lado ou de costas sem virar, com as animações de caminhada do template. Ao parar, o pé é erguido e levado até a pose de repouso (`StepOutLift`), ou desliza devagar se faltar pouco |
| Medida de hoje | HM_063, *Realistic*, de 10 a 50 cm, à frente e atrás. O pior apoio com a sola no chão vai de 8,4 a 11,4 cm nos oito pedidos; o maior é a 30 cm à frente. Contando o pé erguido, chega a 36,4 |

Os clipes `Avoidance` de 60 cm podem ser um começo, encurtados, no estilo Neutral. Isso não foi tentado. São do repouso e em todas as direções, mas têm um pé só por direção, e um passo reduzido a um terço pode perder a transferência de peso.

## Viradas

A lista completa, com quantidades, está em [Phase2_1/03_PivotAndDirectionReversal.md](../Phase2_1/03_PivotAndDirectionReversal.md). Continua valendo:

| Ordem | Clipes | Quantidade |
|---|---|---:|
| 1 | Virada de 135°, Relaxed: caminhada, corrida e *sprint*; dois lados; dois pés | 12 |
| 2 | Virada com redução de marcha, a 90, 135 e 180° | 24 |
| 3 | Virada de 135° do *sprint*, Neutral | 4 |
| 4 | Virada de 45°, Relaxed | 12 |

| | |
|---|---|
| Para que serve | Mudar de direção em movimento com o pé certo no chão, inclusive ao começar uma aproximação |
| Formato | Clipes únicos. Entrada e saída na velocidade da marcha, com ao menos meia passada antes e depois da virada |
| Esqueleto | UEFN Mannequin |
| Técnica | Raiz que gira e anda de verdade. O pé de apoio com contato 1 do instante em que planta até o corpo ter virado |
| O que o sistema faz hoje | Escolhe o banco pela velocidade do corpo, trava o pé enquanto pode e depois o ergue num passo curto. Entre 90 e 180° toca um clipe cortado ou esticado |
| Medida de hoje | HM_051 a HM_061, *Realistic*, arrasto por apoio: média de 2,9 cm, p95 de 8,4 e pior de 78,5. Só com a sola no chão: 2,0, 4,1 e 37,8. A meta, em cada situação, é 3, 6 e 10. No conjunto, só a média a cumpre; com a sola no chão, a média e o p95 |

Os giros **parados** de 45, 90, 135 e 180° já existem e bastam. Não é preciso refazê-los.

## Saída correndo para trás

| | |
|---|---|
| Para que serve | Trocar o clipe `M_Relaxed_Run_Reface_Start_180_L_Rfoot`, em que o pé esquerdo desliza. Aparece ao sair correndo de um toque, para o lado oposto |
| Formato | Um clipe único, igual ao original em duração e trajetória |
| Esqueleto | UEFN Mannequin |
| Técnica | O pé esquerdo com contato 1 e parado no mundo até sair do chão |
| O que o sistema faz hoje | Toca o clipe como está. Ele fica num banco da Epic, que não é editado: tirá-lo da busca pediria um banco próprio, e isso não foi tentado |
| Medida de hoje | HM_105, *Realistic*, pé esquerdo. Com o clipe tocando, p95 de 34,4 cm/s e pico de 47,1. No teste inteiro, p95 de 20,7, dentro do limite de 30: o critério não acusa o clipe |

O clipe é da Epic e não pode ser modificado nem publicado corrigido. A correção é um clipe novo.

## Escada

| | |
|---|---|
| Para que serve | Subir e descer com um pé por degrau, com o joelho recebendo o peso |
| Formato | Laço de subida e de descida, mais partida e parada, nas duas pernas. Primeiro a descida andando, depois a subida andando, a descida correndo e a parada com um pé em cada nível |
| Esqueleto | UEFN Mannequin |
| Técnica | Degrau de 18 cm, o da escada que a maioria dos testes usa (`Stairs18`). Contato 1 no pé inteiro. Falta decidir se a raiz sobe com o corpo ou fica no plano: depende de como o Pose Search vai comparar a trajetória com a cápsula |
| Alternativa mínima | Duas poses de descida: o apoio do pé da frente com o joelho flexionado, e a passagem com o peso ainda atrás |
| O que o sistema faz hoje | Usa a passada do piso plano, corrige o pé e a pelve por cima e reduz a velocidade na escada |
| Detalhes | [Phase2_1/05_StairsAndGroundAdaptation.md](../Phase2_1/05_StairsAndGroundAdaptation.md) |

## Alcance baixo

| | |
|---|---|
| Para que serve | Alcançar do joelho ao chão com um agachamento natural: pés que se abrem, calcanhar que sobe, mão livre no joelho |
| Formato | Poses paradas, ou clipes de ida e volta de 0,8 a 1,5 s. Uma por altura (10, 30, 50 e 70 cm) e direção (frente, 45° para cada lado), com a mão direita. A esquerda pode ser espelhada |
| Variante | Um joelho no chão, para 0 a 20 cm |
| Esqueleto | UEFN Mannequin |
| Técnica | Raiz parada, ou com o pequeno passo que abre os pés. Contato conforme cada pé: com o calcanhar no ar, o contato é da ponta. Palma no ponto exato, para a correção por cinemática ser pequena. Começa e termina no repouso do estilo |
| O que o sistema faz hoje | Desce a pelve até 56% da perna, inclina o tronco até 62° e mantém a bola dos pés no lugar. O calcanhar sobe quando a canela passa de 38° sobre o pé |
| O que precisa no código | **Hoje não há por onde usar estas poses.** `UHMMotionSet` só tem situações de locomoção, e o alcance não toca clipe nenhum. Seria preciso escolher a pose pela altura e pela direção, misturá-la por região e deixar `UHMReachComponent` corrigir o que falta |

## Alcance alto

| | |
|---|---|
| Para que serve | Alcançar acima da cabeça na ponta dos pés, com o ombro solto e o tronco esticado |
| Formato | Poses paradas a 180, 200 e 220 cm, à frente e a 45° |
| Esqueleto | UEFN Mannequin |
| Técnica | Calcanhares fora do chão, com o contato na ponta. Demais requisitos como no alcance baixo |
| O que o sistema faz hoje | Usa ombro, clavícula e tronco, com os calcanhares no chão. Acima disso, recusa |
| O que precisa no código | O mesmo do alcance baixo, e uma altura de calcanhar no avaliador |

## Poses de mão

Uma pose de mão é um quadro só, com a rotação de cada osso de dedo. Não tem movimento de corpo.

| Pose | Uso | Prioridade |
|---|---|---|
| Aberta e relaxada | Repouso e transporte da mão até o alvo | Alta |
| Aberta e plana | Tocar mesa, parede, porta | Alta |
| Indicador estendido | Botão, interruptor | Alta |
| Cilindro, em três diâmetros: 3, 5 e 8 cm | Corrimão, cabo, garrafa, copo | Alta |
| Pinça, polegar e indicador | Objetos de até 2 cm | Média |
| Gancho | Alça, puxador de gaveta | Média |
| Palma por baixo | Caixa, bandeja | Baixa |

| Requisito | Valor |
|---|---|
| Formato | Sequência de um quadro por pose, ou uma sequência com uma pose por quadro e a lista dos nomes |
| Esqueleto | UEFN Mannequin, só os ossos dos dedos e do polegar das duas mãos |
| Raiz, corpo e punho | Na pose de referência. São ignorados: quem orienta o punho é o alcance |
| Espaço | Rotação local de cada osso, em relação ao osso de cima |
| Curvas | Nenhuma. As de contato são dos pés |
| Mãos | Direita e esquerda, ou só a direita com os eixos conferidos para espelhar |
| Extremos | Cada pose de preensão em duas versões, aberta e fechada, para o fechamento ser uma mistura entre elas |

**O que o sistema faz hoje:** nada nos dedos. Eles ficam como a animação de repouso os deixou, e a palma ou a ponta dos dedos encosta por um ponto fixo.

## Dados de mão

Além das poses, a preensão precisa de números que hoje não existem no projeto.

| Dado | Para que serve | Como obter |
|---|---|---|
| Ossos de cada dedo, do nó à ponta | Saber o que girar | Lista de nomes, conferida no esqueleto |
| Eixo de flexão de cada articulação | Fechar o dedo no plano certo | Medido na pose de referência |
| Limites de flexão e de abertura | Não dobrar além do possível | Tabela de anatomia, com a fonte citada |
| Raio de cada falange | Parar na pele, e não no osso | Medido na malha do personagem |
| Centro e eixo da palma ao segurar | Alinhar com o eixo do objeto | Medido com a pose de cilindro |

Hoje `FHMHandContactSetup` guarda quatro nomes de ossos e dois deslocamentos: da mão à palma e da mão à ponta dos dedos. São o começo dessa tabela.

Do lado do objeto, falta a descrição da pega: forma (cilindro, esfera, borda, plano), eixo, tamanho e por onde a mão pode entrar. Isso é dado do ponto, e não animação. O caminho está em [23_NextPhaseRecommendation.md](23_NextPhaseRecommendation.md).

## Pegar e soltar

| | |
|---|---|
| Para que serve | O momento em que o objeto passa a ter peso: a antecipação, o tranco no ombro e a volta com o braço carregado |
| Formato | Clipes curtos, de 0,5 a 1,2 s, da mão já em contato até a postura de carregar. Depois, uma pose de carregar com uma mão e outra com as duas. Pesos leve e médio |
| Esqueleto | UEFN Mannequin, com os dedos |
| Técnica | Raiz parada, contato 1 nos dois pés. Uma marca de tempo no instante em que o objeto sai do apoio |
| O que o sistema faz hoje | Toca e recolhe. Não prende nada à mão |
| Quando produzir | Depois que a pega estática funcionar com as poses de mão. Antes disso não há como julgar o clipe |

## O que não falta

- **Um clipe de alcance para cada altura entre 75 e 150 cm.** É a faixa em que HM_088 e HM_089 exigem o toque com a pose procedural. O ganho maior estaria nos extremos.
- **Giros parados.** Existem nos dois estilos.
- **Animação de olhar.** O giro da cabeça e do pescoço é procedural e tem limites próprios.

## Como entra no projeto

1. O clipe vai para `/HumanMotionGASP`, porque usa o esqueleto do template. O núcleo, `/HumanMotion`, não o conhece.
2. Entra num banco próprio de Pose Search. Os bancos da Epic não são editados.
3. O banco é ligado a uma situação de `UHMMotionSet` pelo script `Tools/Unreal/build_locomotion.py`. Uma mudança feita à mão no asset se perde na próxima execução.
4. Os testes da situação afetada rodam antes e depois, com o mesmo relógio.

O repositório é público. A origem e a licença de cada clipe precisam ser conferidas pelo proprietário antes de qualquer inclusão, e um clipe derivado de um da Epic não pode ser publicado.
