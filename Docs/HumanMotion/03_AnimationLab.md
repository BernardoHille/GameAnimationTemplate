# Laboratório de animação

Mapa: `/HumanMotionGASP/Maps/L_HM_AnimationLab`. Abra pelo menu **HumanMotion** ou pelo Content Browser e pressione Play.

Escala real: 1 unidade = 1 cm. A luz e a exposição são fixas e não há iluminação global dinâmica, para que duas capturas feitas em momentos diferentes sejam comparáveis.

## Comandos

| Tecla | Ação |
|---|---|
| 1 a 9 | Ir para a zona |
| 0 | Voltar ao início |
| Backspace | Repetir a partir do último ponto |
| V | Próxima câmera |
| T | Velocidade do tempo: 100, 50, 25, 10% |
| U | HUD: oculto, compacto, completo, técnico |
| O | Visuais técnicos |
| K | Iniciar ou encerrar gravação de telemetria |
| P | Iniciar ou encerrar sequência de imagens |
| L | Próximo perfil de locomoção: Original, Realistic, Responsive |
| I | Escolher uma funcionalidade |
| Y | Ligar ou desligar a funcionalidade escolhida |
| G | Mostrar ou retirar o personagem original ao lado, com os mesmos comandos |
| B | Pedir ou devolver o controle do braço direito |
| H | Ajuda |

Os comandos do template continuam valendo: WASD, mouse, Shift (segurar para sprint), Ctrl (liga e desliga andar), C (liga e desliga agachar), Espaço (pular e transpor). As teclas do laboratório foram escolhidas por não serem usadas pelo template nem pelo PIE. Tudo também pode ser chamado por Blueprint no `AHMLabDirector`.

O nome do perfil ativo aparece no HUD, e as escolhas valem no mesmo instante, mesmo andando. Com **L** no perfil *Original* o personagem se move como o do template. Só o ponto de partida difere: no laboratório, o corpo começa orientado pelo movimento em todos os perfis, e o do template começa voltado para a câmera. A tecla de *strafe* do template alterna os dois modos. As funcionalidades que **I** percorre: Inertia, Braking, Curve Corrections, Foot Stabilization, Pelvis Adjustment, Procedural Lean, Secondary Motion, Breathing, Idle Variations, Body Control e Motion Matching.

O personagem de comparação (**G**) copia a entrada e o modo de movimento do seu. Como as velocidades dos perfis são diferentes, os dois se afastam ao longo do percurso: isso faz parte da comparação.

## Zonas

| Zona | Conteúdo |
|---|---|
| 1 Locomoção | Pista reta de 60 m, marca a cada 1 m e linha a cada 5 m, linhas de início e de 50 m, área de frenagem de 29 m |
| 2 Rotação e pivôs | Círculos de raio crescente, setas a cada 45°, círculo de corrida contínua |
| 3 Rampas | 5, 10, 15, 20, 25 e 30°. A de 15° é larga, para o deslocamento lateral |
| 4 Escadas | Degraus de 10, 15, 18, 20 e 25 cm, com patamar no meio |
| 5 Obstáculos | Alturas de 30, 50, 75, 100, 125, 150, 180 e 200 cm, em duas fileiras |
| 6 Percepção espacial | Paredes retas e em ângulo, cantos, corredores, portas abertas, colunas, barras e tetos em várias alturas |
| 7 Objetos | Mesa 75 cm, balcão 95 cm, mesa baixa 45 cm, estante, cadeira, porta, gaveta, garrafas de 25 cm, caixas |
| 8 Física | Plataformas, plano inclinado, blocos e esferas simuladas, área livre para ragdoll |
| 9 Revisão | Fundo infinito neutro, régua de altura, manequim de referência |

### Zona 5: duas fileiras com comportamentos diferentes

| Fileira | Cor | O que é |
|---|---|---|
| Da frente | Terracota | Malhas comuns com colisão. O personagem para nelas ou, se forem baixas, sobe |
| De trás | Verde | Blocos `LevelBlock_Traversable` do template, com bordas detectáveis. O personagem transpõe com Espaço |

O sistema de transposição é o original da Epic. Nada foi implementado sobre ele.

### Zona 4: colisão

Cada degrau é uma caixa de colisão. Não há rampa invisível. O limite de degrau do CharacterMovement do template decide quais escadas o personagem sobe de forma contínua.

## Câmeras

Jogo, lateral, frontal, traseira, superior, três quartos, close dos pés, acompanhamento e observação fixa da zona. Mudar de câmera não altera a direção de "frente", então a locomoção observada é a mesma do jogo.

## Vídeo

`P` grava uma sequência PNG numerada em `Saved/HumanMotion/Videos/<nome>` com passo de tempo fixo: nenhum quadro é perdido, mesmo que a gravação seja mais lenta que o tempo real. A gravação termina ao apertar `P` de novo ou ao completar 10 s de vídeo (300 imagens a 30 por segundo); com o tempo desacelerado, isso cobre menos tempo de jogo. Para mudar, ajuste `MaxCaptureSeconds` (até 30) e `CaptureFrameRate` no `AHMLabDirector` do mapa. `build_lab.py` recria esse ator com os valores padrão. `sequence.json` guarda frequência, câmera e velocidade do tempo. Não use essas sessões para medir desempenho. As imagens mostram a cena e os visuais técnicos, mas não o HUD, que é interface.

Para juntar as imagens em vídeo é preciso uma ferramenta externa, que não é instalada pelo projeto. Com o ffmpeg, dentro da pasta da sequência:

```powershell
ffmpeg -framerate 30 -i frame_%05d.png -vf "crop=trunc(iw/2)*2:trunc(ih/2)*2" -c:v libx264 -crf 20 -pix_fmt yuv420p video.mp4
```

### Espaço em disco

Cada imagem ocupa cerca de 1 MB: 10 s a 60 por segundo são uns 600 MB. Até a fase 3 as gravações somaram 87 mil imagens e 81 GiB. Regras:

1. Antes de gravar, confira se há pelo menos 100 GiB livres no disco do projeto.
2. Grave só o trecho que vai para o vídeo. Descarte ensaios no mesmo dia.
3. Ao fim da sessão, gere o `.mp4`, confira-o e tire os frames do projeto: arquive em outro disco, com SHA-256 conferido, ou apague se puderem ser gravados de novo.
4. `sequence.json` e os vídeos ficam. As imagens de `Evidencias` e `Screenshots` não são frames brutos e também ficam.
5. Se `Saved/HumanMotion/Videos` passar de 10 GiB, arquive antes de gravar de novo.

## Alterar o laboratório

O mapa é gerado por `Tools/Unreal/build_lab.py`. Os atores gerados têm a tag `HM.Generated` e são refeitos a cada execução; os demais são preservados. Para uma mudança permanente na geometria, edite o script e execute `build_locomotion.py` depois dele: sem isso, a tecla **G** fica sem personagem de comparação. Malhas e materiais que já existem são reaproveitados pelo nome: se mudar as medidas de uma rampa, de uma escada ou de um móvel, apague antes a malha correspondente em `/HumanMotion/Meshes`, ou a antiga continuará no mapa. Para um experimento, coloque atores à mão no mapa.
