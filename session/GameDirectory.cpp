#include "GameDirectory.h"
#include "GameName.h"
#include <algorithm>

GameDirectory::GameDirectory(IScheduler& scheduler, int expireMs, int sweepMs)
    : scheduler_(scheduler), expireMs_(expireMs), sweepMs_(sweepMs) {}

GameDirectory::~GameDirectory() {
    if (sweepTimer_ != 0) scheduler_.cancel(sweepTimer_);
}

void GameDirectory::setOnChanged(std::function<void()> callback) {
    onChanged_ = std::move(callback);
}

void GameDirectory::notifyChanged() {
    auto callback = onChanged_;   // копия: обработчик может заменить сам себя
    if (callback) callback();
}

void GameDirectory::onAnnouncement(const std::string& senderAddress,
                                   const discovery::Announcement& a) {
    const auto key = std::make_pair(senderAddress, a.tcpPort);
    const std::int64_t now = scheduler_.nowMs();

    bool changed = false;
    auto it = games_.find(key);
    if (it != games_.end()) {
        FoundGame& g = it->second;
        changed = g.name != a.name || g.boardSize != a.boardSize || g.winLength != a.winLength ||
                  g.misere != a.misere || g.open != a.open;
        g.name = a.name;
        g.boardSize = a.boardSize;
        g.winLength = a.winLength;
        g.misere = a.misere;
        g.open = a.open;
        g.lastSeenMs = now;
    } else {
        if (games_.size() >= kMaxEntries) return;   // каталог полон: новые игнорируем
        FoundGame g;
        g.name = a.name;
        g.address = senderAddress;
        g.port = a.tcpPort;
        g.boardSize = a.boardSize;
        g.winLength = a.winLength;
        g.misere = a.misere;
        g.open = a.open;
        g.lastSeenMs = now;
        games_[key] = g;
        changed = true;
    }

    ensureSweep();
    if (changed) notifyChanged();
}

std::vector<FoundGame> GameDirectory::games() const {
    std::vector<FoundGame> result;
    for (const auto& entry : games_) result.push_back(entry.second);
    std::sort(result.begin(), result.end(), [](const FoundGame& a, const FoundGame& b) {
        if (a.open != b.open) return a.open;                       // ждущие соперника выше
        const std::string fa = gamename::fold(a.name);
        const std::string fb = gamename::fold(b.name);
        if (fa != fb) return fa < fb;
        if (a.address != b.address) return a.address < b.address;
        return a.port < b.port;
    });
    return result;
}

std::vector<FoundGame> GameDirectory::findByName(const std::string& query) const {
    const std::string foldedQuery = gamename::fold(query);
    std::vector<FoundGame> result;
    for (const FoundGame& g : games()) {   // games() уже отсортирован: ждущие выше, затем по названию
        if (gamename::contains(g.name, query)) result.push_back(g);
    }
    // Внутри групп «ждёт / занята» точные совпадения поднимаем выше частичных
    std::stable_sort(result.begin(), result.end(), [&](const FoundGame& a, const FoundGame& b) {
        if (a.open != b.open) return a.open;
        const bool ea = gamename::fold(a.name) == foldedQuery;
        const bool eb = gamename::fold(b.name) == foldedQuery;
        return ea && !eb;
    });
    return result;
}

void GameDirectory::clear() {
    const bool had = !games_.empty();
    games_.clear();
    if (sweepTimer_ != 0) {
        scheduler_.cancel(sweepTimer_);
        sweepTimer_ = 0;
    }
    if (had) notifyChanged();
}

// Периодически убираем игры, о которых давно ничего не слышно. Таймер работает,
// только пока в каталоге что-то есть.
void GameDirectory::ensureSweep() {
    if (sweepTimer_ != 0 || games_.empty()) return;
    sweepTimer_ = scheduler_.scheduleAfter(sweepMs_, [this] {
        sweepTimer_ = 0;
        sweep();
        ensureSweep();
    });
}

void GameDirectory::sweep() {
    const std::int64_t now = scheduler_.nowMs();
    bool removed = false;
    for (auto it = games_.begin(); it != games_.end();) {
        if (now - it->second.lastSeenMs >= expireMs_) {
            it = games_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (removed) notifyChanged();
}