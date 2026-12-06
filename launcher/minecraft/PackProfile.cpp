// SPDX-License-Identifier: GPL-3.0-only
#include "PackProfile.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonObject>

#include "MinecraftInstance.h"
#include "core/InstancePersistence.h"

PackProfile::PackProfile(MinecraftInstance *instance, QObject *parent)
    : QAbstractListModel(parent), m_instance(instance)
{
}

int PackProfile::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_components.size();
}

QVariant PackProfile::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_components.size())
        return QVariant();

    const Component &c = m_components.at(index.row());
    switch (role) {
    case PackProfileRoles::ComponentUidRole:
        return c.uid;
    case PackProfileRoles::ComponentVersionRole:
        return c.version;
    case PackProfileRoles::ComponentNameRole:
        return c.name;
    default:
        return QVariant();
    }
}

void PackProfile::setComponents(const QVector<Component> &components)
{
    beginResetModel();
    m_components = components;
    endResetModel();
}

const QVector<Component> &PackProfile::components() const
{
    return m_components;
}

QString PackProfile::getComponentVersion(const QString &uid) const
{
    for (const Component &c : m_components) {
        if (c.uid == uid)
            return c.version;
    }
    return QString();
}

void PackProfile::setComponentVersion(const QString &uid, const QString &version)
{
    for (Component &c : m_components) {
        if (c.uid == uid) {
            c.version = version;
            emit dataChanged(index(0), index(rowCount() - 1));
            return;
        }
    }
    Component c;
    c.uid = uid;
    c.version = version;
    c.name = uid;
    beginInsertRows(QModelIndex(), m_components.size(), m_components.size());
    m_components.push_back(c);
    endInsertRows();
}

bool PackProfile::load()
{
    const QString path = m_instance->instanceRoot() + QStringLiteral("/version.json");
    QJsonObject obj;
    if (!InstancePersistence::readJsonFile(path, obj))
        return false;

    QVector<Component> components;
    const QJsonArray arr = obj.value(QStringLiteral("components")).toArray();
    for (const QJsonValue &v : arr) {
        const QJsonObject co = v.toObject();
        Component c;
        c.uid = co.value(QStringLiteral("uid")).toString();
        c.version = co.value(QStringLiteral("version")).toString();
        c.name = co.value(QStringLiteral("name")).toString(c.uid);
        if (!c.uid.isEmpty())
            components.push_back(c);
    }
    setComponents(components);

    // Launch keys owned by the launch pipeline; kept in memory only so a save
    // can merge them back untouched.
    m_mainClass = obj.value(QStringLiteral("main_class")).toString();
    m_assetIndexId = obj.value(QStringLiteral("asset_index")).toObject()
                         .value(QStringLiteral("id"))
                         .toString();
    return true;
}

QString PackProfile::mainClass() const
{
    return m_mainClass;
}

QString PackProfile::assetIndexId() const
{
    return m_assetIndexId;
}

bool PackProfile::save() const
{
    // Merge, never rebuild: read the existing file and replace only the
    // "components" key. The launch keys (libraries, asset_index, main_class,
    // client_jar) belong to other components; deleting them here would break
    // the next launch.
    const QString path = m_instance->instanceRoot() + QStringLiteral("/version.json");
    QJsonObject root;
    const bool existed = InstancePersistence::readJsonFile(path, root);
    if (!existed)
        root = QJsonObject();

    // Saving an empty profile must not fabricate a version.json. Without this
    // guard, persisting an unrelated value (for example the detected Java path
    // via MinecraftInstance::saveNow) creates a metadata file that declares no
    // libraries and no asset index. The launch then fails one step later with a
    // confusing "asset metadata missing required fields" instead of the honest
    // "missing library metadata", and the instance looks configured when it is
    // not.
    if (!existed && m_components.isEmpty())
        return true;

    QJsonArray arr;
    for (const Component &c : m_components) {
        QJsonObject co;
        co.insert(QStringLiteral("uid"), c.uid);
        co.insert(QStringLiteral("version"), c.version);
        co.insert(QStringLiteral("name"), c.name);
        arr.append(co);
    }
    root.insert(QStringLiteral("components"), arr);

    return InstancePersistence::writeJsonFile(path, root);
}
