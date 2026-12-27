# Laboratório de interação

As estações da fase 3 ficam no mesmo mapa das outras, `/HumanMotionGASP/Maps/L_HM_AnimationLab`, dentro das zonas 6 e 7. São dez, de A a J, com 54 alvos. Cada estação isola uma pergunta: até onde o braço vai, quando o tronco ajuda, o que acontece se o alvo foge.

O mapa é gerado por `Tools/Unreal/build_lab.py`. As zonas e os comandos gerais estão em [Laboratório de animação](../03_AnimationLab.md); as teclas da interação, em [Controles e uso](17_ControlsAndUsage.md).

## Como chegar

| Tecla | Zona | Estações |
|---|---|---|
| **6** | Percepção espacial | E Obstáculos, I Aproximação |
| **7** | Interação com objetos | A Mesa, B Alturas, C Alcance lateral, D Distâncias, F Vários objetos, G Alvo móvel, H Cancelamento, J Uso comum |

A tecla leva à entrada da zona. Dali se anda até a estação, que tem um letreiro com a letra, o nome e o que observar. Um anel no piso marca o lugar dos pés.

O ponto do anel é um marcador (`AHMLabMarker`), e é dele que os testes partem. Do marcador de uma estação, os alvos das outras ficam a mais de 350 cm, o raio da percepção. O que se vê ali não depende das estações vizinhas. Fora do marcador essa garantia não vale.

## O que é um alvo

Todos os alvos são `AHMTouchTarget`: um objeto, um **HM Interaction Target** com um ou mais pontos e um aro na base, que acende. O objeto muda um pouco de cor junto.

| Aro | Significado |
|---|---|
| Apagado | O alvo existe, mas não é o selecionado |
| Laranja (`SelectedColor`) | É o alvo que a tecla **F** toca |
| Verde (`TouchedColor`) | A mão está nele. Quando ela sai, apaga aos poucos, em `TouchFadeTime` |

O identificador é a propriedade `TargetId`, igual ao nome do ator no editor: `Touch_`, a letra da estação e o caso. O ponto se chama `Touch`, salvo onde a tabela diz outra coisa.

## Estações

Nenhum móvel com colisão começa a menos de 36 cm do corpo (`EDGE`, no script): 30 cm da cápsula, 4 cm da folga que o planejador pede (`BodyClearance`) e 2 cm de sobra. É a distância das mesas A e F e, na E, da prateleira e da parede. As outras estações começam um pouco mais longe. Os modos citados são os da tecla **Z**.

### A: Mesa de referência

| Item | Valor |
|---|---|
| Marcador | `Reach.Table` |
| Alvos | `Touch_A_15`, `Touch_A_30`, `Touch_A_45`, `Touch_A_60`, `Touch_A_80` |
| O que muda | A profundidade, em cm a partir da borda. O número está escrito no tampo |
| Objetos | Mesa de 160 × 100 × 75 cm |

É o caso de referência do contato. Até 45 cm, o toque é esperado. A 60 e 80 cm a mesa impede o corpo de avançar: tocar ou recusar com motivo são ambos corretos. Observe a mão pousar no alvo, o tronco entrar aos poucos conforme a profundidade cresce e os pés ficarem no lugar.

### B: Alturas

| Item | Valor |
|---|---|
| Marcador | `Reach.Heights` |
| Alvos | `Touch_B_20`, `_40`, `_60`, `_75`, `_90`, `_110`, `_130`, `_150`, `_170`, `_190` |
| O que muda | A altura, em cm do piso. A distância horizontal é sempre 45 cm |
| Objetos | Coluna de concreto de 205 cm |

Os alvos são verticais: a palma encosta na face da coluna, com os dedos para cima. Observe os joelhos nos baixos, o tronco nos médios e o ombro nos altos. Nos extremos, a recusa com motivo é aceitável.

### C: Alcance lateral

| Item | Valor |
|---|---|
| Marcador | `Reach.Lateral` |
| Alvos | `Touch_C_0`, `Touch_C_R45`, `Touch_C_R90`, `Touch_C_R135`, `Touch_C_180`, `Touch_C_L135`, `Touch_C_L90`, `Touch_C_L45` |
| O que muda | A direção: `R` é direita, `L` é esquerda, em graus. A distância é sempre 50 cm |
| Objetos | Oito hastes sem colisão, porque a cápsula não passaria entre elas |

Fique no círculo com o corpo voltado para a seta. À frente e a 45°, basta o tronco. De lado e atrás, o corpo precisa virar: o modo assistido vira até `AssistedTurn`, e o automático vira o que for preciso. Observe quando ele se vira e com que mão alcança.

### D: Distâncias

| Item | Valor |
|---|---|
| Marcadores | `Reach.Distance.30`, `.45`, `.60`, `.75`, `.90`, `.120`, `.150`, `.200`, `.250`, `.300` |
| Alvo | `Touch_D`, um só |
| O que muda | O lugar de partida, em cm até o alvo |
| Objetos | Uma haste de 98 cm, sem colisão: a 30 cm a cápsula já encosta nela |

O alvo é o mesmo em todos os casos, para que só a distância mude. Troque o modo com **Z** e repita: o manual não sai do lugar, o assistido dá até `AssistedDistance`, o automático vai até o alvo. Os testes usam esta estação sempre que precisam de um alvo sem móvel em volta.

### E: Obstáculos (zona 6)

| Marcador | Alvo | O que há no caminho | O que se espera |
|---|---|---|---|
| `Reach.Obstacle.Panel` | `Touch_E_Panel` | Um painel inteiro entre o corpo e o alvo | Recusa. É o único sem solução |
| `Reach.Obstacle.Shelf` | `Touch_E_Shelf` | Uma prateleira logo acima do alvo | Toca por baixo dela |
| `Reach.Obstacle.Niche` | `Touch_E_Niche` | As paredes de um nicho. Toque com a ponta dos dedos | Toca sem encostar nas laterais |
| `Reach.Obstacle.Bar` | `Touch_E_Bar` | Uma barra a 102 cm, só do lado direito | Desvia ou usa a esquerda |
| `Reach.Obstacle.Wall` | `Touch_E_Wall` | Uma parede ao lado do cotovelo direito, com o alvo 22 cm à direita | Toca com o cotovelo recolhido, ou com a outra mão |
| `Reach.Obstacle.Column` | `Touch_E_Column` | Uma coluna no caminho do corpo, com o alvo a 200 cm | No automático, chega por um lado livre |

A barra fica só à direita de propósito. De lado a lado, nessa altura, nenhum braço passaria, e a estação viraria outra recusa.

### F: Vários objetos

| Alvo | Lugar (cm a partir da borda, cm para a direita) | Prioridade |
|---|---|---|
| `Touch_F_1` | 24, 0 | 0,5 |
| `Touch_F_2` | 13, −12,5 | 0,9 |
| `Touch_F_3` | 13, 12,5 | 0,5 |
| `Touch_F_4` | 35, −12,5 | 0,2 |
| `Touch_F_5` | 35, 12,5, atrás de um anteparo | 0,5 |

Marcador: `Reach.Selection`. Mova a câmera e veja a luz laranja passar de um a outro. A troca deve ser única e sem hesitação, e o alvo 5 não deve acender enquanto o anteparo o esconder. Os alvos 2 e 3 são simétricos: entre eles, a prioridade decide.

### G: Alvo móvel

| Marcador | Alvo | Movimento |
|---|---|---|
| `Reach.Moving.5` | `Touch_G_5` | Vai e vem de 40 cm a 5 cm/s |
| `Reach.Moving.15` | `Touch_G_15` | Vai e vem de 40 cm a 15 cm/s |
| `Reach.Moving.30` | `Touch_G_30` | Vai e vem de 40 cm a 30 cm/s |
| `Reach.Moving.60` | `Touch_G_60` | Vai e vem de 40 cm a 60 cm/s |
| `Reach.Moving.Circle` | `Touch_G_Circle` | Círculo de 16 cm de raio a 15 cm/s |

A mão deve chegar ao alvo em movimento e acompanhá-lo durante a permanência. Todas as velocidades ficam abaixo de `MaxTargetSpeed`. Para ver a desistência, chame `SetMotionSpeed` no alvo com um valor acima dela: a interação termina com o motivo "o alvo se moveu".

### H: Cancelamento

| Marcador | Alvo | O que ele faz |
|---|---|---|
| `Reach.Cancel.Hold` | `Touch_H_Hold` | Fica no lugar. O toque dura 3 s, para dar tempo de interromper |
| `Reach.Cancel.Vanish` | `Touch_H_Vanish` | Some depois que alguém o reserva e volta 2 s depois, se ninguém o estiver usando |
| `Reach.Cancel.Flee` | `Touch_H_Flee` | Foge 70 cm a 150 cm/s, espera 2 s e volta devagar, se ninguém o estiver usando |

Em `Touch_H_Hold`, cancele com **X**, ande, pule ou corra em cada fase do toque. O braço deve voltar com o corpo, e o movimento do jogador deve valer na hora. Nos outros dois, quem encerra é o mundo: a mão não persegue o que sumiu nem o que fugiu. Em `Touch_H_Vanish` o motivo é "alvo desativado"; em `Touch_H_Flee`, "o alvo se moveu". O atraso entre a reserva e a surpresa é `SurpriseDelay`; a espera antes da volta, `ReturnDelay`.

### I: Aproximação (zona 6)

| Marcador | Alvo | Onde está |
|---|---|---|
| `Reach.Approach` | `Touch_I_100` | A 100 cm, 50° à esquerda |
| `Reach.Approach` | `Touch_I_200` | A 200 cm, 35° à direita |
| `Reach.Approach` | `Touch_I_300` | A 300 cm, à frente, em um painel vertical |
| `Reach.Approach.Narrow` | `Touch_I_Narrow` | A 260 cm, no fim de um corredor de 76 cm entre duas muretas |

Use o modo automático. O assistido só cobre `AssistedDistance`, e a seleção nem oferece o que passa disso. Observe os passos, o giro, a parada e o assentamento antes de a mão sair.

### J: Uso comum

| Alvo | Objeto | Observação |
|---|---|---|
| `Touch_J_Cabinet` | Puxador de armário, a 60 cm | Vertical |
| `Touch_J_Can` | Lata no balcão de 95 cm | Garrafa e copo ao lado |
| `Touch_J_Box` | Caixa no balcão | Dois pontos: `Top` e `Front` |
| `Touch_J_Switch` | Interruptor na parede, a 120 cm | Ponta dos dedos, em qualquer orientação |
| `Touch_J_Shelf` | Bloco na prateleira, a 150 cm | |
| `Touch_J_Rail` | Corrimão, com o topo a 95 cm | Marcado como `Rest`: a mão pousa ao longo dele |
| `Touch_J_Cup` | Copo na mesa de 75 cm | Garrafa e bola ao lado |

Marcador: `Reach.Natural`. Tudo exige aproximação, então use o automático. A pergunta aqui não tem número: o conjunto parece uma pessoa usando um cômodo? `Kind` é só um rótulo. Os objetos não se abrem, não ligam e não saem do lugar, porque o sistema termina no toque.

## O que o laboratório não cobre

- **Superfícies inclinadas e curvas.** Todas as normais são verticais ou horizontais.
- **Alvos em desnível.** Todas as estações estão no mesmo piso. HM_106 monta uma plataforma só para a queda.
- **Dois personagens no mesmo alvo.** A reserva existe e tem teste de unidade, mas nenhuma estação a mostra.
- **Desvio por navegação.** Não existe no sistema: a aproximação é uma reta livre.

## Acrescentar uma estação

1. Escreva uma função em `build_lab.py`, junto das outras. Este exemplo cria um alvo alto em um lugar livre da zona 7:

```python
def station_high(b):
    """K: um alvo alto, com permanência própria."""
    f, color = 'Zona 07/Estação K', kit.CATEGORY[7]
    at = b.start('Reach.High', 8700, 6600, 90, color, f)
    b.block(*at(45 + 15), 0, 44, 30, 180, material='Concrete', label='Coluna alta', folder=f)
    b.touch('Touch_K_High', at(45), 165, f, normal=SOUTH, fingers=UP, points=[{'hold_time': 1.0}])
    b.sign('K', 'Alvo alto', ('a 165 cm do piso', 'observe ombro e equilíbrio'), 8830, 6660, 7, f)
```

2. Chame-a na tupla de estações no fim de `zone_objects`, ou no fim de `zone_awareness` se ela for da zona 6.
3. Atualize o texto da zona em `SUMMARY`, que aparece no totem.
4. Regenere o mapa.

| Função do construtor | O que faz |
|---|---|
| `b.start(nome, x, y, yaw, cor, pasta)` | Cria o marcador e o anel no piso. Devolve `at(frente, direita)`, que converte distâncias a partir dele em posições do mundo |
| `b.touch(nome, posição, z, pasta, ...)` | Cria o alvo. `normal` aponta para fora do apoio, `fingers` para onde os dedos vão, `height` é a altura do contato acima da base, `points` é uma lista de propriedades de `FHMInteractionPoint`. O que sobra vira propriedade do ator, como `motion_speed` ou `surprise` |
| `b.block`, `b.mesh` | Caixa sob medida e malha do `hm_lab_kit.py` |
| `b.sign(letra, nome, notas, x, y, zona, pasta)` | Letreiro |
| `b.floor_text`, `b.wall_text` | Textos no piso e em uma face |

Três cuidados:

- **Distância entre estações.** Mantenha mais de 350 cm entre o marcador novo e os alvos das vizinhas, e o contrário. Sem isso, a percepção escolhe entre estações diferentes e os testes de seleção mudam de resultado.
- **Lugar para o corpo.** Deixe ao menos `EDGE` entre o marcador e o móvel. Mais perto, o personagem nasce encostado e o planejador recusa o próprio lugar.
- **Testes.** `HumanMotion.Core.TestLibrary.InteractionDefinitions` confere se cada alvo pedido por um teste existe perto do marcador. Ele não abre o mapa: usa a tabela de posições de `FindGoal`, em `HMTestLibraryInteractionTests.cpp`. Uma estação usada por um teste novo precisa entrar lá também.

## Regenerar

Pela ferramenta `execute_python` do MCP, fora do PIE. `CAMINHO` é o caminho completo de `build_lab.py`:

```python
g = {'__file__': CAMINHO}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['build']()
```

Rode `build_locomotion.py` em seguida: sem ele, a tecla **G** fica sem personagem de comparação. O personagem não é tocado por `build_lab.py`; só rode `build_interaction.py` se mudou um perfil de alcance.

| Comportamento | Consequência |
|---|---|
| Só os atores com a tag `HM.Generated` são refeitos | O que foi colocado à mão no mapa fica |
| Malhas são reaproveitadas pelo nome | Se mudar as medidas de um móvel com nome próprio, apague antes a malha em `/HumanMotion/Meshes` |
| O script recusa se houver outro mapa modificado e não salvo | Salve ou descarte antes |
| Ao terminar, devolve quantos atores criou e a lista de marcadores | Confira se o marcador novo está nela |
