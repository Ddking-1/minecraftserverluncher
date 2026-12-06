// SPDX-License-Identifier: GPL-3.0-only
#include "UpdateManagerSource.h"

UpdateManagerSource::UpdateManagerSource(QObject *parent)
    : AppStartup::UpdateSource(parent)
{
    connect(&m_manager, &UpdateManager::updateInfo, this,
            [this](const QString &version, const QString &url, const QString &sha256,
                   bool mandatory) { emit available(version, url, sha256, mandatory); });
    connect(&m_manager, &UpdateManager::checkFailed, this,
            [this](const QString &reason) { emit failed(reason); });
}

void UpdateManagerSource::setEndpoints(const QString &backendBase, const QString &currentVersion)
{
    m_manager.setEndpoints(backendBase, currentVersion);
}

void UpdateManagerSource::setSigningKey(const QString &key)
{
    m_hasKey = !key.isEmpty();
    m_manager.setSigningKey(key);
}

bool UpdateManagerSource::hasSigningKey() const
{
    return m_hasKey;
}

void UpdateManagerSource::check()
{
    m_manager.checkForUpdate();
}
