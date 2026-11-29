// Testes das operações de arquivo e utilidades (sem interface).
#include "../src/fileops.h"
#include "../src/fsutil.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void write(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
}

static QByteArray read(const QString &path)
{
    QFile f(path);
    f.open(QIODevice::ReadOnly);
    return f.readAll();
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    FileOps::setInteractive(false);
    Config &c = config();
    c.confirmDelete = c.confirmSubDel = c.confirmReplace = c.confirmMouse = c.confirmSystem = false;
    c.useTrash = false;

    QTemporaryDir tmp;
    const QString t = tmp.path();
    write(t + "/a.txt", "AAA");
    write(t + "/sub/b.txt", "BBB");
    write(t + "/sub/deep/c.txt", "CCC");
    QDir().mkpath(t + "/dest");

    // copiar arquivo para pasta
    CHECK(FileOps::run(nullptr, FileOps::Copy, {t + "/a.txt"}, t + "/dest"));
    CHECK(read(t + "/dest/a.txt") == "AAA");
    // copiar pasta recursivamente
    CHECK(FileOps::run(nullptr, FileOps::Copy, {t + "/sub"}, t + "/dest"));
    CHECK(read(t + "/dest/sub/deep/c.txt") == "CCC");
    // copiar com novo nome
    CHECK(FileOps::run(nullptr, FileOps::Copy, {t + "/a.txt"}, t + "/a2.txt"));
    CHECK(read(t + "/a2.txt") == "AAA");
    // copiar sobre si mesmo gera "Cópia de"
    CHECK(FileOps::run(nullptr, FileOps::Copy, {t + "/a.txt"}, t));
    CHECK(QFileInfo::exists(t + "/Cópia de a.txt"));
    // substituir (confirmação desligada)
    write(t + "/x.txt", "NOVO");
    write(t + "/dest/x.txt", "VELHO");
    CHECK(FileOps::run(nullptr, FileOps::Copy, {t + "/x.txt"}, t + "/dest"));
    CHECK(read(t + "/dest/x.txt") == "NOVO");
    // mover
    CHECK(FileOps::run(nullptr, FileOps::Move, {t + "/a2.txt"}, t + "/dest"));
    CHECK(!QFileInfo::exists(t + "/a2.txt") && read(t + "/dest/a2.txt") == "AAA");
    // renomear
    CHECK(FileOps::run(nullptr, FileOps::Rename, {t + "/dest/a2.txt"}, "renomeado.txt"));
    CHECK(read(t + "/dest/renomeado.txt") == "AAA");
    // link simbólico e hardlink
    CHECK(FileOps::run(nullptr, FileOps::Link, {t + "/a.txt"}, t + "/link.txt"));
    CHECK(QFileInfo(t + "/link.txt").isSymLink() && read(t + "/link.txt") == "AAA");
    CHECK(FileOps::run(nullptr, FileOps::HardLink, {t + "/a.txt"}, t + "/hard.txt"));
    CHECK(read(t + "/hard.txt") == "AAA" && !QFileInfo(t + "/hard.txt").isSymLink());
    // copiar link simbólico preserva o link
    CHECK(FileOps::run(nullptr, FileOps::Copy, {t + "/link.txt"}, t + "/dest"));
    CHECK(QFileInfo(t + "/dest/link.txt").isSymLink());
    // pasta dentro dela mesma é recusada
    CHECK(!FileOps::run(nullptr, FileOps::Copy, {t + "/sub"}, t + "/sub/deep"));
    // vários itens exigem pasta de destino
    CHECK(!FileOps::run(nullptr, FileOps::Copy, {t + "/a.txt", t + "/x.txt"}, t + "/naoexiste"));
    // excluir arquivo e pasta
    CHECK(FileOps::run(nullptr, FileOps::Delete, {t + "/dest/sub", t + "/hard.txt"}, QString()));
    CHECK(!QFileInfo::exists(t + "/dest/sub") && !QFileInfo::exists(t + "/hard.txt"));
    // criar diretório
    CHECK(FileOps::mkdir(nullptr, t + "/nova/pasta"));
    CHECK(QFileInfo(t + "/nova/pasta").isDir());

    // utilidades
    CHECK(FsUtil::matchesPattern("foto.JPG", "*.jpg"));
    CHECK(FsUtil::matchesPattern("leia-me", "*.*"));
    CHECK(FsUtil::matchesPattern("a.txt", "*.md;*.txt"));
    CHECK(!FsUtil::matchesPattern("a.txt", "*.md"));
    CHECK(FsUtil::groupDigits(1234567) == "1.234.567");
    CHECK(FsUtil::shortSize(516) == "516 bytes");
    CHECK(FsUtil::shortSize(1321) == "1,29KB");
    CHECK(FsUtil::shortSize(qint64(124) * 1024 * 1024 * 1024) == "124GB");
    CHECK(FsUtil::parentOf("/a/b/") == "/a");
    CHECK(FsUtil::parentOf("/a") == "/");

    QString err;
    const QVector<FileEntry> list = FsUtil::readDir(t, "*", ATTR_DEFAULT, SORT_NAME, &err);
    CHECK(err.isEmpty());
    CHECK(!list.isEmpty() && list[0].isUp);
    bool dirsFirst = true, seenFile = false;
    for (const FileEntry &e : list) {
        if (e.isUp) continue;
        if (!e.isDir) seenFile = true;
        else if (seenFile) dirsFirst = false;
    }
    CHECK(dirsFirst);
    const QVector<FileEntry> noUp = FsUtil::readDir(t, "*", ATTR_DEFAULT, SORT_NAME, &err, false);
    CHECK(noUp.isEmpty() || !noUp[0].isUp);

    if (failures)
        std::fprintf(stderr, "%d falha(s)\n", failures);
    else
        std::printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
