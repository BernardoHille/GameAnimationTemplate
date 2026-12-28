# Versionamento e recuperação

## Regra principal

O repositório público `github.com/BernardoHille/GameAnimationTemplate` **nunca** recebe conteúdo da Epic, nem mesmo em um commit que depois seria revertido: o histórico continuaria a distribuí-lo.

Por isso o `.gitignore` é uma lista de permissões. Ele ignora tudo e libera apenas:

```
.gitignore  .gitattributes  README.md  CLAUDE.md
Docs/HumanMotion/  Tools/  Plugins/HumanMotion/  Plugins/HumanMotionGASP/
```

`Content/`, `Config/`, o `.uproject`, `Audit/`, `Saved/` e tudo que for novo na raiz ficam de fora até serem liberados de propósito.

## Verificar antes de publicar

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-PublishSafety.ps1
```

O script lê o conteúdo de **todas as versões de todos os arquivos** do histórico das branches locais, mais o que já foi adicionado com `git add`. Reprova se encontrar caminho fora da lista, arquivo idêntico a um original da Epic (por SHA-256), asset fora do LFS, binário de compilação, credencial, dado pessoal ou e-mail de autor fora do endereço `noreply` do GitHub. Um arquivo que entrou em um commit e saiu no seguinte também é encontrado. O que ainda não passou por `git add` não é examinado.

## Git LFS

`*.uasset`, `*.umap`, `*.fbx`, `*.glb`, `*.gltf`, `*.blend`, `*.wav` e `*.exr` próprios vão para o LFS. Imagens da documentação são binários comuns.

A configuração foi feita só neste repositório (`git lfs install --local`, `core.longpaths`, e-mail `noreply`). A configuração global do Git não foi alterada.

## Branches

`main` é a versão estável e cada etapa tem a sua branch. Regras, comandos e versões em [GIT_WORKFLOW.md](GIT_WORKFLOW.md).

## Publicação

O proprietário autorizou a publicação do conteúdo próprio em 28/12/2026, na LD04.0. Além do verificador, o primeiro envio teve uma revisão do conteúdo de todos os objetos LFS do histórico, que o verificador não abre: nenhum continha credencial ou dado pessoal, e os Blueprints derivados são filhos dos da Epic, não cópias. Repita essa revisão se um asset novo não for gerado pelos scripts de `Tools/Unreal`.

O repositório é público e não tem licença, o que significa "todos os direitos reservados". Escolher uma licença é decisão do proprietário.

## Integridade do original

`Docs/HumanMotion/Integrity/original_manifest_sha256.csv` guarda caminho, tamanho e SHA-256 dos 3.909 arquivos do projeto original antes de qualquer trabalho. Ele contém somente nomes e resumos criptográficos, não o conteúdo.

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-Integrity.ps1
```

Saída 0 significa que nada foi modificado nem removido.

O manifesto descreve este projeto. Ele inclui o `.mcp.json` desta máquina, que não faz parte do template, e o `GameAnimationTemplate.uproject`. Em outra instalação eles podem aparecer como `REMOVIDO`, e a saída é 1. Nesse caso, gere um manifesto próprio logo após criar o projeto e compare com ele:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\New-IntegrityManifest.ps1 -OutFile Saved\HumanMotion\manifesto_local.csv
```

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-Integrity.ps1 -Manifest Saved\HumanMotion\manifesto_local.csv
```

Não substitua o manifesto de `Docs`: `Test-PublishSafety.ps1` usa os resumos dele para reconhecer arquivos da Epic.

## Backup

O caminho para reconstruir o projeto está em [RESTORE_INSTRUCTIONS.md](RESTORE_INSTRUCTIONS.md). Há uma cópia completa do estado original fora do projeto, em `Documentos\HumanMotion_Backups\GameAnimationTemplate_5.9_original_2026-12-25`, conferida arquivo a arquivo contra o manifesto.

### Voltar ao original

1. Feche o editor.
2. Para remover o HumanMotion, mova `Plugins/HumanMotion` e `Plugins/HumanMotionGASP` para fora do projeto. O template volta a ser exatamente o original.
3. Se algum arquivo original tiver sido alterado, `Test-Integrity.ps1` diz qual. Copie esse arquivo do backup.

### Recuperar trabalho próprio

Tudo que é próprio está no Git. Prefira `git restore <arquivo>` ou um novo branch a partir de um commit anterior. Não use `reset --hard`, `clean` nem `push --force` neste repositório.
