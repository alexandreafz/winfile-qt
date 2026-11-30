# winfile-qt

**A classic two-pane file manager for Linux, written in C++/Qt6.**
**Um gerenciador de arquivos clássico, com árvore e lista, para Linux, feito em C++/Qt6.**

**Original project / Projeto original:** <https://github.com/microsoft/winfile>

[English](#english) · [Português](#português)

![winfile-qt](docs/classico.png)

---

## English

winfile-qt is a port of **[winfile](https://github.com/microsoft/winfile)**, the open-source (MIT) classic File Manager, to Linux. It
keeps the look of the early-90s file managers as faithfully as possible: MDI windows with a
directory tree and a file list, drive bar, toolbar, the original bitmaps and cursors, and dialogs
with the same measurements as the original. When you want, it can also look modern.

The interface is in **Brazilian Portuguese**.

| Classic look + modern file icons | Modern look (Plasma fonts and colors) |
|---|---|
| ![Classic look with modern icons](docs/classico-icones.png) | ![Modern look](docs/moderno.png) |

### Features

- **Faithful classic look**: original bitmaps, cursors and drawing code (tree lines, selection,
  right-aligned columns, multi-column "Name" view), classic grey colors (two schemes), the free
  *MS Sans Serif*-style bitmap font from Wine, and dialogs read from a resource file with the
  original dialog units.
- **Modern look** (*Opções > Visual moderno*): KDE Plasma fonts and color scheme (light or dark),
  hi-res icons, and the Dolphin "Places" shortcuts in the drive list.
- **Modern icons** (*Opções > Ícones modernos*): the file list shows the icon theme's icon for each
  type — PDF, CSV, spreadsheets, photos, music, video, APK/AAB, archives, packages, source code —,
  special folders, dimmed hidden files and a link arrow on symlinks. Works with either look.
- **Share** (*Disco > Compartilhar como*, or the toolbar button): the same menu as Dolphin
  (KDE Purpose) — KDE Connect, Bluetooth, e-mail, clipboard...
- Copy, move, delete (to the trash), rename, symbolic links and hard links, drag and drop with
  other programs, file search, filters by type, permissions and owner, network drives
  (`gio mount`), "Copy location" in the right-click menu, open a terminal in the current folder.
- Drives are the mount points: `~` (home), `/`, USB sticks, network shares and CDs.

### 📥 Download the package (no building needed)

1. Open the [**latest release**][release] and download `winfile-qt_….deb` under *Assets*.
2. Install it with a double click in your package installer, or in the terminal:
   ```sh
   sudo apt install ./winfile-qt_*.deb
   ```
3. Open **Gerenciador de Arquivos (winfile)** from the applications menu, or run `winfile-qt`.

Requires Debian 13 (trixie) or newer, or Ubuntu/Kubuntu 25.04 or newer. It works on any desktop;
on KDE Plasma it also follows the Plasma fonts, colors and icons. Other distributions: see below.

> [!NOTE]
> winfile-qt has **only been tested on Debian 13.8** (KDE Plasma 6). It should work on other
> distributions and versions, but they have not been tested.

### Building from source

**Debian / Ubuntu** — build a `.deb`:

```sh
packaging/build-deb.sh              # -> dist/winfile-qt_<version>-1_amd64.deb
sudo apt install ./dist/winfile-qt_*.deb
```

**Any distribution** — build with CMake:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j$(nproc)
sudo cmake --install build
```

Requirements: CMake ≥ 3.19, a C++17 compiler, Qt 6 (Widgets) and KDE Purpose 6
(`libkf6purpose-dev` on Debian). KDE Connect is optional, for sending files to your phone.

### Suggestion: Shell 3.12

To complete the retro desktop, try **[Shell 3.12](https://github.com/alexandreafz/Shell3.12)**:
program groups, minimized programs as icons and classic window borders on top of KDE Plasma 6.

### ☕ Support the project

If winfile-qt helped you, consider buying me a coffee:

<a href="https://buymeacoffee.com/alexandreafz"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy me a coffee" height="60" width="217"></a>

### Author and license

Made by **Alexandre Ferreira** — <https://github.com/alexandreafz/alexandreafz>.
Released under the [MIT License](LICENSE). Based on [winfile](https://github.com/microsoft/winfile) (MIT, see
[LICENSE-winfile-original.txt](LICENSE-winfile-original.txt)); fonts from the Wine project
(LGPL 2.1+, see [res/fonts/COPYRIGHT-wine-fonts.txt](res/fonts/COPYRIGHT-wine-fonts.txt)).

*winfile-qt is an independent project, not affiliated with or endorsed by any company.
All product names mentioned belong to their owners.*

---

## Português

O winfile-qt é um porte para Linux do **[winfile](https://github.com/microsoft/winfile)**, o Gerenciador de Arquivos clássico de código
aberto (licença MIT). Ele mantém o visual dos gerenciadores de arquivos do começo dos anos 90 o
mais fiel possível: janelas com árvore de pastas e lista de arquivos, barra de unidades, barra de
ferramentas, os bitmaps e cursores originais e os diálogos com as mesmas medidas do original.
Quando você quiser, ele também fica moderno.

A interface é em **português do Brasil**.

| Visual clássico + ícones modernos | Visual moderno (fontes e cores do Plasma) |
|---|---|
| ![Visual clássico com ícones modernos](docs/classico-icones.png) | ![Visual moderno](docs/moderno.png) |

### Recursos

- **Visual clássico fiel**: bitmaps, cursores e desenho originais (linhas da árvore, seleção,
  colunas alinhadas, modo "Nome" em várias colunas), cores clássicas em cinza (dois esquemas),
  a fonte bitmap livre do Wine no estilo *MS Sans Serif* e diálogos lidos de um arquivo de
  recursos com as unidades de diálogo originais.
- **Visual moderno** (*Opções > Visual moderno*): fontes e esquema de cores do KDE Plasma (claro ou
  escuro), ícones em alta resolução e os atalhos de "Locais" do Dolphin na lista de unidades.
- **Ícones modernos** (*Opções > Ícones modernos*): a lista de arquivos mostra o ícone do tema para
  cada tipo — PDF, CSV, planilhas, fotos, música, vídeo, APK/AAB, compactados, pacotes, código —,
  pastas especiais, ocultos esmaecidos e seta nos links. Funciona com os dois visuais.
- **Compartilhar** (*Disco > Compartilhar como*, ou o botão da barra de ferramentas): o mesmo menu
  do Dolphin (KDE Purpose) — KDE Connect, Bluetooth, e-mail, área de transferência...
- Copiar, mover, excluir (para a lixeira), renomear, links simbólicos e hardlinks, arrastar e
  soltar com outros programas, pesquisa, filtro por tipo, permissões e proprietário, unidades de
  rede (`gio mount`), "Copiar localização" no botão direito, abrir terminal na pasta atual.
- As unidades são os pontos de montagem: `~` (pasta pessoal), `/`, pendrives, rede e CD.

### 📥 Baixar o pacote (sem compilar)

1. Abra a [**última versão**][release] e baixe o `winfile-qt_….deb` em *Assets*.
2. Instale com dois cliques no instalador de pacotes, ou no terminal:
   ```sh
   sudo apt install ./winfile-qt_*.deb
   ```
3. Abra o **Gerenciador de Arquivos (winfile)** no menu de aplicativos, ou rode `winfile-qt`.

Requer Debian 13 (trixie) ou mais novo, ou Ubuntu/Kubuntu 25.04 ou mais novo. Funciona em
qualquer ambiente gráfico; no KDE Plasma também acompanha as fontes, cores e ícones do Plasma.
Outras distribuições: veja abaixo.

> [!NOTE]
> O winfile-qt **só foi testado no Debian 13.8** (KDE Plasma 6). Em outras distribuições e versões deve
> funcionar, mas não foi testado.

### Compilar a partir do código

**Debian / Ubuntu** — gere o `.deb`:

```sh
packaging/build-deb.sh              # -> dist/winfile-qt_<versão>-1_amd64.deb
sudo apt install ./dist/winfile-qt_*.deb
```

**Qualquer distribuição** — compile com o CMake:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j$(nproc)
sudo cmake --install build
```

Requisitos: CMake ≥ 3.19, compilador C++17, Qt 6 (Widgets) e KDE Purpose 6
(`libkf6purpose-dev` no Debian). O KDE Connect é opcional, para mandar arquivos ao celular.

Testes: `QT_QPA_PLATFORM=offscreen ./build/test_fileops` e `./build/test_ui`.

### Sugestão: Shell 3.12

Para completar a área de trabalho retrô, experimente o **[Shell 3.12](https://github.com/alexandreafz/Shell3.12)**:
grupos de programas, programas minimizados como ícones e bordas de janela clássicas sobre o
KDE Plasma 6.

### ☕ Apoie o projeto

Se o winfile-qt te ajudou, considere me pagar um café:

<a href="https://buymeacoffee.com/alexandreafz"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Me pague um café" height="60" width="217"></a>

### Autor e licença

Feito por **Alexandre Ferreira** — <https://github.com/alexandreafz/alexandreafz>.
Distribuído sob a [licença MIT](LICENSE). Baseado no [winfile](https://github.com/microsoft/winfile) (MIT, ver
[LICENSE-winfile-original.txt](LICENSE-winfile-original.txt)); fontes do projeto Wine
(LGPL 2.1+, ver [res/fonts/COPYRIGHT-wine-fonts.txt](res/fonts/COPYRIGHT-wine-fonts.txt)).

*O winfile-qt é um projeto independente, sem vínculo com nenhuma empresa nem endosso dela.
Os nomes de produtos citados pertencem aos seus donos.*

[release]: https://github.com/alexandreafz/winfile-qt/releases/latest
