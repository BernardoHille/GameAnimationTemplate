# Movimento secundário, respiração e repouso

O estilo Relaxed e o Neutral são capturas de movimento: já têm balanço de braços, contrarrotação e respiração. O critério desta parte foi somar pouco e só onde faltava.

## Movimento secundário

| Efeito | O que faz |
|---|---|
| Contrarrotação | Acrescenta giro ao quadril e ao tórax em sentidos opostos, na fase da passada medida pelos pés |
| Antecipação da cabeça | A cabeça e parte do tórax olham para onde a entrada pede antes de o corpo virar |
| Estabilização da cabeça | Remove parte da oscilação de arfagem e rolagem. O giro do olhar não é tocado |
| Atraso dos ombros | Na curva, os ombros chegam à inclinação depois da pelve |

A antecipação some perto de 180°, onde o lado da virada é indefinido e a cabeça trocaria de lado.

## Braços

Os braços não recebem movimento próprio. A revisão visual do original não encontrou neles um defeito que justificasse isso, e a especificação pede para alterá-los só se houver razão visual. Eles herdam o tronco, e a respiração compensa parte do giro para as mãos não subirem e descerem.

## Respiração

O tórax abre, a lombar devolve metade e as clavículas sobem. O ritmo e a amplitude seguem um cansaço acumulado de 0 a 1:

- cresce com a velocidade e chega perto do máximo depois de alguns segundos de sprint;
- diminui devagar com o descanso, então o personagem continua ofegante ao parar;
- não tem fase fixa com a passada.

As animações de repouso já respiram a cerca de 0,3 Hz. Por isso a amplitude em repouso é pequena; a contribuição aparece no esforço.

Para ver sem correr, use `SetEffort` no componente **HM Locomotion**. `Breathing.Intensity`, no perfil, regula a intensidade, e zero desliga.

## Repouso

- **Balanço**: a pelve deriva para os lados, com os pés no lugar. A soma de dois ritmos sem proporção simples evita um ciclo reconhecível.
- **Cabeça**: deriva lenta, com períodos próprios.
- **Variações**: animações curtas da biblioteca, em intervalos sorteados com semente fixa. O jogador as interrompe na hora ao se mover.

Só foram usadas variações que começam e terminam na pose do repouso. As outras da biblioteca deixariam um salto.

## Como desligar

Cada parte tem um interruptor em `EHMLocomotionFeature`: `SecondaryMotion`, `Breathing` e `IdleVariations`. No laboratório, **I** escolhe e **Y** alterna.
