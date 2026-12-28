# Animações: o que existe, o que falta e como obter

Levantamento de 25/12/2026, a partir das 1.879 sequências em `/Game/Characters/UEFN_Mannequin/Animations`. Nada foi comprado, baixado ou importado nesta fase.

Marcas: **medido** vem da raiz ou dos ossos gravados na sequência; **estimado** é conta ou julgamento que ainda não foi testado.

## O que já existe

| Fato | Medida |
|---|---|
| O personagem CMC só usa o estilo **Neutral** | 718 sequências distintas nos bancos Dense |
| Existe um estilo **Relaxed** completo que só o personagem Mover usa | 898 sequências, com partidas, ciclos, paradas, giros e quebras de repouso |
| Sequências sem nenhum uso no projeto | 496, a maioria mudanças de direção do estilo Relaxed |

O perfil *HumanMotion Realistic* usa o estilo Relaxed. O estilo entra inteiro, nunca clipe a clipe: parados, os dois estilos diferem 8° em média por osso, e a abertura entre os pés é de 33 cm em um e 10 cm no outro.

## Velocidades cobertas (em pé, para a frente)

| Faixa pedida (cm/s) | Material | Situação |
|---|---|---|
| Muito lenta, 60–90 | nenhum ciclo reto | **falta** |
| Relaxada, 100–135 | `Relaxed_Walk_Loop_F` (165) com cadência reduzida | adaptada |
| Normal, 135–165 | `Relaxed_Walk_Loop_F` | coberta |
| Rápida, 165–200 | `Relaxed` até 190; `Neutral` a partir de 170 | coberta |
| Trote, 250–350 | `Relaxed_Run_Loop_F` (375) a partir de 319 | **falta de 230 a 319** |
| Corrida, 350–500 | `Relaxed_Run` até 431; `Neutral_Run` a partir de 425 | coberta |
| Sprint, 550–750 | `Relaxed_Sprint` 497–673; `Neutral_Sprint` 595–805 | coberta |

As faixas consideram o limite de taxa de reprodução do nó de Motion Matching no template, de 0,85 a 1,15. O perfil Realistic baixa o mínimo para 0,7: a caminhada desce até cerca de 115 cm/s e a corrida até 262, com cadência menor, e não com passo mais curto.

## Necessidades por tipo

| Item | No template | Existe, sem uso | Adaptável | Possível no Blender | Captura de movimento |
|---|---|---|---|---|---|
| Caminhada muito lenta | não | só em círculo (`Walk_Circle_Strafe`, 49–115 cm/s) | passo encurtado até cerca de 100 cm/s (estimado) | ciclo, partida e parada | **recomendada** |
| Caminhada exploratória | não | quebras que olham em volta | caminhada Relaxed com olhar procedural | variações de cabeça e tronco | recomendada para o conjunto com pausas |
| Paradas naturais | sim, de freada curta | **Relaxed: 0,30, 0,50 e 0,73 s** | frenagem ajustada ao que falta na animação | desnecessário | desnecessária agora |
| Ajustes de pés | giros no lugar e final das paradas | 12 passos `Avoidance`, de 60 e 100 cm | encurtados para 20–40 cm | **passos de 10 a 30 cm** | opcional |
| Curvas em caminhada e corrida | não | arcos Neutral de caminhada e de corrida (`Walk_Arc`, `Run_Arc_Small`, `Run_Arc_Tight`), fora dos bancos | inclinação procedural | desnecessário | recomendada no estilo Relaxed |
| Escadas | não | não | correção procedural de pé e pelve | subir e descer, um degrau por passo | **recomendada** |
| Rampas | não no CMC | ciclos Relaxed a 143 e 325 cm/s, só para a frente | postura do tronco | partidas e paradas | opcional |
| Alcance | não | só de queda | IK de mão sobre o repouso | **poses por altura e direção** | só para movimentos amplos |
| Manipulação de objetos | não | não | não | pegar e soltar simples | **recomendada**, sobretudo as mãos |
| Apoio em paredes | não | mãos de escalada, que não servem | IK de mão com pose de braço | poses estáticas | recomendada para entrar e sair |
| Posturas relaxadas | não no CMC | **conjunto Relaxed, com 12 quebras** | — | variações por perfil | desnecessária agora |
| Furtiva | agachado Neutral | agachado Relaxed, 165 cm/s | passo encurtado | ciclo agachado de 80–120 cm/s | recomendada para furtiva em pé |

## Ordem de produção sugerida

1. **Caminhada de 80 e de 120 cm/s**, com partida e parada nas duas pernas.
2. **Escada subindo e descendo**, um degrau por passo, com partida e parada.
3. **Trote de 280 cm/s.**
4. **Passos de ajuste** de 10 a 30 cm.

As duas primeiras são as que a correção procedural menos consegue disfarçar: nelas o ritmo e a transferência de peso são o próprio movimento.

## Requisitos técnicos para animações novas

- Esqueleto do UEFN Mannequin, raiz com movimento, 30 quadros por segundo ou mais.
- Curvas `contact_l`, `contact_r` (0 a 1), `movedata_speed` e `enable_warping`. As do estilo Relaxed também precisam de `Phase`.
- Partidas e paradas nas duas pernas, começando ou terminando exatamente na pose de repouso do estilo.
- Laços sem costura e nome no padrão `M_<Estilo>_<Marcha>_<Ação>_<Direção>_<Pé>`.

## Bibliotecas externas

Não foram pesquisadas nem acessadas; a lista é conhecimento geral. O repositório é público, então **cada licença precisa ser conferida pelo proprietário** antes de qualquer uso.

| Biblioteca | Utilidade | Atenção |
|---|---|---|
| 100STYLE | locomoção em muitos estilos | conferir a licença |
| Carnegie Mellon (CMU) | inclui escadas e terreno irregular | qualidade variável; pede limpeza |
| LAFAN1 (Ubisoft) | boa locomoção | provavelmente só uso não comercial |
| Pacotes de captura do Fab | escadas, furtivo e interação | pagos; não podem ir para o repositório |
