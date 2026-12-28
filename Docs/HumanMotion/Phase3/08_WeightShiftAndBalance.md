# Peso e equilíbrio

Quem se estica para pegar algo põe o peso no pé do lado do alvo, dobra os joelhos e leva o quadril para trás. O [avaliador de alcance](04_ReachabilitySolver.md) procura essa postura junto com a do tronco, e recusa a que deixaria o corpo cair.

A conta é geométrica. Não há simulação física, velocidade nem força.

## Apoio dos pés

A área de apoio é a envoltória convexa das duas solas no piso: os dois pés e o espaço entre eles. `HumanMotion::Reach::MakeSupport` a monta com um retângulo em volta de cada tornozelo.

| Medida | Propriedade de `FHMBodyGeometry` | Origem |
|---|---|---|
| Do tornozelo ao calcanhar | `HeelLength` | Medida no esqueleto. 6 cm se ele não tem a ponta do pé |
| Do tornozelo à ponta | `ToeLength` | Medida no esqueleto. 19 cm se ele não tem a ponta do pé |
| Largura da sola | `FootWidth` | Fixa em 9 cm, vezes a escala da malha |

Cada retângulo segue a direção do próprio pé (`FHMLegGeometry::Yaw`), medida do calcanhar à ponta. Um pé aberto para fora alarga a área de apoio para o lado dele. Sem a ponta do pé no esqueleto, vale a frente do corpo.

Os pés não saem do lugar durante o alcance. O nó de pose guarda o ponto de cada pé, desloca a pelve e o tronco e só então resolve as pernas, que voltam a esse ponto. As condições em que ele segura os pés estão em [06_FullBodyReaching.md](06_FullBodyReaching.md).

- Deslizamento dos pés durante os alcances, no plano do piso: 0,01 cm em média e 0,11 cm no máximo, em 456 pedidos de HM_087 a HM_119 com a locomoção *Realistic*. Na altura, a bola do pé desce até 1,9 cm no começo de um alcance que vem de uma aproximação.

## Centro de massa

O centro de massa é a soma dos segmentos do corpo, cada um com a sua fração de massa. As frações são as da tabela de Winter, compilada de Dempster. `HumanMotion::Reach::EstimateCenterOfMass` faz a conta para um corpo medido; o avaliador a repete para cada postura que experimenta.

| Segmento | Fração | Posição do centro |
|---|---|---|
| Tronco | 0,497 | Média dos quadris e dos ombros |
| Cabeça e pescoço | 0,081 | Osso da cabeça |
| Braço (cada) | 0,028 | 43,6% do ombro ao cotovelo |
| Antebraço (cada) | 0,016 | 43,0% do cotovelo ao punho |
| Mão (cada) | 0,006 | Punho |
| Coxa (cada) | 0,100 | 43,3% do quadril ao joelho |
| Perna (cada) | 0,0465 | 43,3% do joelho ao tornozelo |
| Pé (cada) | 0,0145 | Meio do pé |

O joelho não vem da pose. Ele é recalculado a partir do quadril deslocado e do tornozelo parado, dobrando para a frente. No avaliador, se o outro braço não foi medido, vale o espelho do que alcança.

## Margem de equilíbrio

`BalanceMargin` é a distância, no piso, da projeção do centro de massa até a borda mais próxima da área de apoio. Fica negativa quando a projeção sai dela.

`MinBalanceMargin` é o mínimo aceito, 1,5 cm por padrão. A propriedade aceita de −5 a 10 cm. Um valor negativo permite posturas que uma pessoa não sustentaria parada.

A margem prevista para os alvos da estação B não foi medida: o painel de interação a mostra, mas os testes não a gravam.

## Deslocamento da pelve

`PelvisOffset` tem três componentes, e a busca procura as três ao mesmo tempo que os giros do tronco.

### Para o lado: transferência de peso

A pelve vai para o pé do lado do alvo. O deslocamento desejado cresce com dois fatores:

- **a distância do ombro ao punho**, com a mão no alvo: zero até 65% do braço, inteiro a partir de 155%;
- **a posição lateral do alvo**: suave perto do centro do corpo, quase inteira a um braço de distância.

O teto é `WeightShift` vezes `PelvisInfluence`: 5 cm no perfil *Realistic* e 2,1 cm no *Responsive* (3 × 0,7). É uma preferência, não uma ordem: a busca pode ficar aquém dela, ou passar, quando isso custa menos no conjunto.

### Para baixo: joelhos

A pelve desce por três razões:

1. **O alvo é baixo.** Descer custa menos quanto mais perto do piso está o punho, então o corpo agacha em vez de dobrar só a coluna.
2. **O tronco se inclina.** Os joelhos cedem junto com a flexão do quadril, até 7% da perna com o tronco a 90° (`DropPerBend`).
3. **Uma perna esticaria demais.** Inclinar e deslocar a pelve afasta um quadril do pé, e a perna não passa de 98,5% do comprimento (`MaxLegExtension`).

A descida máxima é `MaxPelvisDrop`, 56% da perna.

O nó de pose tem uma reserva própria para a terceira. Se, somada à animação, a postura ainda esticar uma perna além de 99% (`HoldReach`), ele desce a pelve até 8 cm (`MaxHoldDrop`) para o pé não sair do piso.

### Para trás: contrapeso

Quando o tronco vai para a frente, a cabeça, os ombros e os braços levam o centro de massa com eles. Duas coisas puxam a pelve para trás:

- a flexão do quadril já recua a pelve, até 5% da perna com o tronco a 90° (`BackPerBend`);
- tirar o centro de massa do lugar de repouso tem custo (`MassCost`), e recuar a pelve é o jeito barato de trazê-lo de volta.

O segundo efeito vale também para o lado, em torno do deslocamento de peso desejado.

O braço que não alcança não é usado como contrapeso. Ele continua com a locomoção.

### Limites e influência

| Propriedade | Padrão | *Responsive* | Efeito |
|---|---|---|---|
| `MaxPelvisShift` | 14 cm | 14 cm | Deslocamento horizontal, em qualquer direção |
| `MaxPelvisDrop` | 0,56 | 0,56 | Descida, em fração da perna |
| `WeightShift` | 5 cm | 3 cm | Transferência lateral com o alvo longe e de lado, antes de `PelvisInfluence` |
| `PelvisInfluence` | 1 | 0,7 | Participação da pelve além do necessário |

Com `PelvisInfluence` em 0, somem a transferência de peso, a flexão dos joelhos que acompanha a inclinação e o contrapeso. A pelve ainda se move quando nada mais resolve, e o limite de equilíbrio continua valendo.

Se outro sistema tem a pelve ou o tronco com um pedido `Exclusive`, a conta é feita sem essa parte. O equilíbrio continua a ser exigido, e um alvo que dependia dela deixa de ser alcançável do lugar. Veja [14_BodyControlIntegration.md](14_BodyControlIntegration.md).

## Quando a postura é recusada

O equilíbrio entra duas vezes. Na busca, cada borda da área de apoio é um limite: ao encontrá-la, a busca troca inclinação por recuo da pelve ou por agachamento. No fim, a postura pronta é conferida de novo, e só passa com `BalanceMargin` maior ou igual a `MinBalanceMargin`.

```mermaid
flowchart TD
    A["Postura que alcança"] --> B{"Margem suficiente?"}
    B -- sim --> C["Alcançável do lugar"]
    B -- não --> D{"Virar ou dar um passo resolve?"}
    D -- não --> E["OutOfReach: em geral TooHigh ou TooLow"]
    D -- "precisa virar" --> F["BehindBody"]
    D -- "só andar" --> G{"Sem a exigência de equilíbrio, a mão chegaria?"}
    G -- sim --> H["Unbalanced"]
    G -- não --> I["TooFar"]
```

`Unbalanced`, no HUD *perderia o equilíbrio*, só aparece quando o equilíbrio é o único obstáculo e um passo, sem virar, resolve. Para saber, o avaliador repete a busca sem essa exigência. Se a mão ainda assim não chegasse, o motivo é `TooFar`.

A recusa não encerra a interação quando o modo permite andar. A classe passa a ser `RequiresStep` ou `RequiresApproach`, e o personagem procura um lugar de onde alcança sem se desequilibrar ([05_ApproachAndStancePlanning.md](05_ApproachAndStancePlanning.md)). No modo manual, o pedido é recusado com esse motivo.

Durante um alcance em andamento não há `Unbalanced`. A nova avaliação não procura reposicionamento e devolve `TooFar`, e o corpo segue na última postura válida.

## Como a postura chega ao corpo

`UHMReachComponent` pede a pelve e a coluna ao controle corporal em modo `Additive`, com a prioridade do perfil. Os deslocamentos somam-se à pose de locomoção e entram e saem junto com o tronco, não com a mão.

No nó de pose, a inclinação não arrasta o resto do corpo inteira: o braço livre desfaz 75% dela (`HangingArmShare`) e continua quase na vertical, e a cabeça desfaz 50% (`TrunkGazeShare`), antes de o olhar a virar para o alvo. O giro do tronco não é desfeito.

A transferência de peso da caminhada é outra coisa. Ela pertence ao perfil de locomoção, depende da velocidade e está em [../Phase2/06_PelvisAndBodyMechanics.md](../Phase2/06_PelvisAndBodyMechanics.md). As duas propriedades se chamam `WeightShift`: a do alcance fica em `FHMReachLimits`.

## Ver no laboratório

A tecla **,** alterna as vistas de depuração. A do corpo desenha a área de apoio no piso, o centro de massa e a projeção dele, com a margem em centímetros:

| Cor | Margem |
|---|---|
| Verde | Igual ou maior que `MinBalanceMargin` |
| Amarela | Entre zero e `MinBalanceMargin` |
| Vermelha | Negativa |

O texto começa com *previsto* durante um alcance ou com um alvo alcançável em foco, e com *em pé* nos outros casos. Só posturas alcançáveis são previstas, e elas respeitam o mínimo: o amarelo e o vermelho só aparecem com o corpo em pé. O painel de interação mostra só o valor previsto, na linha *Margem de equilíbrio*.

Os alvos baixos da estação B mostram melhor a descida e o contrapeso. A transferência lateral é maior com o alvo de lado e longe do ombro.

## Conferir

| Teste | O que cobre |
|---|---|
| `HumanMotion.Core.Reach.Body` | Área de apoio, margem dentro e fora dela, soma das frações e altura do centro de massa |
| `HumanMotion.Core.Reach.Consistency` | Toda solução alcançável respeita `MinBalanceMargin`, com o centro de massa recalculado a partir da postura |
| `HumanMotion.Core.Reach.Classes` | Agachamento em alvos baixos, pelve que não avança em alvos à frente e peso para o lado do alvo |
| `HumanMotion.Core.Reach.Effort` | Efeito de `PelvisInfluence` e `WeightShift` |
| HM_088 e HM_089 | Alturas de 20 a 190 cm, com o personagem real. Não conferem a margem |

Nenhum teste verifica o motivo `Unbalanced`.

## Limites

- **O equilíbrio é estático.** A margem descreve a postura final. O movimento até ela, a inércia e um empurrão não entram.
- **Objetos carregados não pesam.** A mão conta só a própria massa.
- **Apoiar a mão não sustenta o corpo.** Um toque numa mesa ou parede não amplia a área de apoio.
- **O piso é plano para a conta.** Com os pés em alturas diferentes, a área de apoio é a projeção das solas no plano.
- **A estimativa e a pose não são idênticas.** O avaliador trata a cabeça e o braço livre como rígidos com o tórax. Na pose, eles desfazem parte da inclinação, e o centro de massa real fica em outro lugar com o tronco dobrado.
- **Não há recuperação.** O personagem não dá um passo para se reequilibrar nem agita os braços. O sistema evita a postura instável; não reage a ela.
- **O calcanhar só sobe para agachar.** Num alvo baixo ele deixa o chão quando o tornozelo chega ao limite, e a área de apoio continua contada com a sola inteira: atrás, ela é menor do que a conta supõe. Alvos altos se alcançam com ombro, clavícula e tronco, sem a ponta dos pés.
