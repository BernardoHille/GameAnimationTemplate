# Desempenho da fase 2

Medido em 26/12/2026, no editor, com um i5-11400F, uma RTX 3060 e a Unreal Engine 5.9.0. **Nada foi medido em executável empacotado.**

As configurações são as quatro da bateria: `A_Original`, `B_Disabled`, `C_Realistic` e `D_Responsive`. Ver [09_AutomatedTests.md](09_AutomatedTests.md).

## Metas

| Meta | Resultado no Realistic | Leitura |
|---|---|---|
| Menos de 0,30 ms a mais na *game thread* por personagem principal | +0,13 ms: 0,08 do componente de locomoção e 0,05 da parte da animação que roda nela | Atendida |
| Menos de 0,75 ms a mais na avaliação da animação | +0,37 ms em *worker thread* | Atendida |
| Resposta visual até 50 ms mais lenta | +33 ms no pior teste | Atendida nos testes com comparação válida |

O quadro inteiro ficou 0,39 ms mais longo com um personagem. Esse número inclui a *game thread* esperando a animação terminar.

## Quadro inteiro, com 1, 5 e 10 personagens

Benchmark sem teto de quadros: 24 blocos, configurações em ordem sorteada dentro de cada bloco, 90 quadros por configuração em cada bloco. Todos os personagens correm em círculo, com telemetria e HUD desligados. Diferença para o original, com intervalo de 95%:

| Personagens | Quadro do original (ms) | Realistic (ms) | Responsive (ms) | Desligado (ms) |
|---:|---:|---:|---:|---:|
| 1 | 10,81 | +0,39 (0,32 a 0,48) | +0,15 (0,03 a 0,39) | +0,10 (−0,02 a 0,18) |
| 5 | 12,38 | +0,59 (0,30 a 0,80) | +0,10 (−0,21 a 0,19) | +0,27 (−0,02 a 0,51) |
| 10 | 14,19 | +2,31 (1,90 a 2,49) | +0,51 (0,21 a 0,70) | +0,53 (0,35 a 0,89) |

Intervalos que passam por zero não se distinguem de zero nesta medição.

Os três benchmarks são anteriores a duas mudanças: a espera do pé na troca de marcha, que só age por até 0,19 s depois de uma troca, e a dispensa de consultas físicas sem uso, descrita abaixo.

## Onde está o custo

Capturas do Unreal Insights, uma configuração por vez, com cerca de 750 quadros cada. Milissegundos por quadro, um personagem correndo:

| Sistema | Thread | Original | Desligado | Realistic | Responsive |
|---|---|---:|---:|---:|---:|
| **Gameplay do HumanMotion** | *game* | — | 0,063 | 0,077 | 0,074 |
| … consultas ao piso | *game* | — | 0,047 | 0,047 | 0,046 |
| … movimento, frenagem e viradas | *game* | — | 0,009 | 0,024 | 0,022 |
| … esforço, repouso e controle corporal | *game* | — | 0,004 | 0,004 | 0,004 |
| Character Movement | *game* | 0,167 | 0,169 | 0,166 | 0,164 |
| Animação na *game thread* | *game* | 0,290 | 0,331 | 0,340 | 0,332 |
| **Animação em *worker thread*** | *worker* | 0,948 | 1,097 | 1,314 | 1,098 |
| … Motion Matching | *worker* | 0,301 | 0,320 | 0,612 | 0,316 |
| … … só a comparação de poses | *worker* | 0,078 | 0,079 | 0,035 | 0,077 |
| … Foot Placement, do template | *worker* | 0,043 | 0,049 | 0,048 | 0,047 |
| … Offset Root Bone, do template | *worker* | 0,115 | 0,122 | 0,120 | 0,122 |
| … Leg IK, do template | *worker* | 0,007 | 0,007 | 0,006 | 0,006 |
| … nó HM Body Mechanics | *worker* | — | 0,001 | 0,018 | 0,018 |

- **Control Rig: zero.** Nenhum personagem avalia Control Rig nestas capturas. Todo o ajuste corporal, incluídos pés, pelve, inclinação, respiração e braço, está no nó `HM Body Mechanics`: 0,018 ms.
- As capturas ligam os eventos nomeados da engine, que encarecem tudo um pouco. Servem para comparar colunas, não como custo absoluto.

### Consultas físicas

| Situação | Consultas próprias por quadro | Tempo do piso (ms) |
|---|---:|---:|
| Piso plano | 6 | 0,047 |
| Subida de escada, média do teste | 7,2 | 0,044 |
| Descida de escada, média do teste | 9,0 | 0,046 |

Seis raios medem o caminho à frente. Os raios sob cada pé só existem quando há um desnível no caminho.

A captura mostrou que o personagem com tudo desligado também media o piso, sem ninguém para usar o resultado. Isso foi corrigido: com um personagem, o componente dele caiu de 0,063 para 0,016 ms; com dez, de 0,29 para 0,06 ms no total. O original, o Realistic e o Responsive não mudam. **As tabelas acima são de antes dessa correção.**

## Por que 10 personagens custam mais no Realistic

| Por personagem, em *worker thread* (ms) | 1 personagem | 10 personagens |
|---|---:|---:|
| Motion Matching, original | 0,30 | 0,31 |
| Motion Matching, Realistic | 0,61 | **1,94** |
| Só a comparação de poses, original | 0,08 | 0,08 |
| Só a comparação de poses, Realistic | 0,04 | 0,04 |

A busca do Realistic é mais barata que a do original. O que cresce é o que há em volta dela.

No editor, a cada banco consultado, a engine confere se o índice dele está pronto (`FAsyncPoseSearchDatabasesManagement::RequestAsyncBuildIndex`). Essa conferência percorre uma lista de todos os bancos carregados dentro de uma **trava única para todos os personagens**. Com os bancos do Relaxed, o mesmo trecho já custa o triplo com um personagem só, provavelmente porque eles estão no fim da lista. Com dez, as threads passam a esperar umas pelas outras.

**No código da engine, conteúdo empacotado sai dessa função antes da trava.** A expectativa é que esse custo desapareça no jogo final, mas isso não foi medido. No editor, ele é real: conte com cerca de 0,2 ms de quadro por figurante no perfil Realistic.

## Escalar para figurantes

Cada personagem tem os seus próprios controles de qualidade, no componente `HMLocomotion`:

| Controle | O que corta | Quanto vale |
|---|---|---|
| Perfil Responsive | A troca de estilo do Motion Matching | O maior ganho no editor: ver acima |
| `GroundQueryInterval` | Consultas ao piso à frente. Zero, o padrão, mede em todo quadro | Com 0,1 s: 0,08 para 0,04 ms com um personagem; 0,33 para 0,16 ms com dez, no total. O custo é ver o degrau mais tarde: em 0,1 s, quem corre anda 38 cm. O efeito na escada não foi medido, por isso não use no personagem principal |
| `SetFeatureEnabled` | Uma funcionalidade inteira: pés, pelve, inclinação, movimento secundário, respiração, repouso, controle corporal | O nó inteiro custa 0,018 ms: desligar uma parte dele rende pouco. A exceção é `MotionMatching`: ver a tabela abaixo |

Dez personagens Realistic, com e sem a troca de estilo do Motion Matching. Uma captura de cerca de 700 quadros de cada, na mesma sessão:

| Configuração | Animação em *worker thread*, soma (ms) | Mundo na *game thread* (ms) | Quadro (ms) |
|---|---:|---:|---:|
| Original | 11,6 | 5,96 | 16,4 |
| Realistic | 25,3 | 7,36 | 17,8 |
| Realistic sem a funcionalidade `MotionMatching` | 12,2 | 6,12 | 16,5 |
| Desligado | 11,8 | 5,80 | 16,0 |

Desligar só essa funcionalidade nos figurantes devolve quase todo o custo, e eles mantêm a frenagem, os pés e a inclinação. São capturas únicas, com a instrumentação ligada: a diferença entre o original e o desligado, de 0,4 ms no quadro, dá a medida do ruído.

Nenhuma outra otimização foi feita: a medição não aponta outro ponto caro no que é próprio do HumanMotion.

## Taxas de quadros

O HumanMotion foi testado com teto de 30, 60, 90 e 120 quadros por segundo. O editor chegou a cerca de 88 nos dois últimos. A velocidade em linha reta não depende da taxa, e a frenagem da corrida varia 2 cm. A exceção é a sequência de toques curtos (HM_033), reprovada no Realistic fora de 60. Números em [09_AutomatedTests.md](09_AutomatedTests.md), seção *Taxas de quadros*.

## Repetir

No editor, no laboratório e fora do PIE, pela ferramenta `execute_python`:

```python
import sys, unreal
sys.path.append(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Tools/Unreal")
import run_baseline
run_baseline.start_phase2_benchmark((1, 5, 10))   # cerca de 15 min
run_baseline.start_phase2_rates()                 # cerca de 15 min
```

```powershell
python -X utf8 Tools\HumanMotion\hm_report.py benchmark Saved\HumanMotion\Benchmarks\<arquivo>.csv
```

Só compare custos medidos na mesma sessão do editor: entre sessões, os mesmos sistemas já variaram de 24% a 50%.

Para abrir o custo por sistema, use `Trace.File` com os canais `cpu,frame` e `stat namedevents`. Os eventos do HumanMotion começam com `HumanMotion::`.

**Editor em segundo plano.** Com a opção padrão da Unreal, o editor cai para 3 quadros por segundo quando a janela dele perde o foco. O executor de testes desliga isso sozinho; um script próprio precisa cuidar disso, ou medirá em 3 quadros por segundo.
