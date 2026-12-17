#include "starlight/service/MaterialService.hpp"

#include "core/device/DeviceContext.hpp"
#include "core/device/managers/Buffer.hpp"
#include "core/device/managers/GraphicsContainer.hpp"
#include "core/device/managers/Image.hpp"
#include "core/graphics/GPUWorkSyncInfo.hpp"
#include "core/logging/LoggingFactory.hpp"
#include "device/managers/Material.hpp"
#include "managers/ManagerRenderResource.hpp"
#include "starlight/core/condition/RegisterTransferWait.hpp"
#include "starlight/core/helper/device/DeviceHelpers.hpp"
#include "starlight/core/helper/material/MaterialHelpers.hpp"
#include "starlight/core/helper/resource/ResourceHelpers.hpp"
#include "starlight/setup/RenderResourceSetup.hpp"
#include "virtual/StarMaterial.hpp"
#include "wrappers/graphics/StarShaderInfo.hpp"

#include <cassert>
#include <chrono>
#include <exception>
#include <expected>
#include <string>
#include <utility>
#include <vector>
#include <vulkan/vulkan.hpp>

namespace
{
/// @brief Startup may wait for the conversion pipeline's first build.
constexpr std::chrono::milliseconds kInitialGateTimeout{30000};
} // namespace

namespace star::service
{
static star::Handle ResourceHandleOf(const star::StarShaderInfo::ShaderInfo &info)
{
    if (info.textureInfo.has_value())
        return info.textureInfo->handle;

    if (info.bufferInfo.has_value() && info.bufferInfo->handle.has_value())
        return *info.bufferInfo->handle;

    return star::Handle{};
}

static star::StarShaderInfo::ShaderInfo ToShaderInfo(const star::Handle &resource,
                                                     const star::core::device::manager::GraphicsContainer &managers)
{
    if (resource.getType() == managers.imageManager.getHandleType())
        return star::StarShaderInfo::TextureInfo{resource, vk::ImageLayout::eShaderReadOnlyOptimal};

    return star::StarShaderInfo::BufferInfo{resource};
}

static bool IsCompatibleIncomingHandle(const star::Handle &handle,
                                       const star::core::device::manager::GraphicsContainer &managers)
{
    if (!handle.isInitialized())
        return false;

    return handle.getType() == managers.imageManager.getHandleType() ||
           handle.getType() == managers.bufferManager.getHandleType();
}

MaterialService::MaterialService(MaterialService &&other) noexcept
    : m_defaultFailureMode(other.m_defaultFailureMode), m_listenForSet(*this), m_listenForMake(*this),
      m_listenForFrameStart(*this), m_listenForCommitted(*this), m_listenForRollback(*this),
      m_retirements(std::move(other.m_retirements)), m_context(other.m_context), m_device(other.m_device),
      m_graphicsManagers(other.m_graphicsManagers), m_cmdBus(other.m_cmdBus), m_evtBus(other.m_evtBus),
      m_listenersInitialized(false)
{
    assert(!other.m_listenersInitialized && "MaterialService must be moved before init");

    other.m_context = nullptr;
    other.m_device = nullptr;
    other.m_graphicsManagers = nullptr;
    other.m_cmdBus = nullptr;
    other.m_evtBus = nullptr;
}

void MaterialService::setInitParameters(InitParameters &params)
{
    m_context = &params.context;
    m_device = &params.device;
    m_graphicsManagers = &params.graphicsManagers;
    m_cmdBus = &params.commandBus;
    m_evtBus = &params.eventBus;
}

void MaterialService::init()
{
    assert(m_cmdBus != nullptr && m_evtBus != nullptr && "MaterialService not initialized");

    if (m_listenersInitialized)
        return;

    initListeners(*m_cmdBus);
    m_listenForFrameStart.init(*m_evtBus);
    m_listenForCommitted.init(*m_evtBus);
    m_listenForRollback.init(*m_evtBus);
    m_listenersInitialized = true;
}

void MaterialService::shutdown()
{
    if (m_evtBus != nullptr)
    {
        m_listenForFrameStart.cleanup(*m_evtBus);
        m_listenForCommitted.cleanup(*m_evtBus);
        m_listenForRollback.cleanup(*m_evtBus);
    }

    if (m_listenersInitialized && m_cmdBus != nullptr)
    {
        cleanupListeners(*m_cmdBus);
        m_listenersInitialized = false;
    }

    // Teardown backstop: releases parked retired resources while the device is idle (the engine waits for idleness
    // before services shut down, with the resource managers still alive).
    if (m_device != nullptr && m_graphicsManagers != nullptr)
        m_retirements.shutdown(*m_device, m_graphicsManagers->imageManager, m_graphicsManagers->bufferManager);
}

void MaterialService::onStartOfNextFrame(const star::event::StartOfNextFrame &event, bool &keepAlive)
{
    keepAlive = true;

    assert(m_device != nullptr && "Device should never be null. Make sure to set it in the init function");
    assert(m_graphicsManagers != nullptr && "Graphics manager pointer should not be null");

    m_retirements.drain(*m_device, m_graphicsManagers->imageManager, m_graphicsManagers->bufferManager);
}

void MaterialService::onMaterialSwapCommitted(const star::event::MaterialSwapCommitted &event, bool &keepAlive)
{
    keepAlive = true;

    // The event arrives synchronously where the swap committed, so parking is ordered exactly as before.
    event.getResults().forEach([this](const star::MaterialSwapCommitInfo &commit) {
        if (const auto record = m_retirements.takePendingSwap(commit.material); record.has_value())
            m_retirements.park(record->previousResource, record->gate);
    });
}

void MaterialService::onMaterialSwapRolledBack(const star::event::MaterialSwapRolledBack &event, bool &keepAlive)
{
    keepAlive = true;

    const auto record = m_retirements.takePendingSwap(event.getMaterial());
    if (!record.has_value())
    {
        core::logging::warning("MaterialService: rollback for a material without a pending swap record");
        return;
    }

    // The rollback reverts the swap: the unrecorded one-shot definition is abandoned and the rejected resource
    // retires once the swap's recording has executed.
    core::AbandonSwapDefinition(*m_context, record->pass, record->definition, record->gate);

    m_retirements.park(record->newResource, record->gate);
}

void MaterialService::onMakeMaterial(command::material::MakeMaterial &cmd)
{
    assert(m_graphicsManagers != nullptr);
    assert(m_context != nullptr && "MaterialService requires a DeviceContext to place one-shot work");

    // Prepare first: the definition is owned by the pass request, never by the material. A failed prep must not
    // register a transfer wait: a failed transfer never signals its timeline, which would hang the pass submission.
    setup::RenderResourceSetup::ResourcePrepDefinition definition;
    bool prepareSucceeded = true;
    if (const auto error = core::PrepareResourceDefinition(cmd.prep, *m_context, definition); error.has_value())
    {
        prepareSucceeded = false;
        core::logging::warning("MaterialService: material resource preparation failed: ", *error);
    }

    if (prepareSucceeded && !cmd.conditions.empty() &&
        cmd.conditions.waitForReady(kInitialGateTimeout) != star::core::condition::ConditionState::Ready)
    {
        // The initial material has no previous resource to keep, and MakeMaterial's reply has no failure channel.
        STAR_THROW("MaterialService: initial material readiness gate failed; aborting");
    }

    if (prepareSucceeded && cmd.commandBuffer.isInitialized())
    {
        // The pass must not submit its timeline waits until these transfer resources are CPU-published.
        for (const auto &wait : cmd.waits)
        {
            if (!core::condition::RegisterTransferWait(*m_context, cmd.commandBuffer, wait.key, wait.semaphoreRecord,
                                                       wait.stages))
            {
                core::logging::warning("MaterialService: failed to register transfer wait for material resource ",
                                       wait.key.getID());
            }
        }

        auto &record = m_context->getManagerCommandBuffer().m_manager.get(cmd.commandBuffer);
        // Initial material setup has no rollback transaction; the pass's one-shot setup owns the definition.
        record.add(std::move(definition));
    }
    else
    {
        // No pass will record this work (or the prep failed). cleanupRender assumes device idleness at teardown only,
        // so wait explicitly before releasing while the app is running.
        core::ReleasePreparedDefinitionAssumeDeviceIdle(m_device, *m_context, definition);
    }

    const Handle handle =
        m_graphicsManagers->materialManager.submit(core::device::manager::MaterialRequest{std::move(cmd.material)});
    cmd.getReply().set(handle);
}

void MaterialService::onSetMaterialResource(command::material::SetMaterialResource &cmd)
{
    assert(m_graphicsManagers != nullptr);
    assert(m_context != nullptr && "MaterialService requires a DeviceContext to place one-shot work");

    std::optional<core::graphics::SemaphoreSyncPoint> gate;

    // Rolls back whatever part of the request has already committed. Each non-null pointer is passed only once that
    // resource exists, so every rejection path can share this cleanup without touching anything it did not create.
    auto cleanupInProcessResources = [&](setup::RenderResourceSetup::ResourcePrepDefinition *preparedDefinition,
                                         const setup::RenderResourceSetup::DefinitionId *addedDefinitionId,
                                         OneTimeCommandBufferSynchronizer::WaitRegistration *registeredGpuWait,
                                         const Handle *pendingSwapMaterial, const Handle *incomingResource) -> void {
        if (addedDefinitionId != nullptr)
            core::AbandonSwapDefinition(*m_context, cmd.recordingCommandBuffer, *addedDefinitionId, gate);
        if (registeredGpuWait != nullptr)
        {
            auto &passRecord = m_context->getManagerCommandBuffer().m_manager.get(cmd.recordingCommandBuffer);
            passRecord.rollbackGPUWaitConditionOneTime(*registeredGpuWait);
        }

        if (pendingSwapMaterial != nullptr)
            if (!m_retirements.takePendingSwap(*pendingSwapMaterial).has_value())
            {
                core::logging::warning(
                    "During handling of failed material setting, failed to rollback out of pending swap material");
            }

        if (preparedDefinition != nullptr || incomingResource != nullptr)
        {
            // The transfer may have submitted GPU work. Wait through the raw device (DeviceContext::waitIdle() would
            // tear down the task manager mid-run), then free the abandoned per-make resources and the resource
            // record.
            if (preparedDefinition != nullptr)
                core::ReleasePreparedDefinitionAssumeDeviceIdle(m_device, *m_context, *preparedDefinition);
            else
                core::WaitForDeviceIdle(m_device);

            if (incomingResource != nullptr)
                deleteIncomingResource(*incomingResource);
        }
    };

    auto &materials = m_graphicsManagers->materialManager;
    auto *material = materials.getMaterial(cmd.target.material);
    if (material == nullptr)
    {
        core::logging::warning("MaterialService: SetMaterialResource for an unknown material");
        cmd.getReply().set(
            std::unexpected(exception::SwapException{.reason = exception::SwapException::Reason::UnknownMaterial,
                                                     .detail = "SetMaterialResource for an unknown material"}));
        return;
    }

    if (!IsCompatibleIncomingHandle(cmd.incoming.handle, *m_graphicsManagers))
    {
        core::logging::warning("MaterialService: incoming material resource has an unsupported handle type; rejecting");
        cmd.getReply().set(std::unexpected(
            exception::SwapException{.reason = exception::SwapException::Reason::IncompatibleResource,
                                     .detail = "incoming material resource has an unsupported handle type"}));
        return;
    }

    // Prepare first: the incoming resource's one-shot work is required by the owning pass.
    setup::RenderResourceSetup::ResourcePrepDefinition definition;
    if (const auto error = core::PrepareResourceDefinition(cmd.prep, *m_context, definition); error.has_value())
    {
        cleanupInProcessResources(&definition, nullptr, nullptr, nullptr, &cmd.incoming.handle);

        cmd.getReply().set(std::unexpected(
            exception::SwapException{.reason = exception::SwapException::Reason::PreparationFailed, .detail = *error}));
        return;
    }

    if (!cmd.recordingCommandBuffer.isInitialized())
    {
        // error state, target pass must always be initialized
        cleanupInProcessResources(&definition, nullptr, nullptr, nullptr, &cmd.incoming.handle);
        cmd.getReply().set(std::unexpected(
            exception::SwapException{.reason = exception::SwapException::Reason::UnknownCommandBufferPass,
                                     .detail = "SetMaterialResource for an unknown command buffer"}));
        return;
    }

    {
        const auto recordingInfo = core::graphics::GetRecordingSubmissionInfo(*m_context, cmd.recordingCommandBuffer);
        if (recordingInfo.gate.semaphore != VK_NULL_HANDLE && recordingInfo.gate.signalValue != 0)
            gate = recordingInfo.gate;
    }

    auto &passRecord = m_context->getManagerCommandBuffer().m_manager.get(cmd.recordingCommandBuffer);

    // GPU timeline ordering and CPU readiness are separate paths: the pass waits on the transfer timeline at
    // submission regardless of the CPU verdict, while the CPU conditions park with the swap and gate both the pass's
    // recording (pool evaluation) and the swap's verdict.
    auto registeredGpuWait = passRecord.registerGPUWaitConditionOneTime(cmd.incoming.gpuWait);
    if (!registeredGpuWait.has_value())
    {
        core::logging::warning(
            "MaterialService: incoming material resource has no initialized GPU wait semaphore record; rejecting");
        cleanupInProcessResources(&definition, nullptr, nullptr, nullptr, &cmd.incoming.handle);
        cmd.getReply().set(std::unexpected(exception::SwapException{
            .reason = exception::SwapException::Reason::GpuWaitConditionsInvalid,
            .detail = "incoming material resource has no initialized GPU wait semaphore record"}));
        return;
    }

    const auto definitionId = passRecord.add(std::move(definition));

    bool recorded{false};
    const auto previousInfo =
        material->getResourceInfo(cmd.target.setIndex, cmd.target.bindingIndex, cmd.target.frameInFlightIndex);
    const Handle previousResource = previousInfo.has_value() ? ResourceHandleOf(*previousInfo) : Handle{};
    const Handle newResource = cmd.incoming.handle;

    recorded = m_retirements.recordPendingSwap(cmd.target.material,
                                               detail::material::PendingSwap{.pass = cmd.recordingCommandBuffer,
                                                                             .definition = definitionId,
                                                                             .gate = gate,
                                                                             .previousResource = previousResource,
                                                                             .newResource = newResource});

    if (!recorded)
    {
        core::logging::warning("MaterialService: a swap is already in flight for material ",
                               cmd.target.material.getID(), "; rejecting without replacing its pending swap record");
        cleanupInProcessResources(nullptr, &definitionId, registeredGpuWait.has_value() ? &*registeredGpuWait : nullptr,
                                  nullptr, &cmd.incoming.handle);
        cmd.getReply().set(
            std::unexpected(exception::SwapException{.reason = exception::SwapException::Reason::SwapAlreadyPending,
                                                     .detail = "a swap is already in flight for this material"}));
        return;
    }

    // Everything the binding reaction needs is resolved right now: no material-manager lookups at resolution time.
    // The parked action decides rollback vs terminate.
    core::actions::SwapMaterialAction swapAction = core::actions::SwapMaterialAction::Builder{}
                                                       .setTarget(cmd.target)
                                                       .setMaterial(material)
                                                       .setNewInfo(ToShaderInfo(newResource, *m_graphicsManagers))
                                                       .setNewResource(newResource)
                                                       .setFailureMode(m_defaultFailureMode)
                                                       .setEventBus(*m_evtBus)
                                                       .build();

    if (!passRecord.addPreRecordAction(std::move(swapAction), std::move(cmd.incoming.readiness)))
    {
        core::logging::warning("MaterialService: a pre-record action was dropped; rolling back its pending swap, "
                               "definition, GPU wait, and incoming resource");
        cleanupInProcessResources(nullptr, &definitionId, registeredGpuWait.has_value() ? &*registeredGpuWait : nullptr,
                                  &cmd.target.material, &cmd.incoming.handle);
        cmd.getReply().set(
            std::unexpected{exception::SwapException{.reason = exception::SwapException::Reason::OutOfSpace,
                                                     .detail = "The command buffer action container is out of space"}});
    }
    else
    {
        cmd.getReply().set(std::expected<command::material::SwapStatus, exception::SwapException>{
            command::material::SwapStatus::Pending});
    }
}

void MaterialService::deleteIncomingResource(const Handle &handle)
{
    if (!handle.isInitialized())
        return;

    if (core::TryDeletePublishedResource(*m_device, m_graphicsManagers->imageManager, m_graphicsManagers->bufferManager,
                                         handle) == core::PublishedResourceDeleteResult::UnknownType)
    {
        core::logging::warning("MaterialService: cannot delete incoming resource with an unknown handle type");
    }
}

void MaterialService::initListeners(core::CommandBus &bus)
{
    m_listenForSet.init(bus);
    m_listenForMake.init(bus);
}

void MaterialService::cleanupListeners(core::CommandBus &bus)
{
    m_listenForSet.cleanup(bus);
    m_listenForMake.cleanup(bus);
}
} // namespace star::service
