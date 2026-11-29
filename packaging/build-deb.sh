#!/usr/bin/env bash
#
# build-deb.sh - gera o pacote Debian do winfile-qt (Gerenciador de Arquivos)
#
# Instala em /usr (binário, entrada .desktop e ícones). Não mexe nas
# configurações do usuário (~/.config/winfile-qt/winfile.ini).
#
# Uso:  packaging/build-deb.sh            -> dist/winfile-qt_<versão>-<revisão>_<arq>.deb
#       REVISION=2 packaging/build-deb.sh
#
# Instalar:    sudo apt install ./dist/winfile-qt_<versão>-<revisão>_<arq>.deb
# Desinstalar: sudo apt remove winfile-qt

set -euo pipefail
umask 022   # o dpkg-deb exige 0755 nas pastas do pacote

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${ROOT}/build-deb"
STAGE="${BUILD}/stage"
DIST="${ROOT}/dist"
PKG="winfile-qt"
VERSION="$(sed -n 's/^project(winfile-qt VERSION \([^ ]*\) .*/\1/p' "${ROOT}/CMakeLists.txt")"
REVISION="${REVISION:-1}"
ARCH="$(dpkg --print-architecture)"
DEBVERSION="${VERSION}-${REVISION}"
DEBFILE="${DIST}/${PKG}_${DEBVERSION}_${ARCH}.deb"

echo "-- Compilando ${PKG} ${DEBVERSION} (${ARCH})"
cmake -S "${ROOT}" -B "${BUILD}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr > /dev/null
cmake --build "${BUILD}" -j "$(nproc)"
QT_QPA_PLATFORM=offscreen "${BUILD}/test_fileops" 2> /dev/null
if [[ -x "${BUILD}/test_ui" ]]; then
    QT_QPA_PLATFORM=offscreen "${BUILD}/test_ui" 2> /dev/null
fi

echo "-- Montando"
rm -rf "${STAGE}"
DESTDIR="${STAGE}" cmake --install "${BUILD}" > /dev/null
strip --strip-unneeded "${STAGE}/usr/bin/winfile-qt"

DOC="${STAGE}/usr/share/doc/${PKG}"
mkdir -p "${DOC}"
cp "${ROOT}/README.md" "${DOC}/"
cat > "${DOC}/copyright" << EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: winfile-qt
Source: https://github.com/alexandreafz/winfile-qt

Files: *
Copyright: $(date +%Y) Alexandre Ferreira
           Microsoft Corporation (winfile original, licença MIT: bitmaps, ícones,
           cursores e medidas dos diálogos)
License: MIT

Files: res/fonts/*
Copyright: Wine project
License: LGPL-2.1+
 Fontes do pacote fonts-wine (Tahoma e MS Sans Serif do Wine). A MS Sans Serif
 foi convertida de bitmap (.fon) para TTF por tools/fon2ttf.py.
 On Debian systems, the full text of the GNU Lesser General Public License
 version 2.1 can be found in /usr/share/common-licenses/LGPL-2.1.

License: MIT
 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:
 .
 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.
 .
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
EOF
gzip -9n -c > "${DOC}/changelog.gz" << EOF
${PKG} (${DEBVERSION}) unstable; urgency=low

  * Pacote gerado por packaging/build-deb.sh.

 -- Alexandre Ferreira <113800917+alexandreafz@users.noreply.github.com>  $(date -R)
EOF

# dependências das bibliotecas compartilhadas
SHLIBDIR="$(mktemp -d)"
mkdir -p "${SHLIBDIR}/debian"
printf "Source: %s\n\nPackage: %s\nArchitecture: any\n" "${PKG}" "${PKG}" > "${SHLIBDIR}/debian/control"
DEPENDS="$(cd "${SHLIBDIR}" && dpkg-shlibdeps -O "${STAGE}/usr/bin/winfile-qt" 2>/dev/null | \
             sed -n 's/^shlibs:Depends=//p')"
rm -rf "${SHLIBDIR}"
[[ -n "${DEPENDS}" ]] || { echo "erro: dpkg-shlibdeps não achou as dependências"; exit 1; }

INSTALLED_SIZE="$(du -sk --exclude=DEBIAN "${STAGE}" | cut -f1)"
mkdir -p "${STAGE}/DEBIAN"
cat > "${STAGE}/DEBIAN/control" << EOF
Package: ${PKG}
Version: ${DEBVERSION}
Architecture: ${ARCH}
Maintainer: Alexandre Ferreira <113800917+alexandreafz@users.noreply.github.com>
Section: utils
Priority: optional
Installed-Size: ${INSTALLED_SIZE}
Depends: ${DEPENDS}
Recommends: qt6-wayland, xdg-utils, kdeconnect
Suggests: gvfs-bin | libglib2.0-bin
Description: Gerenciador de arquivos clássico (winfile) para Linux
 Porte em C++/Qt6 do winfile (código aberto, licença MIT), com o visual
 clássico dos anos 90: janelas com árvore e lista, barra de unidades,
 barra de ferramentas, os bitmaps e cursores originais e os diálogos com
 as mesmas medidas do original. Opcionalmente, visual moderno com as
 fontes e os ícones do KDE Plasma.
 .
 Copia, move, exclui (com lixeira), cria links simbólicos e hardlinks,
 pesquisa arquivos, filtra por tipo, muda permissões e arrasta e solta com
 outros programas. Interface em português do Brasil.
EOF

mkdir -p "${DIST}"
dpkg-deb --root-owner-group -Zxz --build "${STAGE}" "${DEBFILE}" > /dev/null
echo "-- Pacote: ${DEBFILE}"
dpkg-deb --info "${DEBFILE}" | sed -n '/Package:/,/Description:/p'
echo
echo "Instalar:    sudo apt install ${DEBFILE}"
echo "Desinstalar: sudo apt remove ${PKG}"
