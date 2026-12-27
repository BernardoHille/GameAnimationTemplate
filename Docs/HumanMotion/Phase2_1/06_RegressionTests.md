# Testes de regressão

Quatro grupos cobrem a fase 2.1. Nenhum teste de movimento existente foi alterado para passar, e nenhum limite foi afrouxado.

Um teste de unidade da fase 2 mudou de resultado esperado, porque a conta mudou de propósito. `Core.Locomotion.StopDistance` pedia o limite inferior de frenagem para uma parada longe demais; agora pede a frenagem do perfil, que é a segunda regra da correção do HM_033. Ele passou a conferir também que não há salto entre distâncias vizinhas.

| Grupo | Testes | O que cobre | Situação |
|---|---:|---|---|
| `HumanMotion.Core` | 168, dos quais 23 desta fase | Contas isoladas, sem personagem | 168 de 168 aprovados em 27/12/2026 |
| HM_001 a HM_050 | 50 | O que já existia: regressão | Tabela abaixo |
| HM_051 a HM_086 | 36 | Viradas, precisão, marchas, escadas e rampas | Tabela abaixo |
| Relatórios em Python | 80 de `hm_report.py`, 22 de `hm_pivots.py` | As contas dos relatórios | 102 de 102 em 27/12/2026 |

Os 168 de `HumanMotion.Core` são 74 da fase 2, 23 desta e 71 da fase 3.

## Regressão: HM_001 a HM_050

Relógio sintético de 60 quadros por segundo, nos dois perfis. É uma execução por teste, e três no HM_033, que saem idênticas.

<!-- tabela 06.1 -->

| Situação | Realistic, antes | Realistic, depois | Responsive, antes | Responsive, depois |
|---|---:|---:|---:|---:|
| aprovado | 45 | 46 | 46 | 45 |
| limitação conhecida | 3 | 2 | 4 | 5 |
| ressalva | 2 | 2 | 0 | 0 |
| falha funcional | 0 | 0 | 0 | 0 |
| não suportado | 0 | 0 | 0 | 0 |

"Ressalva" (`QualityConcern`) é uma verificação de qualidade fora do limite, com o movimento cumprido. "Limitação conhecida" é o mesmo, quando a medida não passa em mais de 10% da registrada para o personagem original. "Falha funcional" é o movimento que não aconteceu como pedido.

### Quais não foram aprovados, e por quê

<!-- tabela 06.2 -->

| Teste | Perfil | Medida | Limite | Antes | Depois |
|---|---|---|---:|---|---|
| HM_026 Transposição de bloco preparado | Realistic | Por apoio, mediana (cm) | 3 | 3,09, ressalva | 3,10, ressalva |
| HM_029 Movimento circular contínuo | Realistic | Deslizamento p95 (cm/s) | 30 | 35,0, limitação conhecida | 35,0, limitação conhecida |
| HM_038 Mudanças de direção em sequência | Realistic | Deslizamento p95 (cm/s) | 30 | 32,5, limitação conhecida | 32,5, limitação conhecida |
| HM_042 Transição de rampa para piso plano | Realistic | Por apoio, mediana (cm) | 3 | 3,03, ressalva | 3,03, ressalva |
| HM_050 Sequência longa combinada | Realistic | Deslizamento p95 (cm/s) | 30 | 30,01, limitação conhecida | 21,7, aprovado |
| HM_010 Mudança de direção de 135 graus | Responsive | Deslizamento p95 (cm/s) | 30 | 46,2, limitação conhecida | 46,2, limitação conhecida |
| HM_023 Descer escada | Responsive | Deslizamento p95 (cm/s) | 30 | 39,5, limitação conhecida | 37,2, limitação conhecida |
| HM_029 Movimento circular contínuo | Responsive | Deslizamento p95 (cm/s) | 30 | 36,4, limitação conhecida | 36,4, limitação conhecida |
| HM_033 Entradas curtas sucessivas | Responsive | Deslizamento p95 (cm/s) | 30 | 29,0, aprovado | 129,7, limitação conhecida |
| HM_037 Movimento em oito | Responsive | Deslizamento p95 (cm/s) | 30 | 63,9, limitação conhecida | 63,9, limitação conhecida |

Nenhuma falha funcional, nem antes nem depois. Uma situação melhorou e uma piorou:

- **HM_050, no *Realistic*, passou a aprovado.** Antes, passava do limite por 0,01 cm/s.
- **HM_033, no *Responsive*, piorou.** A resposta aos toques é a mesma, mas o deslizamento p95 foi de 29,0 para 129,7 cm/s. Só não é ressalva porque o original mede 196,1. São dois apoios do pé esquerdo, no meio dos toques, que andam 21 e 24 cm, dos quais até 9,7 com a sola a até 2 cm do chão. Antes, o maior andava 3,4. A 30 e a 45 quadros por segundo o arrasto já existia, de 20 a 25 cm.

Entre os aprovados, a maior mudança é em HM_030: o deslizamento p95 foi de 12,6 para 26,1 cm/s no *Responsive*, dentro do limite, e de 25,8 para 14,7 no *Realistic*.

O *Realistic* não tem o HM_033 na tabela porque a 60 quadros por segundo ele já passava. Ver [02_FrameRateIndependence.md](02_FrameRateIndependence.md).

Em tempo real, o deslizamento grave do *Realistic* nos 12 testes de [01](01_BaselineAndMethodology.md) é o da fase 2. Só HM_023 muda, de 5,8 para 5,1 cm, e essa diferença cabe na variação do mesmo teste em `R_Full`, de 5,1 a 6,0.

Também em tempo real, uma das três execuções do HM_022 no *Realistic* saiu com limitação conhecida, por penetração: 7,7 cm, para um limite de 3. As outras duas deram 1,2. Parado no alto da escada, o pé está na mesma altura nas três. Parece o erro de medida descrito em [05](05_StairsAndGroundAdaptation.md#resultado) para o HM_078.

### HM_026 e HM_042

As duas ressalvas da fase 2: na mediana, o pé anda 3,09 e 3,03 cm por apoio, para um limite de 3. O original fica em 2,25 e 2,46.

<!-- tabela 06.4 -->

| Teste | Original, fase 2 | Realistic, fase 2 | Responsive, fase 2 | `A_Original` | `B_Disabled` | `C_Realistic` | `D_Responsive` | `E_RealisticFast` | `F_OriginalSlow` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| HM_026 Transposição de bloco preparado | 2,25 (2,25 a 2,25) | 3,09 (3,09 a 3,09) | 1,83 (1,83 a 1,83) | 2,26 (2,25 a 2,35) | 2,25 (2,25 a 2,25) | 3,10 (3,10 a 3,10) | 1,83 (1,83 a 1,84) | 0,87 (0,87 a 1,46) | 2,81 (2,81 a 2,81) |
| HM_042 Transição de rampa para piso plano | 2,46 (2,46 a 2,46) | 3,03 (3,03 a 3,03) | 2,02 (2,02 a 2,02) | 2,46 (2,46 a 2,46) | 2,46 (2,46 a 2,46) | 3,03 (3,02 a 3,03) | 2,02 (2,02 a 2,09) | 2,12 (2,12 a 2,12) | 2,53 (2,52 a 2,53) |

Nenhum ajuste foi feito para trazer os dois números para baixo de 3, e a versão final não os mudou: 3,10 e 3,03. Os dois testes continuam com ressalva. A comparação com `F_OriginalSlow` diz quanto vem da velocidade:

- **HM_026**: a maior parte. Só andar mais devagar leva o original de 2,26 para 2,81 cm. O *Realistic* acrescenta 0,29. Sem a parada casada, ou sem o alongamento da frenagem, ele mede 2,83 e é aprovado.
- **HM_042**: quase nada. O original vai de 2,46 para 2,53. Os outros 0,50 vêm da mecânica ou das animações do *Realistic*, que esta comparação não separa.

Na velocidade do original, com as animações dele, a mesma mecânica fica abaixo do original nos dois: 0,87 e 2,12.

## Testes novos: HM_051 a HM_086

<!-- tabela 06.3 -->

| Teste | Realistic, antes | Realistic, depois | Responsive, depois | Original |
|---|---|---|---|---|
| HM_051 Saída do repouso em outra direção, andando | ressalva | ressalva | aprovado | ressalva |
| HM_052 Viradas andando | ressalva | ressalva | ressalva | ressalva |
| HM_053 Viradas de andar para correr | ressalva | ressalva | ressalva | ressalva |
| HM_054 Viradas de correr para andar | **falha funcional** | ressalva | ressalva | ressalva |
| HM_055 Viradas correndo | ressalva | ressalva | ressalva | ressalva |
| HM_056 Viradas de sprint para andar | **falha funcional** | ressalva | ressalva | **falha funcional** |
| HM_057 Parada de sprint com mudança de direção | aprovado | aprovado | ressalva | ressalva |
| HM_058 Parada seguida de nova direção | ressalva | ressalva | ressalva | ressalva |
| HM_059 Entrada desfeita logo em seguida | ressalva | ressalva | ressalva | ressalva |
| HM_060 Viradas com a alavanca passando pelo centro | ressalva | ressalva | aprovado | ressalva |
| HM_061 Direção que gira aos poucos | ressalva | ressalva | ressalva | ressalva |
| HM_062 Mudanças rápidas e repetidas | ressalva | ressalva | ressalva | ressalva |
| HM_063 Microdeslocamentos à frente e atrás | ressalva | ressalva | ressalva | não suportado |
| HM_064 Microdeslocamentos laterais | ressalva | ressalva | ressalva | não suportado |
| HM_065 Microdeslocamentos com orientação final | ressalva | ressalva | ressalva | não suportado |
| HM_066 Toques curtos | aprovado | aprovado | aprovado | ressalva |
| HM_067 Mudanças de marcha em curva | aprovado | aprovado | aprovado | ressalva |
| HM_068 Cancelamento de sprint | ressalva | ressalva | aprovado | ressalva |
| HM_069 Círculos pequenos | aprovado | aprovado | aprovado | ressalva |
| HM_070 Oito pequeno | ressalva | ressalva | aprovado | ressalva |
| HM_071 Zigue-zague curto em cada marcha | ressalva | ressalva | ressalva | ressalva |
| HM_072 Parada com mudança de orientação | ressalva | ressalva | ressalva | ressalva |
| HM_073 Caminhada lenta com câmera livre | **falha funcional** | aprovado | aprovado | **falha funcional** |
| HM_074 Paradas em cada fase da passada, correndo | aprovado | aprovado | aprovado | ressalva |
| HM_075 Paradas em cada fase da passada, andando | aprovado | aprovado | ressalva | ressalva |
| HM_076 Escada correndo | ressalva | aprovado | aprovado | ressalva |
| HM_077 Escada em sprint | aprovado | aprovado | aprovado | ressalva |
| HM_078 Paradas no meio da escada | ressalva | ressalva | aprovado | aprovado |
| HM_079 Meia-volta no meio da escada | ressalva | aprovado | aprovado | ressalva |
| HM_080 Escada em diagonal | aprovado | aprovado | aprovado | ressalva |
| HM_081 Rampa em sprint | aprovado | aprovado | aprovado | ressalva |
| HM_082 Meia-volta e parada na rampa | aprovado | aprovado | aprovado | aprovado |
| HM_083 Rampa em diagonal | aprovado | aprovado | aprovado | ressalva |
| HM_084 Rampa de 30 graus | ressalva | ressalva | **falha funcional** | **falha funcional** |
| HM_085 Escada de degraus altos | aprovado | aprovado | ressalva | ressalva |
| HM_086 Escada de degraus baixos | aprovado | aprovado | aprovado | aprovado |

No *Realistic*, a versão final tem 16 aprovados, 20 ressalvas e nenhuma falha funcional. Nenhum teste piorou de situação. Mas a mesma situação não quer dizer a mesma medida: HM_053, HM_054 e HM_058 arrastam mais que antes. Ver [03](03_PivotAndDirectionReversal.md).

No *Responsive*, são 18 aprovados, 17 ressalvas e **uma falha funcional, HM_084**: na descida da rampa de 30°, a pelve chega a 309 cm/s, para um limite de 300. O original também falha, com 302. HM_078 é aprovado, mas um pé fica de 9 a 11,3 cm acima do degrau com o corpo parado, e nenhum critério acusa isso. Ver [05](05_StairsAndGroundAdaptation.md#resultado).

Antes das correções, o *Realistic* tinha 13 aprovados, 20 ressalvas e 3 falhas funcionais. As três:

| Teste | O que falhou | Causa | Depois |
|---|---|---|---|
| HM_054, viradas de correr para andar | 0,50 s para 30° e 0,68 s para 45°; os prazos são 0,49 e 0,55 | Faltava o termo de giro acima do limite de velocidade. Ver [03](03_PivotAndDirectionReversal.md) | 0,12 e 0,18 s |
| HM_056, viradas de *sprint* para andar | 0,77 s para 30° e 1,07 s para 45° | A mesma | 0,15 e 0,27 s |
| HM_073, caminhada lenta | Mediana de 142 cm/s, para um limite de 140 | Mesmo com a caminhada travada, a velocidade dela já saturava no ponto da alavanca em que começaria a corrida. Agora ela usa o curso inteiro | 125 cm/s |

HM_063 a HM_065 usam `MoveTo` e exigem um perfil que atue. No original saem como `Unsupported`: não são falhas.

### O que cada teste cobre

| Testes | Movimento | O que precisa acontecer |
|---|---|---|
| HM_051 | Sair do repouso em cada direção, andando | Sai na direção pedida e para em até 0,8 s |
| HM_052, HM_055 | Viradas andando; viradas correndo | Responde, assume a direção e não trava |
| HM_053 | Viradas de andar para correr | Idem, e chega à corrida |
| HM_054, HM_056 | Viradas de correr e de sprint para andar | Idem, e desce à caminhada |
| HM_057 | Sprint, nova direção por 0,2 s e soltar | Começa a virar e para em até 1,2 s |
| HM_058 | Soltar por 0,35 s e correr em outra direção | Abandona a parada na hora |
| HM_059 | Nova direção por 0,4 s e volta | Responde às duas mudanças |
| HM_060 | Viradas com a alavanca passando pelo centro | Vira como na mudança instantânea |
| HM_061 | Direção que gira a 90, 180 e 360 °/s | Acompanha em curva, sem parar |
| HM_062 | Seis mudanças seguidas, de 180 e 90°, a cada 0,5 a 0,1 s | Continua controlável e retoma a corrida |
| HM_063, HM_064 | 5 a 150 cm, à frente, atrás e para os lados | Chega, sem passar do ponto nem oscilar |
| HM_065 | Giros no lugar e pontos em volta | Chega à posição e à orientação |
| HM_066 | Toques de 0,05 a 0,30 s | Cada toque desloca um pouco e para |
| HM_067 | Mudanças de marcha em curva | Chega a cada velocidade sem sair da curva |
| HM_068 | Cancelar o sprint | Desce à marcha pedida sem parar nem desviar |
| HM_069, HM_070, HM_071 | Círculos pequenos, oito e zigue-zague | Não para, e assume cada direção |
| HM_072 | Parar e girar a câmera 45, 90 e 179° | Alinha o corpo e sai na direção nova |
| HM_073 | Caminhada lenta olhando em volta | Anda devagar, e a câmera não muda o caminho |
| HM_074, HM_075 | Parar em oito pontos da passada, correndo e andando | Para em até 1 s e 0,8 s |
| HM_076 a HM_080 | Escada correndo, em sprint, com paradas, meia-volta e diagonal | Ver [05](05_StairsAndGroundAdaptation.md) |
| HM_081 a HM_084 | Rampa de 15° e de 30° | Idem |
| HM_085, HM_086 | Degraus de 25 e 10 cm | Idem |

Os limites de cada medida estão em [18_AutomatedTests.md](../Phase3/18_AutomatedTests.md), da fase 3, que usa os mesmos testes.

### Testes de unidade desta fase

| Grupo | Testes | O que confere |
|---|---:|---|
| `Core.PreciseMove` | 9 | A conta do deslocamento preciso |
| `Core.TestLibrary.Phase21…` | 6 | As próprias verificações: aprovam um movimento correto e acusam cada defeito inserido, um de cada vez |
| `Core.Trajectory` | 2 | A trajetória que termina na parada planejada e a que gira até a orientação pedida |
| `Core.Locomotion.StrideCommitment` | 1 | A correção do HM_033: nada de alongamento a 10 cm do repouso, metade a 30, tudo a 60; sem recuo e sem salto no caminho |
| `Core.Locomotion.TurnAboveSpeed`, `WalkOnlyAnalog` | 2 | O giro acima do limite de velocidade; a alavanca com a caminhada travada |
| `Core.BodyMechanics.StepOut`, `ReachableDescent` | 2 | O pé solto pela trava é erguido, e um pé lento não é; a descida do pé desacelera perto da perna reta |
| `Core.MotionSet.PivotStart` | 1 | Uma inversão rápida não aceita animação de partida |

As duas regras da correção do HM_033 têm teste de unidade: `StrideCommitment` cobre a da primeira passada, e `StopDistance`, da fase 2, passou a cobrir a da parada fora de alcance. O movimento completo é conferido pelo HM_033, nos onze relógios.

## Repetir

A regressão, nos dois perfis:

```python
run_phase21.start_clocks(1, tests=["HM_%03d" % i for i in range(1, 51)], clocks=["S060"])
```

Os testes novos:

```python
run_phase21.start_clocks(3, tests=["HM_%03d" % i for i in range(51, 87)],
    configurations=("A_Original", "C_Realistic", "D_Responsive"), clocks=["S060"], folder="Phase21Pivots")
```

Os de unidade: **Tools > Session Frontend > Automation**, filtro `HumanMotion.Core`.

Os relatórios:

```powershell
python -X utf8 Tools\HumanMotion\test_hm_report.py
```

```powershell
python -X utf8 Tools\HumanMotion\test_hm_pivots.py
```
