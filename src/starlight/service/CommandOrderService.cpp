#include "starlight/service/CommandOrderService.hpp"

#include "core/device/managers/GraphicsContainer.hpp"
#include "core/device/managers/ManagerCommandBuffer.hpp"
#include "internals/CPURecordingWaitContainer.hpp"
#include "starlight/command/frames/GetFrameTracker.hpp"
#include "starlight/core/Exceptions.hpp"
#include "starlight/core/logging/LoggingFactory.hpp"

#include <star_common/HandleTypeRegistry.hpp>
#include <star_common/special_types/SpecialHandleTypes.hpp>

#include <absl/container/flat_hash_set.h>

#include <vector>

namespace star::service
{
CommandOrderService::CommandOrderService()
    : m_passes(), m_listenForDeclareDependency(*this), m_listenForDeclarePass(*this), m_listenForTriggerPass(*this),
      m_listenForGetPassInfo(*this), m_listenForForceCPURecordingWait(*this), m_listenForInitPhaseComplete(*this),
      m_listenForStartOfNextFrame(*this)
{
}

CommandOrderService::CommandOrderService(CommandOrderService &&other)
    : m_passes(std::move(other.m_passes)), m_listenForDeclareDependency(*this), m_listenForDeclarePass(*this),
      m_listenForTriggerPass(*this), m_listenForGetPassInfo(*this), m_listenForForceCPURecordingWait(*this),
      m_listenForInitPhaseComplete(*this), m_listenForStartOfNextFrame(*this), m_cmdBus(other.m_cmdBus),
      m_evtBus(other.m_evtBus), m_ft(other.m_ft), m_sem(other.m_sem),
      m_commandBufferManager(other.m_commandBufferManager), m_graphicsManagers(other.m_graphicsManagers),
      m_context(other.m_context), m_deviceID(other.m_deviceID)
{
    if (m_cmdBus != nullptr && m_evtBus != nullptr)
    {
        other.cleanupListeners(*m_cmdBus);
        other.cleanupListeners(*m_evtBus);

        initListeners(*m_cmdBus);
        initListeners(*m_evtBus);
    }
}

CommandOrderService &CommandOrderService::operator=(CommandOrderService &&other)
{
    if (this != &other)
    {
        m_passes = std::move(other.m_passes);
        m_cmdBus = other.m_cmdBus;
        m_evtBus = other.m_evtBus;
        m_ft = other.m_ft;
        m_sem = other.m_sem;
        m_commandBufferManager = other.m_commandBufferManager;
        m_graphicsManagers = other.m_graphicsManagers;
        m_context = other.m_context;
        m_deviceID = other.m_deviceID;

        if (m_cmdBus != nullptr && m_evtBus != nullptr)
        {
            other.cleanupListeners(*m_cmdBus);
            other.cleanupListeners(*m_evtBus);

            initListeners(*m_cmdBus);
            initListeners(*m_evtBus);
        }
    }

    return *this;
}

void CommandOrderService::init()
{
    assert(m_cmdBus != nullptr);

    initListeners(*m_cmdBus);
    initListeners(*m_evtBus);

    m_lastFrameInFlightIndex = m_ft->getCurrent().getFrameInFlightIndex();
}

void CommandOrderService::negotiateWorkers(star::core::WorkerPool &pool, job::TaskManager &tm)
{
}

void CommandOrderService::setInitParameters(star::service::InitParameters &params)
{
    m_cmdBus = &params.commandBus;
    m_evtBus = &params.eventBus;
    m_sem = params.graphicsManagers.semaphoreManager.get();
    m_commandBufferManager = &params.commandBufferManager;
    m_graphicsManagers = &params.graphicsManagers;
    m_context = &params.context;
    m_deviceID = params.deviceID;

    star::frames::GetFrameTracker ftCmd{};
    m_cmdBus->submit(ftCmd);
    assert(ftCmd.getReply().get() != nullptr);

    m_ft = ftCmd.getReply().get();
}

void CommandOrderService::shutdown()
{
    assert(m_cmdBus != nullptr && m_evtBus != nullptr);

    cleanupListeners(*m_cmdBus);
    cleanupListeners(*m_evtBus);
}

void CommandOrderService::onDeclareDependency(star::command_order::DeclareDependency &cmd)
{
    assert(cmd.getSrc().getType() == star::common::HandleTypeRegistry::instance().getTypeGuaranteedExist(
                                         star::common::special_types::CommandBufferTypeName) &&
           "Provided source handle is not the correct type. Only command buffers can have dependencies tracked");
    assert(cmd.getDep().getType() == star::common::HandleTypeRegistry::instance().getTypeGuaranteedExist(
                                         star::common::special_types::CommandBufferTypeName) &&
           "Provided dependency handle is not the correct type. Only command buffers can have dependencies tracked");

    assert(m_passes.contains(cmd.getSrc()) && "The producer needs to be registered before this fires");
    assert(m_passes.contains(cmd.getDep()) && "The consumer needs to be registered before this fires");

    addEdgeRecord(cmd.getSrc(), cmd.getDep());
}

void CommandOrderService::onDeclarePass(star::command_order::DeclarePass &cmd)
{
    const Handle &passHandle = cmd.getPassHandle();
    const uint32_t queueFamilyIndex = cmd.getQueueFamily();
    auto mem = std::vector<bool>(m_ft->getSetup().getNumFramesInFlight(), false);

    m_passes.insert(std::make_pair(
        passHandle, PassDescription{.queueFamilyIndex = queueFamilyIndex, .wasProcessedOnLastFrame = std::move(mem)}));

    m_notTriggeredPasses.emplace_back(passHandle);
}

void CommandOrderService::onInitEnginePhaseComplete(const star::event::EnginePhaseComplete &event, bool &keepAlive)
{
    if (event.getPhase() == star::event::EnginePhaseComplete::Phase::load)
    {
        keepAlive = false;

        compileOrder();
    }
    else
    {
        keepAlive = true;
    }
}

void CommandOrderService::onTriggerPass(star::command_order::TriggerPass &cmd)
{
    assert(cmd.description.passDefinition.isInitialized() && "No handle was provided to TriggerPass command");
    assert(m_passes.contains(cmd.description.passDefinition) && "Pass handle is not valid");

    Handle passHandle = cmd.description.passDefinition;
    m_triggeredPasses.emplace_back(std::move(cmd.description));

    removeElementFromNotTriggeredPasses(passHandle);
}

void CommandOrderService::onStartOfNextFrame(const event::StartOfNextFrame &event, bool &keepAlive)
{
    assert(m_ft != nullptr);

    for (size_t i{0}; i < m_notTriggeredPasses.size(); i++)
    {
        m_passes[m_notTriggeredPasses[i]].wasProcessedOnLastFrame[m_lastFrameInFlightIndex] = false;
    }

    for (auto &record : m_triggeredPasses)
    {
        // update semaphore manager records for timeilnes
        if (std::holds_alternative<command_order::TriggerDescription::TimelineSemaphore>(record.semaphoreInfo))
        {
            const auto &rec = std::get<command_order::TriggerDescription::TimelineSemaphore>(record.semaphoreInfo);
            m_sem->get(rec.record)->timelineValue.value() = rec.signalValue;
        }

        m_passes[record.passDefinition].wasProcessedOnLastFrame[m_lastFrameInFlightIndex] = true;
        m_notTriggeredPasses.emplace_back(record.passDefinition);
    }

    m_triggeredPasses.clear();
    m_lastFrameInFlightIndex = m_ft->getCurrent().getFrameInFlightIndex();
    keepAlive = true;
}

void CommandOrderService::onGetPassInfo(star::command_order::GetPassInfo &cmd)
{
    assert(m_passes.contains(*cmd.pass) && "Provided pass does not exist");

    bool isTriggered = false;
    vk::Semaphore signaledSemaphore{VK_NULL_HANDLE};
    uint64_t signaledValue{0};
    uint64_t currentSignalValue{0};

    for (const auto &triggered : m_triggeredPasses)
    {
        if (triggered.passDefinition == *cmd.pass)
        {
            if (std::holds_alternative<command_order::TriggerDescription::TimelineSemaphore>(triggered.semaphoreInfo))
            {
                const auto &r = std::get<command_order::TriggerDescription::TimelineSemaphore>(triggered.semaphoreInfo);
                const auto *sr = m_sem->get(r.record);

                assert(sr != nullptr && "Failed to obtain semaphore record from manager");
                signaledSemaphore = sr->semaphore;
                assert(sr->timelineValue.has_value() &&
                       "Stored timeline record does not have a timeline value implying that it is a binary semaphore");

                signaledValue = r.signalValue;
                currentSignalValue = sr->timelineValue.value();
            }
            else
            {
                const auto &r = std::get<command_order::TriggerDescription::BinarySemaphore>(triggered.semaphoreInfo);
                signaledSemaphore = r.semaphore;
            }

            isTriggered = true;
            break;
        }
    }

    const auto &info = m_passes[*cmd.pass];
    cmd.getReply().set(star::command_order::get_pass_info::GatheredPassInfo{
        .signaledSemaphore = std::move(signaledSemaphore),
        .toSignalValue = std::move(signaledValue),
        .currentSignalValue = std::move(currentSignalValue),
        .isTriggeredThisFrame = isTriggered,
        .queueFamilyIndex = &info.queueFamilyIndex,
        .wasProcessedOnLastFrame = &info.wasProcessedOnLastFrame,
        .edges = m_edges.contains(*cmd.pass) ? &m_edges[*cmd.pass] : nullptr});
}

void CommandOrderService::onForceCPURecordingWait(star::command_order::ForceCPURecordingWait &cmd)
{
    if (m_commandBufferManager == nullptr || m_graphicsManagers == nullptr)
        return;

    if (cmd.resources.empty() && cmd.conditions.empty())
        return;

    // An unset pass targets the frame-wide container drained immediately before the finalization phase records.
    const bool toFinalization = !cmd.pass.isInitialized();
    if (!toFinalization && !m_passes.contains(cmd.pass))
    {
        core::logging::warning("ForceCPURecordingWait: pass is not registered; ignoring");
        return;
    }
    using Wait = star::CPURecordingWaitContainer::CPURecordingWait;
    using ImageReadiness = star::CPURecordingWaitContainer::ImageReadiness;
    using BufferReadiness = star::CPURecordingWaitContainer::BufferReadiness;
    using RenderResourceBufferReadiness = star::CPURecordingWaitContainer::RenderResourceBufferReadiness;
    using ShaderReadiness = star::CPURecordingWaitContainer::ShaderReadiness;
    using PipelineReadiness = star::CPURecordingWaitContainer::PipelineReadiness;

    std::vector<Wait> waits;
    waits.reserve(cmd.resources.size());

    const uint16_t legacyBufferType =
        common::HandleTypeRegistry::instance().getTypeGuaranteedExist(common::special_types::BufferTypeName);

    for (const Handle &resource : cmd.resources)
    {
        if (!resource.isInitialized())
            continue;

        if (resource.getType() == m_graphicsManagers->imageManager.getHandleType())
        {
            waits.push_back(Wait{resource, ImageReadiness{&m_graphicsManagers->imageManager}});
        }
        else if (resource.getType() == m_graphicsManagers->bufferManager.getHandleType())
        {
            waits.push_back(Wait{resource, BufferReadiness{&m_graphicsManagers->bufferManager}});
        }
        else if (resource.getType() == m_graphicsManagers->shaderManager->getHandleType())
        {
            waits.push_back(Wait{resource, ShaderReadiness{m_graphicsManagers->shaderManager.get()}});
        }
        else if (resource.getType() == m_graphicsManagers->pipelineManager->getHandleType())
        {
            if (m_context == nullptr)
            {
                core::logging::warning(
                    "ForceCPURecordingWait: pipeline readiness requires a device context; ignoring resource");
                continue;
            }

            waits.push_back(Wait{resource, PipelineReadiness{m_graphicsManagers->pipelineManager.get(), m_context}});
        }
        else if (resource.getType() == legacyBufferType && m_deviceID.isInitialized())
        {
            waits.push_back(Wait{resource, RenderResourceBufferReadiness{m_deviceID}});
        }
        else
        {
            core::logging::warning("ForceCPURecordingWait: unsupported resource handle type; ignoring resource");
        }
    }

    if (toFinalization)
    {
        // Typed conditions go after the inferred handles so their explicit kind/policy wins the last-wins dedup.
        for (auto &condition : cmd.conditions)
            waits.push_back(std::move(condition));

        if (!waits.empty())
            m_commandBufferManager->addBeforeFinalizationCPUWait(std::move(waits), cmd.onFailure);

        return;
    }

    auto &request = m_commandBufferManager->get(cmd.pass);

    if (!waits.empty())
        request.cpuRecordingWaits.add(std::move(waits), ReadinessFailurePolicy::BlockUntilReady);

    // Typed conditions are added after the inferred handles so their explicit kind/policy wins the last-wins dedup.
    if (!cmd.conditions.empty())
        request.cpuRecordingWaits.add(std::move(cmd.conditions), cmd.onFailure);
}

void CommandOrderService::initListeners(core::CommandBus &cmdBus)
{
    m_listenForDeclareDependency.init(cmdBus);
    m_listenForDeclarePass.init(cmdBus);
    m_listenForTriggerPass.init(cmdBus);
    m_listenForGetPassInfo.init(cmdBus);
    m_listenForForceCPURecordingWait.init(cmdBus);
}

void CommandOrderService::initListeners(common::EventBus &evtBus)
{
    m_listenForInitPhaseComplete.init(evtBus);
    m_listenForStartOfNextFrame.init(evtBus);
}

void CommandOrderService::cleanupListeners(core::CommandBus &cmdBus)
{
    m_listenForDeclareDependency.cleanup(cmdBus);
    m_listenForDeclarePass.cleanup(cmdBus);
    m_listenForTriggerPass.cleanup(cmdBus);
    m_listenForGetPassInfo.cleanup(cmdBus);
    m_listenForForceCPURecordingWait.cleanup(cmdBus);
}

void CommandOrderService::cleanupListeners(common::EventBus &evtBus)
{
    m_listenForInitPhaseComplete.cleanup(evtBus);
    m_listenForStartOfNextFrame.cleanup(evtBus);
}

void CommandOrderService::compileOrder()
{
    assert(m_currentPhase != Phase::Compiled && "Cannot be compiled more than once");

    m_currentPhase = Phase::Compiled;
}

void CommandOrderService::removeElementFromNotTriggeredPasses(const Handle &handle)
{
    size_t index = 0;
    for (size_t i{0}; i < m_notTriggeredPasses.size(); i++)
    {
        if (m_notTriggeredPasses[i] == handle)
        {
            index = i;
            break;
        }
    }
    m_notTriggeredPasses.erase(m_notTriggeredPasses.begin() + static_cast<std::ptrdiff_t>(index));
}

bool CommandOrderService::wouldCreateCycle(const Handle &producer, const Handle &consumer) const
{
    // The dependency graph is directed: an edge {producer, consumer} means the
    // consumer waits on the producer, i.e. producer -> consumer. Adding a new
    // edge producer -> consumer only creates a cycle when the producer is
    // already (transitively) reachable from the consumer along the existing
    // directed edges. A self-edge is trivially a cycle as well.
    if (producer == consumer)
        return true;

    absl::flat_hash_set<Handle, star::HandleHash> visited;
    std::vector<Handle> stack;
    stack.push_back(consumer);

    while (!stack.empty())
    {
        const Handle current = stack.back();
        stack.pop_back();

        if (current == producer)
            return true;

        if (!visited.insert(current).second)
            continue;

        const auto it = m_edges.find(current);
        if (it == m_edges.end())
            continue;

        for (const auto &edge : it->second)
        {
            // Follow the edge only in its directed sense (producer -> consumer).
            // current is the source node only when it is the producer of this
            // edge; the consumer side is the wait direction and is not followed.
            if (edge.producer == current && !visited.contains(edge.consumer))
                stack.push_back(edge.consumer);
        }
    }

    return false;
}

void CommandOrderService::addEdgeRecord(const Handle &producer, const Handle &consumer)
{
    if (wouldCreateCycle(producer, consumer))
    {
        STAR_THROWF("Refusing to record dependency edge that would create a circular dependency between command "
                    "buffers (producer type=",
                    producer.getType(), " id=", producer.getID(), " -> consumer type=", consumer.getType(),
                    " id=", consumer.getID(),
                    "). The consumer already transitively depends on the producer, so adding this edge would deadlock "
                    "both passes on their timeline semaphores.");
    }

    command_order::EdgeDescription edge{.producer = producer, .consumer = consumer};
    if (m_edges.contains(producer))
    {
        m_edges[producer].emplace_back(edge);
    }
    else
    {
        m_edges.insert(std::make_pair(producer, std::vector<command_order::EdgeDescription>{edge}));
    }

    // check consumer too
    if (m_edges.contains(consumer))
    {
        m_edges[consumer].emplace_back(edge);
    }
    else
    {
        m_edges.insert(std::make_pair(consumer, std::vector<command_order::EdgeDescription>{edge}));
    }
}
} // namespace star::service