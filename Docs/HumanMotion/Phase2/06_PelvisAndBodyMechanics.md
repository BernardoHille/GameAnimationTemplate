# Pelve e mecânica corporal

A pelve, a coluna e a cabeça recebem correções pequenas depois da animação. Elas ficam no nó **HM Body Mechanics**, dentro do pós-processo da malha.

## Por que depois da animação

O Foot Placement do template já resolveu os pés quando o nó roda. O nó guarda onde cada pé ficou, mexe na pelve e na coluna, e então devolve os pés ao lugar com cinemática inversa. Assim uma inclinação não vira deslizamento.

A ordem dentro do nó:

1. Postura, inclinação, movimento secundário, repouso e respiração somam-se por osso. Cada osso gira uma vez só.
2. A cabeça é estabilizada.
3. As pernas são resolvidas a partir da pelve nova.
4. Os pedidos de controle corporal vêm por cima, menos o da pelve, que entra antes das pernas.

## Inclinação

A referência física é `atan(aceleração / gravidade)`. Numa corrida em curva fechada ela passa de 40°, o que ninguém reconheceria como natural num jogo. O perfil usa uma fração e um limite.

- **Lateral**: para dentro da curva. Pelve e coluna dividem o ângulo, e a pelve também se desloca para dentro.
- **Longitudinal**: à frente ao acelerar e para trás ao frear, bem menor. As animações de partida e de parada já trazem essa inclinação, e somar outra igual exagerava o gesto.
- A cápsula não inclina. O que inclina é o corpo sobre os pés.
- A cabeça desfaz 60% da inclinação, para o olhar continuar nivelado.

A aceleração usada é a medida, filtrada. No ar não há inclinação, porque não há apoio que a produza.

## Postura

No original o tronco dobra demais nas paradas e na subida da escada. A correção compara a linha entre a pelve e o pescoço com um ângulo confortável, que cresce com a velocidade, e remove parte do excesso. Uma postura normal não é tocada.

## Pelve

| Correção | Quando age |
|---|---|
| Descer | Só quando um pé precisa alcançar um piso mais baixo do que a perna permite |
| Segurar | Quando a inclinação afastaria um quadril do pé a ponto de esticar a perna |
| Transferir o peso | Andando, para o lado do pé de apoio. Some acima da caminhada |
| Acompanhar o degrau | Mola vertical do Foot Placement, mais rígida que a do template |

A mola do template tem rigidez 100 e atrasa a pelve na escada: o corpo parece subir de joelhos. O perfil usa 170 enquanto está ativo. Com 300, valor testado antes, a pelve seguia o pé que desce e caía a cada degrau.

## Estabilidade

- As molas são críticas, com solução exata. O resultado não depende da taxa de quadros.
- Um valor não finito vindo do componente ou de um pedido é zerado ou descartado, e o ajuste continua. Na pose recebida ou no resultado, o nó devolve a pose original naquele quadro e zera as molas, sem contaminar o seguinte.
- Teleporte zera as molas.
- Trocar de perfil andando mistura os ajustes com constante de tempo de 0,15 s: 95% da troca acontece em cerca de 0,45 s.

## Parâmetros

Tudo que se ajusta artisticamente está em `03_LocomotionProfiles.md`. Para desligar no laboratório, use **I** até a funcionalidade e **Y**.
