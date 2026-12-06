// SPDX-License-Identifier: GPL-3.0-only
// Project-owned launcher core. Adapter between the tested UpdateManager (which
// verifies an HMAC-signed manifest) and the small UpdateSource interface the
// startup wiring talks to.
#pragma once

#include "app/AppStartup.h"
#include "core/UpdateManager.h"

#include <QString>

// Keeps UpdateManager out of AppStartup and out of main.cpp, so neither has to
// know about network details or signing. The signing key is supplied by the
// caller (build configuration), never hardcoded here.
class UpdateManagerSource : public AppStartup::UpdateSource
{
    Q_OBJECT
public:
    explicit UpdateManagerSource(QObject *parent = nullptr);

    void setEndpoints(const QString &backendBase, const QString &currentVersion);
    void setSigningKey(const QString &key);

    // True when a signing key was supplied. A check without a key can only
    // fail, so the caller uses this to decide whether to check at all.
    [[nodiscard]] bool hasSigningKey() const;

    void check() override;

private:
    UpdateManager m_manager;
    bool m_hasKey = false;
};
