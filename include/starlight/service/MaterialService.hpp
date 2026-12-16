#pragma once

#include "starlight/command/material/MakeMaterial.hpp"
#include "starlight/command/material/SetMaterialResource.hpp"
#include "starlight/core/WorkerPool.hpp"
#include "starlight/core/actions/SwapMaterialAction.hpp"
#include "starlight/event/MaterialSwapCommitted.hpp"
#include "starlight/event/MaterialSwapRolledBack.hpp"
#include "starlight/event/StartOfNextFrame.hpp"
#include "starlight/policy/command/ListenFor.hpp"
#include "starlight/policy/event/ListenFor.hpp"
#include "starlight/service/InitParameters.hpp"
#include "starlight/service/detail/material/SwapRetirements.hpp"

#include <star_common/Handle.hpp>
#include <star_common/HandleTypeRegistry.hpp>

namespace star::core::device
{
class DeviceContext;
}

namespace star::service
{
template <typename T>
using ListenForSetMaterialResource =
    star::policy::command::ListenFor<T, star::command::material::SetMaterialResource,
                                     star::command::material::set_material_resource::GetTypeName,
                                     &T::onSetMaterialResource>;
template <typename T>
using ListenForMakeMaterial =
    star::policy::command::ListenFor<T, star::command::material::MakeMaterial,
                                     star::command::material::make_material::GetTypeName, &T::onMakeMaterial>;
template <typename T>
using ListenForStartOfNextFrame =
    star::policy::event::ListenFor<T, star::event::StartOfNextFrame,
                                   star::event::start_of_next_frame::GetUniqueTypeName, &T::onStartOfNextFrame>;
template <typename T>
using ListenForMaterialSwapCommitted =
    star::policy::event::ListenFor<T, star::event::MaterialSwapCommitted,
                                   star::event::MaterialSwapCommitted::GetUniqueTypeName, &T::onMaterialSwapCommitted>;
template <typename T>
using ListenForMaterialSwapRolledBack =
    star::policy::event::ListenFor<T, star::event::MaterialSwapRolledBack,
                                   star::event::MaterialSwapRolledBack::GetUniqueTypeName,
                                   &T::onMaterialSwapRolledBack>;

/// @brief Material lifecycle service: creation, resource switching, and retirement.
class MaterialService
{
  public:
    using FailureMode = core::actions::SwapMaterialAction::FailureMode;

    explicit MaterialService(FailureMode defaultFailureMode = FailureMode::Terminate)
        : m_defaultFailureMode(defaultFailureMode), m_listenForSet(*this), m_listenForMake(*this),
          m_listenForFrameStart(*this), m_listenForCommitted(*this), m_listenForRollback(*this)
    {
    }
    MaterialService(const MaterialService &) = delete;
    MaterialService &operator=(const MaterialService &) = delete;
    MaterialService(MaterialService &&other) noexcept;
    MaterialService &operator=(MaterialService &&other) noexcept = delete;
    ~MaterialService() = default;

    void negotiateWorkers(core::WorkerPool &pool, job::TaskManager &tm)
    {
    }

    void setInitParameters(InitParameters &params);
    void init();
    void shutdown();

    void onMakeMaterial(command::material::MakeMaterial &cmd);
    void onSetMaterialResource(command::material::SetMaterialResource &cmd);

    /// @brief Drain retired resources whose recording gate has been reached.
    void onStartOfNextFrame(const star::event::StartOfNextFrame &event, bool &keepAlive);

    /// @brief Park the resource a committed swap replaced for deferred deletion.
    void onMaterialSwapCommitted(const star::event::MaterialSwapCommitted &event, bool &keepAlive);
    /// @brief Abandon the rolled-back swap's definition and park its rejected resource for deferred deletion.
    void onMaterialSwapRolledBack(const star::event::MaterialSwapRolledBack &event, bool &keepAlive);

  private:
    void initListeners(core::CommandBus &bus);
    void cleanupListeners(core::CommandBus &bus);
    /// @brief Deletes a rejected incoming resource record. The caller must have made the device idle.
    void deleteIncomingResource(const Handle &handle);

    FailureMode m_defaultFailureMode{FailureMode::Terminate};
    ListenForSetMaterialResource<MaterialService> m_listenForSet;
    ListenForMakeMaterial<MaterialService> m_listenForMake;
    ListenForStartOfNextFrame<MaterialService> m_listenForFrameStart;
    ListenForMaterialSwapCommitted<MaterialService> m_listenForCommitted;
    ListenForMaterialSwapRolledBack<MaterialService> m_listenForRollback;

    /// @brief Swap retirement bookkeeping: pending records and parked retired resources (see
    /// detail/material/SwapRetirements.hpp).
    detail::material::SwapRetirements m_retirements;

    core::device::DeviceContext *m_context = nullptr;
    core::device::StarDevice *m_device = nullptr;
    core::device::manager::GraphicsContainer *m_graphicsManagers = nullptr;
    core::CommandBus *m_cmdBus = nullptr;
    common::EventBus *m_evtBus = nullptr;
    bool m_listenersInitialized = false;
};
} // namespace star::service
