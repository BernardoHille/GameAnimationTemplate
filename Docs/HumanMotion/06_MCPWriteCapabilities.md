# O que o MCP do Unreal consegue escrever

Validado em 25/12/2026 com o servidor MCP oficial da Unreal Engine 5.9, somente em assets descartáveis próprios, na pasta `/HumanMotionGASP/Testing/MCP`. Eles foram apagados ao final. Nenhum asset da Epic foi editado.

Cada linha foi executada, lida de volta e, quando indicado, conferida outra vez **depois de reiniciar o editor**. O roteiro é `Tools/Unreal/mcp_write_validation.py`.

## Matriz

| Capacidade | Ferramenta usada | Resultado | Validação | Sobrevive ao reinício |
|---|---|---|---|---|
| Criar Blueprint | `BlueprintToolset.Create` | Funciona | Classe gerada carregada | Sim |
| Criar Blueprint derivado | `BlueprintToolset.Create` com pai Blueprint | Funciona | Filho 77,0 e pai 321,5 na mesma variável | Sim |
| Adicionar componentes | `ActorToolset.AddComponent` | Funciona | Luz com intensidade 1234 lida de volta | Sim |
| Criar variáveis e valores padrão | `BlueprintToolset.AddVariable` e objeto padrão da classe | Funciona | Valor lido de volta | Sim |
| Criar função, nós e conexões | `BlueprintDslToolset.Write` | Funciona | Função executada: `DoubleIt(21)` devolveu 42 | Não conferido à parte |
| Editar EventGraph existente | `BlueprintDslToolset.Write` e `Edit` | Funciona | Texto lido de volta com a alteração | Sim |
| Compilar Blueprint | `BlueprintToolset` | Funciona | Lista de mensagens vazia | Sim |
| Material, nós e instância | `MaterialEditingLibrary` (Python) | Funciona | Parâmetro 0,25 lido na instância | Sim |
| Criar Animation Blueprint | Fábrica via Python | Funciona, sem ferramenta dedicada | Classe gerada | Sim |
| Editar AnimGraph e máquina de estados | `AnimBlueprintDslToolset.Write` | Funciona | Estados e transição lidos de volta | Sim |
| Control Rig: criar, importar ossos, criar nó | API Python do Control Rig | Funciona | 93 ossos e nó presentes | Sim |
| Widget Blueprint | `WidgetBlueprintEditorSubsystem` | Funciona | Compilou | Sim |
| Gerar Static Mesh própria | Geometry Script via Python | Funciona | Dimensões 100 × 50 × 25 cm | Não conferido à parte |
| Salvar assets | `EditorAssetLibrary` | Funciona | 8 de 8 | Sim |
| Criar mapa, posicionar atores, salvar | `LevelEditorSubsystem`, `EditorActorSubsystem` | Funciona, com ressalva abaixo | Valor de instância 55,0 | Sim |

Criação: 14 de 14 capacidades passaram. A criação do mapa passou na primeira execução e falhou na segunda, pelo motivo descrito a seguir. Persistência: 4 de 4 verificações.

## Limitações encontradas

| Limitação | Consequência | Alternativa |
|---|---|---|
| `delete_asset` em um mapa já aberto na sessão devolve sucesso, mas o `.umap` continua no disco | Criar outro mapa no mesmo caminho falha com "An asset already exists at this location" | Conferir no disco; apagar o arquivo com o mapa fechado ou usar outro nome |
| `new_level` e `load_level` descartam o mapa aberto sem perguntar | Perda de alterações não salvas | Conferir pacotes modificados antes, como fazem os scripts do projeto |
| `AnimBlueprintDslToolset.Write` apaga os nós omitidos | Destrói um AnimGraph existente | Ler com `Read` e alterar com `Edit` |
| No DSL de Blueprint, o escopo dos eventos é `EventGraph`, não o nome do evento | Erro "scope not found" | Usar `EventGraph` |
| `ActorToolset.get_components` não aceita um Blueprint | Não lista componentes herdados | `SubobjectDataSubsystem`, que é um subsistema da engine e não do editor |
| `set_collision_enabled` em um componente é desfeito por uma edição seguinte de propriedade | A cúpula do céu do laboratório ficou com colisão e expulsava o personagem | `set_collision_profile_name` |
| Várias chamadas ficam indisponíveis enquanto o editor executa uma tarefa lenta | "Not run: the Unreal Editor is running a slow task" | Esperar e repetir |
| Uma chamada longa volta como tarefa em segundo plano | O resultado chega depois | Não iniciar outra chamada antes de recebê-lo |

## O que continua exigindo o editor fechado

Compilar C++ com ligação das DLLs. Com o editor aberto é possível apenas verificar a compilação (`-CompileOnly`).

## Regras de uso

1. Um operador por vez no MCP.
2. Um operador por vez no PIE.
3. Conferir pacotes modificados antes de trocar de mapa ou fechar o editor.
4. Nunca escrever em `/Game`. O conteúdo próprio vai para `/HumanMotion` ou `/HumanMotionGASP`.
5. Ler de volta tudo que for escrito.
