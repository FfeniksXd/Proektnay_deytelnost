#pragma once

#include "GameDirectory.h"
#include "QtLanBrowser.h"
#include "QtScheduler.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

class LanGameCatalog {
public:
    LanGameCatalog()
        : directory_(scheduler_),
          browser_(directory_) {}

    ~LanGameCatalog() {
        directory_.setOnChanged({});
        browser_.stop();
    }

    LanGameCatalog(const LanGameCatalog&) = delete;
    LanGameCatalog& operator=(const LanGameCatalog&) = delete;

    bool start(quint16 port = discovery::kDefaultPort) {
        return browser_.start(port);
    }

    void stop() {
        browser_.stop();
        directory_.clear();
    }

    std::vector<FoundGame> games() const {
        return directory_.games();
    }

    std::vector<FoundGame> findByName(
        const std::string& query) const {

        return directory_.findByName(query);
    }

    void setOnChanged(std::function<void()> callback) {
        directory_.setOnChanged(std::move(callback));
    }

    QString errorString() const {
        return browser_.errorString();
    }

    quint16 port() const {
        return browser_.port();
    }

private:
    QtScheduler scheduler_;
    GameDirectory directory_;
    QtLanBrowser browser_;
};