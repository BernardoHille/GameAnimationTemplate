# Avaliação visual do original

Feita antes de qualquer alteração no movimento, em 25/12/2026. Três revisões independentes, quadro a quadro, dos vídeos em `Saved/HumanMotion/Evidencias` e das sessões da baseline `A_Original`.

## Limites desta avaliação

- Os vídeos e as sessões medidas são gravações diferentes, em fases diferentes da passada. Cada número abaixo diz de onde vem.
- Os vídeos têm só vista lateral ou traseira. Largura da base, queda lateral da pelve e rotação dos ombros vistas de frente não foram avaliadas.
- **O vídeo `06_mudanca_135` não mostra o movimento do teste HM_010.** Ele foi gravado em modo *strafe*, com o corpo preso à câmera; o HM_010 usa o corpo orientado pelo movimento. O mesmo vale para `07_circulo` e HM_029. As comparações desta fase foram refilmadas no modo certo.
- O tronco e a cabeça não aparecem na telemetria da fase 1. O que se diz deles é leitura de imagem.

## Defeitos, do mais ao menos perceptível em velocidade normal

| # | Defeito | Evidência | Causa |
|---|---|---|---|
| 1 | **A caminhada para como se batesse numa parede.** A cabeça trava, volta a avançar 16,7 cm e recua 18,8 cm | Clipe 02, f159 a f203. HM_002: o pé esquerdo plantado recua 33 cm em 5 quadros | A cápsula vai de 200 a 0 cm/s em 0,10 s e 8 cm. O clipe de parada ainda tinha cerca de 42 cm a percorrer |
| 2 | **A corrida para antes de o pé de freio tocar o chão** | Clipe 05, f75 a f79. HM_006: a cápsula para em 2,75 s e o pé em 2,81 s; o pé percorre 81 cm rente ao chão | A mistura do Motion Matching dura 0,5 s e a frenagem dura 0,25 s. A pose de freio só existe depois da freada |
| 3 | **O sprint agacha no lugar depois de já ter parado** | Clipe 04, f150 a f160. HM_004: a pelve cai de 84 para 57 cm, metade da queda com velocidade zero | Mesma causa do item 2 |
| 4 | **No giro de 135° o corpo viaja de lado enquanto o pé patina** | HM_010: 63 cm (ida) e 148 cm (volta) com o corpo a mais de 45° do movimento | A cápsula faz o arco a 177 cm/s ou mais; o clipe foi feito para quase parar (49 cm/s) e sair |
| 5 | **A curva contínua é corrida quase em pé e na diagonal** | HM_029: raiz 42° para fora da velocidade durante 6 s. Pernas inclinam de 7° a 11°; a referência `atan(v²/rg)` é 41,7° | Não há animação de arco no banco ativo, então o Motion Matching escolhe um ciclo diagonal de *strafe* |
| 6 | **Na escada, subindo, o corpo ajoelha** | HM_022: a pelve cai a 15,9 cm acima da raiz e fica 1,2 s abaixo de 45 cm | Passo de 1 m sobre pisos de 30 cm, mais a mola lenta da pelve no Foot Placement |
| 7 | **Na escada, descendo, o pé flutua** | HM_023: sola até 42,3 cm acima do piso com contato 1,0, em 19% dos quadros de contato | A pelve não desce a tempo, a perna estica e o pé é puxado para cima |
| 8 | **A corrida começa com dobra de velocista** | Clipe 03, f36: tronco a cerca de 65° da vertical. É a mesma silhueta da partida do sprint | Conteúdo do clipe |
| 9 | **Todas as paradas terminam com o mesmo passo para trás**, rasteiro | 02 f183, 03 f149, 04 f168; de 30 a 36 cm | O clipe procura a pose de repouso. Não é deslizamento: a sola está de 2 a 3,5 cm do chão |
| 10 | **A caminhada é decidida e quicada, não relaxada** | HM_002: passo de 1 m, 124 passos por minuto, pelve oscila 10,5 cm | A única caminhada do estilo ativo foi feita a 200 cm/s |
| 11 | **Parado há um único ciclo de 10 s** | HM_001 | As variações existentes não estão no banco ativo |

## O que só aparece nas métricas

| A telemetria acusa | O que é |
|---|---|
| Parte do p95 de 124 cm/s do HM_029 | Pouso e saída da ponta: 1,5 a 2,5 cm no último quadro do apoio |
| Picos de um quadro entre 34 e 91 cm/s nas partidas e no ciclo do sprint | Rolamento e pivô da ponta, de 0,4 a 2,7 cm |
| Calcanhar subindo com a ponta fixa | Transferência natural para a ponta |

O contrário também acontece: **a curva de contato esconde arrastos visíveis.** O percentil 95 só conta quadros em contato; na mistura entre dois clipes a curva cai e o pé arrasta sem ser contado. Por isso esta fase mede, ao lado do critério antigo e sem substituí-lo, o caminho percorrido com a sola a menos de 2 cm do chão, a flutuação do pé, a altura mínima da pelve e a extensão da perna.

## O que está bom e não deve ser mexido

1. Os pés nos ciclos retos das três marchas: calcanhar, planta e saída da ponta.
2. A contrarrotação e o tempo dos braços nos ciclos.
3. A antecipação da partida: os dois pés presos enquanto a pelve cai à frente.
4. O freio de calcanhar do sprint.
5. O atraso da pelve em relação à cápsula, de 11 a 20 cm na corrida.
6. A resposta da cápsula ao comando, que é imediata.
7. A ausência de saltos de pose nas transições.

## Correção à documentação da fase 1

`08_KnownIssues.md` dizia que a sola aparece 15 a 22 cm abaixo do degrau porque a cápsula sobe antes de o IK levantar o pé. **Está errado.** O tornozelo está apoiado no degrau certo e a **ponta do pé entra no degrau seguinte**: são 31 dos 32 quadros afetados. O Foot Placement traça um único ponto, sob o tornozelo, e a telemetria traça sob a planta. A diferença é a altura de um espelho.
