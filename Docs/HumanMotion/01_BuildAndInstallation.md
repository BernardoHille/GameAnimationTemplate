# Compilação e instalação

## Pré-requisitos

- Unreal Engine 5.9.0.
- Game Animation Sample para 5.9, obtido da Epic.
- Visual Studio 2022 com o componente de ferramentas C++ (MSVC 14.44) e Windows SDK.
- Git com Git LFS. Sem `git lfs pull`, os `.uasset` são só ponteiros de texto e o editor não os abre.

## Instalar sobre o template

1. Feche o editor.
2. Copie `Plugins/HumanMotion`, `Plugins/HumanMotionGASP`, `Tools` e `Docs` para a raiz do projeto. `Docs` contém o manifesto usado pelas ferramentas de integridade e de publicação.
3. Compile com o comando abaixo.
4. Abra o projeto.

O projeto original é somente Blueprint e continua assim: não é preciso criar uma pasta `Source`. O UnrealBuildTool gera um alvo temporário em `Intermediate/Source` porque há plugins com código. Os dois plugins usam `EnabledByDefault`, então o `.uproject` não muda.

## Compilar

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Build-HumanMotion.ps1
```

O script localiza a engine pelo `EngineAssociation` do `.uproject`. Se ela não estiver registrada, informe `-EngineRoot`.

| Código de saída | Significado |
|---|---|
| 0 | Sucesso (inclusive quando nada mudou) |
| 6 | Erro de compilação ou ligação |
| 8 | Erro em `.Build.cs` ou `.uplugin` |

Com o editor aberto é possível apenas verificar a compilação de um módulo, sem ligar:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Build-HumanMotion.ps1 -CompileOnly HumanMotion
```

Para gerar as DLLs, **feche o editor**: ele as mantém bloqueadas. Não use Live Coding para mudanças em `UCLASS`, `USTRUCT`, `UPROPERTY` ou construtores.

## Abrir o editor com MCP

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Start-Editor.ps1
```

O script abre o laboratório, inicia o servidor MCP com o argumento `-ModelContextProtocolStartServer` e espera a porta 8000. Nenhuma configuração é gravada. Ele se recusa a abrir uma segunda instância do mesmo projeto.

## Reconstruir o conteúdo próprio

Os assets são versionados, mas podem ser refeitos por script, nesta ordem. Cada arquivo só define `build()`, que precisa ser chamada. Troque `CAMINHO` pelo caminho completo do script, entre aspas.

1. Personagem, GameMode, perfis e HUD, no console Python do editor ou pela ferramenta `execute_python` do MCP:

   ```python
   g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); g['build']()
   ```

2. Laboratório, pelo `execute_python`, porque a função é assíncrona e o console não aceita `await`:

   ```python
   g = {'__file__': CAMINHO}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['build']()
   ```

3. Locomoção, também pelo `execute_python`, sempre depois dos outros dois:

   ```python
   g = {'__file__': CAMINHO}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['build'](call_tool)
   ```


| Script | Resultado |
|---|---|
| `Tools/Unreal/build_integration.py` | Personagem, GameMode, perfis e HUD |
| `Tools/Unreal/build_lab.py` | Materiais, malhas e o mapa do laboratório |
| `Tools/Unreal/build_locomotion.py` | Perfis de locomoção, conjunto de movimento, Animation Blueprints, componentes do personagem e a comparação lado a lado do laboratório |

`build_lab.py` refaz somente os atores com a tag `HM.Generated`. O que for colocado à mão no mapa é preservado. Malhas e materiais que já existem são reaproveitados; para refazer um deles, apague-o antes.

## Problemas comuns

| Sintoma | Causa e solução |
|---|---|
| "Missing modules" ao abrir | As DLLs não foram compiladas para esta engine. Feche e compile |
| `LNK1104` na ligação | O editor está aberto. Feche-o |
| Assets do plugin não abrem | Falta `git lfs pull` |
| O mapa abre com outro personagem | O template não está na mesma versão, ou `BP_HM_GameMode` não carregou. Veja o Output Log |
| O personagem desliza na primeira execução | Os índices de Pose Search ainda estão sendo construídos. Espere terminar. Os testes esperam até 90 s; se terminarem como `Blocked`, rode de novo depois |
