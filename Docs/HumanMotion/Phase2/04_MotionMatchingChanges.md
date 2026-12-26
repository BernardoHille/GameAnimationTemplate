# Motion Matching: investigação e mudanças

Nenhum banco, schema ou Chooser da Epic foi editado. As mudanças ficam no Animation Blueprint filho, `ABP_HM_Character`, e no conjunto `DA_HM_MotionSet_Relaxed`, que só referencia bancos existentes.

## O que foi investigado

| Pergunta | Resposta |
|---|---|
| Quais bancos o personagem usa? | Só os Dense, do estilo Neutral: 718 sequências distintas |
| O que há sem uso? | Um estilo Relaxed completo, em bancos próprios que só o personagem Mover usa |
| Os schemas do Relaxed funcionam no nó do CMC? | Sim, confirmado em jogo. O histórico de pose do template já coleta tudo que eles pedem |
| Qual é o tempo de mistura? | 0,5 s no chão para qualquer transição. A frenagem da corrida dura 0,25 s: a pose de freio só ficava completa depois de o corpo parar |
| O que o nó deixa ajustar por transição? | O tempo de mistura, só entre a busca e a mistura. A taxa de reprodução fica entre 0,85 e 1,15 |
| Por que a curva contínua fica de lado? | A trajetória prevista sai pela tangente, a raiz aponta para fora da velocidade e a busca escolhe um ciclo diagonal de *strafe* |

## O que mudou

### 1. Estilo por perfil

`UHMMotionSet` diz quais bancos entram na busca conforme situação, marcha e velocidade. As linhas espelham as regras do Chooser que a Epic fez para o personagem Mover. Duas diferenças:

- As faixas de velocidade das paradas **se sobrepõem** nas fronteiras. Quem decide ali é o custo da busca. A parada de corrida só entra acima de 215 cm/s: na velocidade de caminhada o pé de apoio dela está bem mais à frente, e o HM_027 arrastava 36 cm.
- A transição de marcha só entra na busca no quadro em que a marcha muda. Disponível o tempo todo, ela concorria com partidas e curvas e entrava com o pé errado no chão.

O conjunto vale para o corpo **orientado pelo movimento**. Seguindo a câmera (*strafe*), o personagem continua com os bancos Neutral do template: o Relaxed tem ciclos diagonais, mas não tem partidas, paradas nem inversões diagonais. Com ele, o deslizamento grave do HM_014 subiu de 26 cm no original para 130 a 181 cm.

Sem linha para a situação, o Animation Blueprint usa o Chooser original. É o caso também do agachamento.

### 2. Mistura por transição

`UHMMotionMatchingLibrary::ApplyBlendTuning` classifica o banco escolhido (parada, pivô, partida ou ciclo) e troca o tempo de mistura. Os valores estão no perfil.

### 3. Trajetória encurvada

`BendTrajectory` gira o futuro previsto pelo giro medido da velocidade, limitado a 90°. O passado não muda, e viradas bruscas ficam de fora. A posição atual serve de âncora e também não muda: no quadro seguinte a engine a guarda como passado, e girá-la contaminaria o histórico. A curvatura entra aos poucos entre 60% e 95% da velocidade pedida: durante a arrancada, ela parecia uma mudança de rumo e a busca trocava de animação de partida três vezes em 0,4 s.

### 4. Etiquetas completas

O template usa as etiquetas `Stops` e `Pivots` dos bancos para escolher a trava dos pés e bloquear partidas. Os bancos de parada do Relaxed não as têm. `CompleteTags` acrescenta a etiqueta pela situação, sem alterar o banco.

### 5. Uma escolha por virada

A virada fica com a primeira animação escolhida enquanto o pedido é o mesmo. O componente suspende a busca (`bShouldSearch`) e a devolve no mesmo quadro quando a entrada é solta, a marcha muda, o rumo pedido gira mais de 30° ou a virada termina. A resposta não atrasa: quem espera é a busca, não o jogador.

Sem busca, a engine congela a taxa de reprodução na estimativa do primeiro quadro. Durante a virada o componente a substitui pela razão entre o que falta à animação e o que falta à cápsula para retomar a velocidade de cruzeiro, entre 0,85 e 1,35. As duas terminam juntas mesmo quando a virada começa no meio de outra.

A cápsula também imita a velocidade da animação de virada. No Relaxed basta uma linha reta entre a velocidade antiga e a nova. As viradas de 135° do Neutral quase param (cerca de 50 cm/s), e na linha reta a cápsula só cairia a 191: o pé de apoio era arrastado 67 cm. O perfil Responsive usa `PivotDepth` = 0,75 para passar perto da parada, sem alongar a virada.

Quando a busca volta por causa de um comando novo, ela recomeça do zero (`HM_RestartSearch`). Sem isso a engine descartava o pedido de interrupção feito enquanto a busca estava suspensa, e a pose antiga seguia até terminar.

No perfil Responsive, os giros da caminhada vêm de um banco do template sem a etiqueta `Pivots`. O perfil o declara em `PivotDatabases`, só para que a virada seja reconhecida; o tempo de mistura desse banco continua o do template.

### 6. Troca de estilo parado

Em repouso, o template não interrompe a animação quando os bancos mudam. Trocar de perfil parado deixava a pose do estilo anterior até o primeiro passo. `HM_RestartSearch` pede uma busca nova quando o conjunto muda. O mesmo pedido devolve uma busca que estava suspensa (seções 5, 7 e 8).

### 7. A parada espera o pé

Soltar a entrada nos últimos centésimos antes de o pé pousar fazia a busca escolher uma parada curta, com o pé já embaixo do corpo, e o pé que pousava arrastava de 22 a 27 cm. O perfil Realistic (`StepWait` = 0,05 s) espera esse apoio: o ciclo continua e o corpo mantém a velocidade até o pé tocar o chão, e então a busca acha a parada inteira. O atraso só existe nessa janela e não passa de 0,05 s em velocidade normal. Um comando novo cancela a espera.

Esperar mais e já frear durante a espera foi testado e piorou: com a cápsula mais lenta, a busca volta a escolher a parada curta.

### 8. A troca de marcha espera o pé

Entre a caminhada e a corrida acontecia algo parecido: quando a marcha mudava logo depois de um pé pousar, a animação que saía o levava para a frente durante a mistura, com a que entrava já o dando por apoiado. O perfil Realistic (`GaitStepSettle` = 0,14 s) só troca a animação depois que esse pé passa 0,14 s no chão. **A velocidade muda na hora**; o ciclo antigo acompanha a cápsula pela taxa de reprodução. A espera dura no máximo 0,19 s, e soltar a entrada a cancela. Ela não prende uma animação de parada nem de virada.

Arrasto por troca, em cm, com o instante da troca variado ao longo da passada:

| Troca | Sem espera, média e pior | 0,08 s | 0,14 s | Trocas por coluna |
|---|---:|---:|---:|---:|
| Corrida para caminhada, em linha reta | 10,0 e 38,0 | 2,7 e 8,6 | 0,6 e 3,9 | 12 |
| Corrida para caminhada, em curva de 90° por segundo | 6,4 e 37,8 | 1,5 e 5,5 | 1,0 e 3,3 | 12 |
| Caminhada para corrida | 4,7 e 27,0 | 3,4 e 11,4 | 2,0 e 3,5 | 12 |

Na compilação final, com 12 trocas de cada, a espera de 0,14 s deu 1,0 e 2,4 cm, 1,1 e 4,0 cm, e 1,7 e 3,2 cm, na ordem da tabela.

No original, em medição anterior com 10 trocas, foram 6,5 e 22,0 em linha reta e 34,7 e 63,9 em curva.

Entre a corrida e o sprint a troca direta já não arrasta (pior caso de 1,0 cm) e segue sem espera. No Responsive ela também fica desligada: em linha reta o arrasto já era de 0,8 cm, e na troca em curva a espera quase não ajuda (30,4 para 26,2 cm em média). Esse caso continua como limitação do perfil.

**Reduzir a marcha e virar no mesmo instante.** A cápsula freava com o valor da caminhada, 710 cm/s², mesmo vindo da corrida: andava um metro com o pé da animação já parado. A virada agora freia conforme a velocidade que o corpo traz (`GetPivotDeceleration`). Arrasto, em cm, média e pior de 12:

| Comando | Original | Antes | Agora |
|---|---:|---:|---:|
| Correndo, inverter 180° e passar a andar | 11,1 e 18,6 | 43,8 e 76,7, em 8 trocas | 6,8 e 46,5 |
| Correndo, virar 135° e passar a andar | 32,3 e 53,6 | — | 18,7 e 64,3 |
| Em sprint, inverter 180° e passar a andar | 30,8 e 55,3 | — | 7,2 e 12,8 |

As médias melhoram, mas os piores casos ainda são altos: dependem do pé que está no chão.

## Tentativas que não funcionaram

| Tentativa | Por que não |
|---|---|
| Sobrescrever `Get_MMBlendTime` no filho | O pino do nó é ligado por *Property Access*, que chama a função da classe-pai. As curvas de mistura gravadas ficaram idênticas às do original |
| Alterar variáveis do Animation Blueprint na instância pelo Python | A variável não é editável em instância. O experimento foi descartado, e os seguintes passaram a ler o valor de volta |
| Usar o Relaxed também no *strafe*, com o Orientation Warping do template cobrindo os 45° | Em regime serve. Nas transições a direção do clipe e a da cápsula divergem enquanto o pé está no chão, e ele é arrastado |
| Suspender a busca também na partida | A taxa ficou presa em 0,70 enquanto a cápsula acelerava. O pé de apoio arrastou de 32 a 61 cm em sete testes |
| Encurtar de 0,4 para 0,25 s a mistura entre ciclos, contra o arrasto na troca de marcha | Em linha reta o pior caso subiu de 27,7 para 46,8 cm. O que conta é a fase da passada, não a duração da mistura |
| Pôr todas as marchas do Relaxed na mesma busca | A 165 cm/s o personagem trotava em vez de andar. O filtro por marcha é obrigatório |

## Limites

- Entre 230 e 319 cm/s não há ciclo frontal em pé. No teclado, a faixa só é atravessada ao acelerar. Com a alavanca parcial o Realistic pode ficar nela, com a corrida de 375 cm/s desacelerada pela taxa de reprodução.
- O template não tem *stride warping*. Abaixo de cerca de 140 cm/s só a taxa de reprodução e a trava do pé acomodam a diferença; não há animação própria.
- Os arcos de corrida do estilo Neutral (`Run_Arc_Small` e `Run_Arc_Tight`) continuam sem uso. Exigiriam um banco próprio; ver `13_AssetRequirements.md`.
