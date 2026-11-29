// Bitmaps originais do winfile (wbbitmap.bmp, toolbar.bmp, xtratool.bmp),
// com as cores "mágicas" trocadas pelas cores do sistema como em LoadBitmaps().
#pragma once

#include <QCursor>
#include <QIcon>
#include <QPixmap>

// Índices na "mondo bitmap" (winfile.h)
enum BitmapIndex {
    BM_IND_APP = 0,
    BM_IND_DOC = 1,
    BM_IND_FIL = 2,
    BM_IND_RO = 3,
    BM_IND_DIRUP = 4,
    BM_IND_CLOSE = 5,
    BM_IND_CLOSEPLUS = 6,
    BM_IND_OPEN = 7,
    BM_IND_OPENPLUS = 8,
    BM_IND_OPENMINUS = 9,
    BM_IND_CLOSEMINUS = 10,
    BM_IND_CLOSEDFS = 11,
    BM_IND_OPENDFS = 12,
    BM_IND_CLOSEREPARSE = 15,
    BM_IND_OPENREPARSE = 16,
    BM_IND_FILREPARSE = 17,
};

// Tipos de unidade, na ordem das imagens (GetDriveOffset)
enum DriveKind { DriveCDRom = 0, DriveRemovable = 1, DriveFixed = 2, DriveRam = 3, DriveNet = 4, DriveNetOff = 5,
                 DrivePlace = 6 /* atalho do Dolphin na lista de unidades */ };

namespace Bitmaps {
void reload();                                  // após troca de esquema de cores
const QPixmap &file(int index, bool selected);  // 16x16
const QPixmap &drive(int kind);                 // 23x14
const QPixmap &miniDrive(int kind, bool selected); // 16x9 (lista de unidades)
QIcon toolButton(int index);                    // 0..13 toolbar.bmp, 14..30 xtratool.bmp
QIcon appIcon();
QPixmap windowIcon(const char *name);           // wfdir / wftree / wftrdir
QCursor dragCursor(bool copy, bool multiple, int kind = 0); // kind: 0 mover/copiar, 1 link, 2 hardlink
}
