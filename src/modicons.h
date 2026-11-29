// Ícones modernos (Opções > Ícones modernos): ícone do tema do KDE conforme o tipo
// do arquivo (PDF, CSV, foto, vídeo, APK/AAB...), em vez dos 3 bitmaps do winfile.
#pragma once

#include <QPixmap>

struct FileEntry;

namespace ModernIcons {
bool enabled();
void setEnabled(bool on);
// ícone 16x16 (lógico) para um item da lista de arquivos
QPixmap forEntry(const FileEntry &e, qreal dpr);
}
