# Recomendação para a próxima fase

A fase 2 entregou um corpo que anda, freia, vira e pode ceder uma região a outro sistema. A próxima fase deve usar esse corpo para tocar o mundo. Nada daqui foi implementado.

## Ordem sugerida

### 1. Alcançar um objeto fixo

Primeiro objetivo: parar ao lado da mesa de 75 cm da zona 7, estender a mão até um ponto e recolher.

- **Já existe**: pedido de região com prioridade, cancelamento e transição; cinemática inversa do braço; a mão converge para um alvo em movimento.
- **Falta**: escolher de onde alcançar, girar o tronco quando o alvo está de lado, e recusar um alvo fora de alcance.
- **Aceite**: a mão chega a menos de 2 cm do ponto, sem esticar o cotovelo e sem mover os pés.

### 2. Perceber o espaço

Consultas ao redor do corpo, para saber o que está ao alcance e o que atrapalha. O laboratório tem a zona 6 pronta para isso.

- Reaproveitar os traços de piso do componente de locomoção: eles já descrevem degraus e inclinação à frente.
- Uma consulta por quadro e por personagem, com orçamento declarado.

### 3. Pegar e soltar

Só depois das duas anteriores. Exige pose de mão e dedos, que ficaram fora desta fase.

## Dívidas a resolver antes

| Item | Por quê |
|---|---|
| Medir num executável empacotado | Todos os números de desempenho são do editor |
| Testar com um controle físico | A entrada analógica foi testada com valores sintéticos |
| Capturar ou adquirir as animações de [13_AssetRequirements.md](13_AssetRequirements.md) | Escada, partida lenta e curva no estilo Relaxed não têm animação própria |
| Partir da branch `feature/humanmotion-realistic-locomotion` | A `feature/humanmotion-foundation` não tem nada da fase 2 |
| Decidir o tratamento do Microsoft Defender | O editor foi encerrado duas vezes na fase anterior |

## O que não recomendo agora

- **Migrar para o Mover.** Traria trabalho grande sem mudar o que se vê. O núcleo não depende do CharacterMovement além de um componente.
- **Física de corpo inteiro.** Sem animações de reação, o resultado seria pior do que a locomoção atual.
- **Mais camadas procedurais.** As que existem já cobrem o que a revisão visual apontou. O próximo ganho vem de animação, não de código.
