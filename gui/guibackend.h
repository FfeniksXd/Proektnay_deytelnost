#pragma once

#include "GameDirectory.h"
#include "GameSession.h"

#include <QStringList>
#include <functional>
#include <memory>

enum class HostSide;

class GuiSession {
public:
    virtual ~GuiSession() = default;
    virtual IGameController& controller() = 0;
    virtual quint16 listeningPort() const { return 0; }
    virtual void resume() {}
};

struct GuiHostResult {
    std::unique_ptr<GuiSession> session;
    QString error;
};

class GuiCatalog {
public:
    virtual ~GuiCatalog() = default;
    virtual void setOnChanged(std::function<void()> changed) = 0;
    virtual bool start() = 0;
    virtual void stop() = 0;
    virtual std::vector<FoundGame> findByName(const std::string& query) const = 0;
    virtual QString errorString() const = 0;
};

class GuiBackend {
public:
    virtual ~GuiBackend() = default;
    virtual std::unique_ptr<GuiSession> newLocal(const SessionConfig& config) = 0;
    virtual std::unique_ptr<GuiSession> restoreLocal(const SessionConfig& config,
                                                     const std::vector<Position>& moves) = 0;
    virtual GuiHostResult host(const GameMode& mode, HostSide side,
                               const QString& name, quint16 port) = 0;
    virtual std::unique_ptr<GuiSession> join(const QString& address, quint16 port) = 0;
    virtual QStringList localAddresses() const = 0;
    virtual bool validGameName(const QString& name) const = 0;
    virtual std::unique_ptr<GuiCatalog> makeCatalog() = 0;
};
