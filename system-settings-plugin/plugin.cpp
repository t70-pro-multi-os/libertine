/*
 * Copyright (C) 2016-2017 Canonical Ltd.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 3, as published
 * by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranties of
 * MERCHANTABILITY, SATISFACTORY QUALITY, or FITNESS FOR A PARTICULAR
 * PURPOSE.  See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "plugin.h"

#include "config.h"
#include "common/ContainerManager.h"
#include "common/ContainerAppsList.h"
#include "common/ContainerArchivesList.h"
#include "common/ContainerBindMountsList.h"
#include "common/ContainerConfigList.h"
#include "common/ContainerOperationDetails.h"
#include "common/LibertineConfig.h"
#include <memory>
#include <QQmlEngine>
#include <QQmlContext>
#include <LomiriSystemSettings/ItemBase>

using namespace LomiriSystemSettings;

class LibertineItem: public ItemBase
{
    Q_OBJECT

public:
    explicit LibertineItem(const QVariantMap &staticData, QObject *parent = 0);
    virtual ~LibertineItem() = default;

    virtual QQmlComponent* pageComponent(QQmlEngine *engine,
                                         QObject *parent = 0) override;

private:
    std::unique_ptr<LibertineConfig> config_;
    ContainerConfigList*            containers_;
    ContainerAppsList*              container_apps_;
    ContainerArchivesList*          container_archives_;
    ContainerBindMountsList*        container_bind_mounts_;
    ContainerOperationDetails*      container_operation_details_;
};

LibertineItem::
LibertineItem(const QVariantMap &staticData, QObject *parent)
  : ItemBase(staticData, parent)
  , config_(new LibertineConfig())
  , containers_(new ContainerConfigList(config_.get(), this))
  , container_apps_(new ContainerAppsList(containers_, this))
  , container_archives_(new ContainerArchivesList(containers_, this))
  , container_bind_mounts_(new ContainerBindMountsList(containers_, this))
  , container_operation_details_(new ContainerOperationDetails(this))
{
  qmlRegisterType<ContainerManagerWorker>("Libertine", 1, 0, "ContainerManagerWorker");
  qmlRegisterType<ContainerOperationDetails>("Libertine", 1, 0, "ContainerOperationDetails");
}

QQmlComponent *LibertineItem::
pageComponent(QQmlEngine *engine, QObject *parent)
{
  auto ctxt = engine->rootContext();
  ctxt->setContextProperty("containerConfigList", containers_);
  ctxt->setContextProperty("containerAppsList", container_apps_);
  ctxt->setContextProperty("containerArchivesList", container_archives_);
  ctxt->setContextProperty("containerBindMountsList", container_bind_mounts_);
  ctxt->setContextProperty("containerOperationDetails", container_operation_details_);

  auto component = new QQmlComponent(engine,
                           QUrl(LIBERTINE_PLUGIN_QML_DIR "/MainSettingsPage.qml"),
                           parent);
  return component;
}


ItemBase *LibertinePlugin::
createItem(const QVariantMap &staticData,
                                 QObject *parent)
{
  return new LibertineItem(staticData, parent);
}

#include "plugin.moc"
