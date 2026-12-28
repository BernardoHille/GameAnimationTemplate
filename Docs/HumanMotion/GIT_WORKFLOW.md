# Fluxo de Git

Vale para todas as sessões de trabalho, desde a LD04.0 (28/12/2026). É pensado para uma pessoa desenvolvendo sozinha. O que pode ser publicado, e por quê, está em [09_GitAndRecovery.md](09_GitAndRecovery.md).

## Regras

1. `main` é a versão estável. Não se trabalha direto nela.
2. Cada etapa usa uma branch: `feature/ld04-1-integration`, `feature/ld04-2-environment`, `feature/ld04-3-gameplay-validation`.
3. Commits pequenos, um assunto por vez, depois de uma mudança que funciona. Mensagem semântica em português.
4. Adicione arquivos pelo nome e confira a lista. Sem `git add .`, `git add -A` nem `git add -f`.
5. Push da branch de trabalho a cada checkpoint relevante, no mínimo ao fim de cada sessão. Não acumule dezenas de commits locais.
6. Etapa concluída com os testes passando: merge na `main` com `--no-ff`, push e tag anotada quando for uma versão.
7. Só é sucesso depois de conferir o remoto. Se um push falhar, diga quais commits continuam só locais.
8. Uma etapa nova não começa com alterações da anterior sem commit ou sem documentação. Arquivos locais do proprietário são preservados.

Nunca: `push --force`, `push --force-with-lease`, `reset --hard`, `git clean`, apagar branch, mover ou sobrescrever tag, reescrever histórico publicado, mudar a visibilidade do repositório. Se o remoto tiver commits que o local não tem, pare, preserve os dois e mostre o diagnóstico.

## Ciclo de uma etapa

**Feche o editor antes de `git switch` e de `git merge`.** Trocar de branch apaga e recria arquivos em `Plugins`, que o editor mantém abertos.

Começar, com `git status` limpo:

```powershell
git fetch origin
```

```powershell
git switch main
```

```powershell
git merge --ff-only origin/main
```

```powershell
git switch -c feature/ld04-1-integration
```

A cada checkpoint, depois de `git add <arquivos>`:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-PublishSafety.ps1
```

```powershell
git commit
```

```powershell
git push -u origin HEAD
```

Para concluir, com os testes de "Uma alteração está pronta quando" do `CLAUDE.md` aprovados:

```powershell
git switch main
```

```powershell
git merge --no-ff feature/ld04-1-integration
```

```powershell
git push origin main
```

Conferir: os dois comandos têm de mostrar o mesmo commit.

```powershell
git rev-parse main
```

```powershell
git ls-remote origin refs/heads/main
```

## Versões

Tag anotada `vMAIOR.MENOR.CORREÇÃO`, igual ao `VersionName` dos dois `.uplugin`. Antes de criar, confira se já existe com `git ls-remote --tags origin`. As tags `humanmotion-fases-0-1`, `humanmotion-phase-2-complete` e `humanmotion-phase-2-1` são anteriores a esta convenção e ficam como estão.

## O que vai para onde

| Classe | Exemplos | Destino |
|---|---|---|
| A. Texto próprio | C++, Python, PowerShell, documentação | Git comum, neste repositório |
| B. Binário próprio | `.uasset` e `.umap` de `/HumanMotion` e `/HumanMotionGASP` | Git LFS, neste repositório |
| C. Dependência externa | Unreal Engine, Game Animation Sample | Baixada da Epic por quem instala. Nunca aqui |
| D. Gerado | `Binaries`, `Intermediate`, `DerivedDataCache`, a maior parte de `Saved` | Não versionado: é recompilado |
| E. Pesado ou local | Gravações, logs, telemetria, `Audit`, pacotes de revisão, backups | Backup em disco. Nunca aqui |

Conteúdo do jogo que usa esta tecnologia (cenários, texturas, materiais de terceiros) **não entra neste repositório**, que é público. Ele tem repositório próprio e privado, e nenhum *remote* privado é configurado aqui: um push no lugar errado publicaria os assets.

O LFS do GitHub tem cota por conta, e downloads de um repositório público contam na cota do dono. Antes de enviar binários novos, veja o total com `git lfs ls-files --size`.
