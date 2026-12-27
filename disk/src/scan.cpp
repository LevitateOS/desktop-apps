#include "scan.h"

#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <unordered_set>
#include <utility>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

const qint64 ownEntry = 1 << 20; // a file this big or bigger is shown by itself

struct FileKeyHash {
    size_t operator()(const std::pair<dev_t, ino_t> &k) const noexcept
    {
        return std::hash<uint64_t>{}(uint64_t(k.first)) ^ (std::hash<uint64_t>{}(uint64_t(k.second)) * 0x9e3779b97f4a7c15ULL);
    }
};

struct Walk {
    bool apparent;
    dev_t device;
    std::unordered_set<std::pair<dev_t, ino_t>, FileKeyHash> linked; // files with several names, counted once
    std::atomic<qint64> *files, *bytes;
    QStringList *unreadable;
    const QThread *thread;
    QSet<QString> mounted; // places below the root where something is mounted, spelled as walked
};

// Where the system has something mounted, from /proc/self/mountinfo (its fifth field,
// which writes a space, tab, newline and backslash as \ooo).
QStringList mountPoints()
{
    QStringList places;
    QFile file(QStringLiteral("/proc/self/mountinfo"));
    if (!file.open(QIODevice::ReadOnly))
        return places;
    for (const QByteArray &line : file.readAll().split('\n')) {
        const QByteArray field = line.split(' ').value(4);
        QByteArray place;
        for (qsizetype i = 0; i < field.size(); ++i) {
            if (field[i] == '\\' && i + 3 < field.size()) {
                place += char(field.mid(i + 1, 3).toInt(nullptr, 8));
                i += 3;
            } else {
                place += field[i];
            }
        }
        if (!place.isEmpty())
            places << QFile::decodeName(place);
    }
    return places;
}

void sortBiggestFirst(Node *node)
{
    std::sort(node->children.begin(), node->children.end(),
              [](const std::unique_ptr<Node> &a, const std::unique_ptr<Node> &b) { return a->bytes > b->bytes; });
}

// `fd` is the open folder; it is closed here.
void walk(int fd, Node *node, const QString &path, Walk &w)
{
    DIR *dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        *w.unreadable << path;
        return;
    }
    qint64 smallBytes = 0, smallFiles = 0, smallUsed = 0;
    while (dirent *entry = readdir(dir)) {
        const char *name = entry->d_name;
        if (!std::strcmp(name, ".") || !std::strcmp(name, ".."))
            continue;
        if (w.thread->isInterruptionRequested())
            break;
        // Left out before it is touched: asking about a network folder that cannot be
        // reached never returns.
        if (!w.mounted.isEmpty() && w.mounted.contains(path + QLatin1Char('/') + QFile::decodeName(name)))
            continue;
        struct stat st;
        if (fstatat(dirfd(dir), name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;

        if (S_ISDIR(st.st_mode)) {
            if (st.st_dev != w.device)
                continue; // another filesystem is mounted here
            auto child = std::make_unique<Node>();
            child->name = QFile::decodeName(name);
            child->dir = true;
            child->parent = node;
            const int below = openat(dirfd(dir), name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            const QString childPath = path + QLatin1Char('/') + child->name;
            if (below < 0)
                *w.unreadable << childPath;
            else
                walk(below, child.get(), childPath, w);
            node->bytes += child->bytes;
            node->files += child->files;
            node->lastUsed = std::max(node->lastUsed, child->lastUsed);
            node->children.push_back(std::move(child));
            continue;
        }

        if (!std::strcmp(name, "CACHEDIR.TAG"))
            node->markers |= Node::CacheTag;
        else if (!std::strcmp(name, "CMakeCache.txt"))
            node->markers |= Node::CMakeCache;
        else if (!std::strcmp(name, "CMakeLists.txt"))
            node->markers |= Node::CMakeLists;
        else if (!std::strcmp(name, "Cargo.toml"))
            node->markers |= Node::CargoToml;
        else if (!std::strcmp(name, "package.json"))
            node->markers |= Node::PackageJson;

        if (st.st_nlink > 1 && !w.linked.insert({st.st_dev, st.st_ino}).second)
            continue;
        const qint64 size = w.apparent || !S_ISREG(st.st_mode) ? qint64(st.st_size) : qint64(st.st_blocks) * 512;
        const qint64 used = std::max(qint64(st.st_atime), qint64(st.st_mtime));
        if (size >= ownEntry) {
            auto child = std::make_unique<Node>();
            child->name = QFile::decodeName(name);
            child->bytes = size;
            child->files = 1;
            child->lastUsed = used;
            child->parent = node;
            node->children.push_back(std::move(child));
        } else {
            smallBytes += size;
            ++smallFiles;
            smallUsed = std::max(smallUsed, used);
        }
        node->bytes += size;
        node->lastUsed = std::max(node->lastUsed, used);
        ++node->files;
        ++*w.files;
        *w.bytes += size;
    }
    closedir(dir);

    if (smallFiles) {
        auto small = std::make_unique<Node>();
        small->name = QStringLiteral("(%1 small files)").arg(smallFiles);
        small->aggregate = true;
        small->bytes = smallBytes;
        small->files = smallFiles;
        small->lastUsed = smallUsed;
        small->parent = node;
        node->children.push_back(std::move(small));
    }
    sortBiggestFirst(node);
}

} // namespace

QString Node::path() const
{
    if (!parent)
        return name;
    const QString above = parent->path();
    return above.isEmpty() ? name : above + QLatin1Char('/') + name;
}

qint64 Node::newest() const
{
    return lastUsed;
}

Scanner::Scanner(const QStringList &roots, bool apparent, QObject *parent,
                 std::function<void(Node *)> postProcess)
    : QThread(parent)
    , roots_(roots)
    , apparent_(apparent)
    , postProcess_(std::move(postProcess))
{
}

void Scanner::run()
{
    // Lower I/O priority to idle so background disk walks never starve desktop I/O.
#ifdef SYS_ioprio_set
    constexpr int ioprioWhoProcess = 1;
    constexpr int ioprioClassIdle = 3;
    syscall(SYS_ioprio_set, ioprioWhoProcess, 0, ioprioClassIdle << 13);
#endif
    auto top = std::make_shared<Node>();
    top->dir = true;
    const QStringList mounts = mountPoints();
    for (const QString &root : roots_) {
        const QByteArray local = QFile::encodeName(root);
        struct stat st;
        const int fd = open(local.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd < 0 || fstat(fd, &st) != 0) {
            if (fd >= 0)
                close(fd);
            unreadable_ << root;
            continue;
        }
        auto child = std::make_unique<Node>();
        child->name = root;
        child->dir = true;
        child->parent = top.get();
        Walk w{apparent_, st.st_dev, {}, &files_, &bytes_, &unreadable_, this, {}};
        // The system names them by their real path; the root may be reached through a link.
        const QString real = QFileInfo(root).canonicalFilePath() + QLatin1Char('/');
        for (const QString &place : mounts)
            if (place.startsWith(real))
                w.mounted.insert(root + QLatin1Char('/') + place.mid(real.size()));
        walk(fd, child.get(), root, w);
        top->bytes += child->bytes;
        top->files += child->files;
        top->lastUsed = std::max(top->lastUsed, child->lastUsed);
        top->children.push_back(std::move(child));
    }
    sortBiggestFirst(top.get());
    if (postProcess_ && !isInterruptionRequested())
        postProcess_(top.get());
    tree_ = top;
}
