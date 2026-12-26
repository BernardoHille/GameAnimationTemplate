# Controle corporal

`UHMBodyControlComponent` permite que outro sistema peça uma parte do corpo enquanto o resto continua na locomoção. Quem pede não precisa conhecer o Animation Blueprint nem criar uma camada nova.

## Como pedir uma região

```cpp
FHMBodyControlRequest Request;
Request.Region = EHMBodyRegion::RightArm;
Request.Priority = 10;
Request.BlendInTime = 0.3f;
Request.Requester = this;
Request.Label = TEXT("Lanterna");
Request.Target.bUseEffector = true;
Request.Target.EffectorLocation = FVector(38.0, 18.0, 122.0);   // cm a partir dos pés: frente, direita, cima

FHMBodyControlHandle Handle;
const EHMBodyControlResult Result = BodyControl->RequestControl(Request, Handle);
// ...
BodyControl->ReleaseControl(Handle);
```

As mesmas funções existem em Blueprint. `SetControlTarget` move o alvo a cada quadro, e `SetControlPriority` muda a precedência durante o uso.

## Regiões

```
Root
  Pelvis
  LowerBody -> LeftLeg -> LeftFoot, RightLeg -> RightFoot
  Spine -> Chest -> Head, LeftArm -> LeftHand, RightArm -> RightHand
```

É uma hierarquia de disputa, não a dos ossos. A pelve não contém nada: quem a controla quer deslocar o quadril, e não tomar as pernas.

## Quem vence

| Modo | Comportamento |
|---|---|
| Additive | Convive com os demais na mesma região |
| Override | Disputa a região: vale o de maior prioridade |
| Exclusive | Como Override, e recusa pedidos de prioridade igual ou menor nas regiões que se sobrepõem |

- O modo decide só quem vence, não como a pose muda. Giros de osso sempre somam à pose, e o alvo de mão sempre a substitui pelo peso, em qualquer modo.
- Em empate vence o pedido mais antigo, para o resultado não depender da ordem de atualização dos atores.
- Quem perde a disputa espera (`Queued`) e assume quando o outro sai.
- O tempo de vida (`Duration`) conta desde a aceitação, mesmo na fila.

## O que acontece quando algo dá errado

| Situação | Resultado |
|---|---|
| Sem solicitante, região inválida ou número não finito | O pedido é recusado, com o motivo |
| O solicitante é destruído | O controle é devolvido sozinho, com a transição normal |
| Cancelamento no meio da entrada | Sai do peso em que está, em até 0,12 s |
| Pedidos demais | Recusa com `TooManyRequests` |
| Personagem removido | Todos os controles terminam e quem escuta é avisado |

`OnControlEnded` dispara só depois de a região voltar por inteiro à locomoção.

## Como chega à pose

1. O componente arbitra na game thread e calcula os pesos.
2. `UHMLocomotionComponent` copia o resultado para o quadro da animação. A cópia só tem valores, sem ponteiros para objetos.
3. O nó **HM Body Mechanics** aplica a pose depois da locomoção: giros nos ossos e, nos braços, cinemática inversa com alcance suave e ajuda da clavícula.

O pedido para a pelve é aplicado antes das pernas, então os pés continuam onde estavam.

## Demonstração

A tecla **B** no laboratório, ou `hm.BodyControl.Demo` no console, ergue o braço direito como quem segura uma lanterna. O personagem continua andando, com pernas, tronco e braço esquerdo na locomoção.

É uma pose de demonstração, sem objeto na mão e sem dedos: interação com objetos está fora do escopo desta fase.

## Limites

- Durante uma montagem com movimento de raiz, um alvo em coordenadas do mundo é convertido antes de o personagem andar no quadro, e a mão acompanha o deslocamento: a 500 cm/s e 60 fps, a conta dá cerca de 8 cm. No movimento comum isso não acontece, e o referencial do ator não tem esse erro.
- Sem o nó **HM Body Mechanics** no pós-processo da malha, os pedidos são arbitrados mas não aparecem.
- A orientação da mão usa os eixos do osso `hand_r` do UEFN Mannequin. Outro esqueleto pode exigir outra rotação.
- O nó não atualiza os ossos `ik_hand` e `ik_foot`. Um nó posterior que os leia verá a pose anterior.
