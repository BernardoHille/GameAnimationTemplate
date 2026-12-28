# Restaurar o projeto

O GitHub guarda o trabalho próprio: código, assets próprios, ferramentas e documentação. **Ele sozinho não reconstrói o projeto**: faltam o template da Epic, que não pode ser redistribuído, e os arquivos só locais listados no fim.

## A partir do GitHub, em outra máquina

1. Instale a Unreal Engine 5.9.0, o Visual Studio 2022 com C++, o Git e o Git LFS. Versões no [README](../../README.md#requisitos).
2. Crie um projeto a partir do Game Animation Sample para 5.9, obtido da Epic. Feche o editor.
3. Clone em outra pasta, com os objetos LFS:

   ```powershell
   git clone https://github.com/BernardoHille/GameAnimationTemplate.git
   ```

   ```powershell
   git -C GameAnimationTemplate lfs pull
   ```

4. Confira. O segundo comando não pode acusar objeto ausente:

   ```powershell
   git -C GameAnimationTemplate fsck
   ```

   ```powershell
   git -C GameAnimationTemplate lfs fsck
   ```

5. Copie `Plugins`, `Tools`, `Docs`, `CLAUDE.md` e `README.md` para a raiz do projeto. Para continuar desenvolvendo, copie também `.git`, `.gitignore` e `.gitattributes`: a raiz do projeto passa a ser o repositório, e a lista de permissão mantém os arquivos da Epic de fora.
6. Compile e abra como em [01_BuildAndInstallation.md](01_BuildAndInstallation.md).
7. Rode `HumanMotion.Core` e, depois que os índices de Pose Search terminarem, alguns testes de `HumanMotion.Gameplay`.

O `Test-Integrity.ps1` compara com o template de 25/12/2026. Numa instalação nova, siga a nota sobre manifesto próprio em [09_GitAndRecovery.md](09_GitAndRecovery.md).

## A partir de um backup completo

É o caminho mais curto na mesma máquina e o único que traz os resultados de testes.

1. Confira o backup contra o `manifest_sha256.csv` que o acompanha.
2. Copie a pasta do projeto para um caminho curto, num SSD. Não abra o editor direto no backup: ele grava arquivos.
3. `Binaries` e `Intermediate` podem ser recompilados. `DerivedDataCache` é refeito ao abrir.
4. Abra o projeto e rode os mesmos testes do passo 7.

Para voltar um arquivo só, copie-o do backup, ou use `git restore <arquivo>` se ele for versionado. Não use `reset --hard` nem `clean`.

## O que o GitHub não tem

| Conteúdo | Como recuperar |
|---|---|
| Template da Epic (`Content`, `Config`, `.uproject`) | Baixar da Epic, ou backup |
| `Audit`, com a auditoria do template | Só backup |
| `Saved/HumanMotion`: telemetria, relatórios, evidências, vídeos finais | Só backup |
| Pacotes de revisão `HumanMotion_Phase_*.zip` | Só backup |
| Frames PNG das gravações antigas | Só o arquivo em disco. Os vídeos finais não dependem deles |
| `Binaries`, `Intermediate`, `DerivedDataCache` | Recompilar |
