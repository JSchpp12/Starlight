#include "core/device/managers/DescriptorPool.hpp"

#include "event/ConsumeDescriptorRequests.hpp"
#include "event/DescriptorPoolReady.hpp"
#include "event/EnginePhaseComplete.hpp"

#include <star_common/HandleTypeRegistry.hpp>

#include <absl/container/flat_hash_map.h>

#include <cassert>

namespace star::core::device::manager
{
DescriptorPool::DescriptorPool()
    : Manager<DescriptorPoolRecord, DescriptorPoolRequest, 5, DescriptorPoolResourceTypeName>()
{
}

void DescriptorPool::init(const uint8_t &numFramesInFlight, device::StarDevice *device, common::EventBus &eventBus)
{
    init(device);

    m_numFramesInFlight = numFramesInFlight;
    m_eventBus = &eventBus;
    registerListenForEnginePhaseComplete(eventBus);
}

void DescriptorPool::init(device::StarDevice *device)
{
    Manager<DescriptorPoolRecord, DescriptorPoolRequest, 5, DescriptorPoolResourceTypeName>::init(device);

    // Claim id 0 now: the engine pool is only created when the load phase completes
    if (!m_defaultPoolSlot.isInitialized())
        m_defaultPoolSlot = m_records.reserve();
}

void DescriptorPool::registerListenForEnginePhaseComplete(common::EventBus &bus)
{
    uint16_t type =
        common::HandleTypeRegistry::instance().registerType(star::event::EnginePhaseComplete::GetUniqueTypeName());
    bus.subscribe(type,
                  common::SubscriberCallbackInfo(
                      std::bind(&DescriptorPool::eventCallback, this, std::placeholders::_1, std::placeholders::_2),
                      std::bind(&DescriptorPool::getHandleForUpdate, this),
                      std::bind(&DescriptorPool::notificationFromEventBusHandleDelete, this, std::placeholders::_1)));
}

void DescriptorPool::eventCallback(const star::common::IEvent &e, bool &keepAlive)
{
    const auto &event = static_cast<const star::event::EnginePhaseComplete &>(e);
    if (event.getPhase() == star::event::EnginePhaseComplete::Phase::load)
    {
        // on engine phase complete we will now need to emit another event
        auto requests = emitAndGetRequests();

        absl::flat_hash_map<vk::DescriptorType, uint32_t> processedTypes;

        for (size_t i = 0; i < requests.size(); i++)
        {
            if (processedTypes.contains(requests[i].first))
            {
                processedTypes.find(requests[i].first)->second += requests[i].second;
            }
            else
            {
                processedTypes.insert(std::make_pair(requests[i].first, requests[i].second));
            }
        }

        this->m_records.commit(m_defaultPoolSlot, ResourceSlot<DescriptorPoolRecord, DescriptorPoolResourceTypeName>{
                                                      createRecord(DescriptorPoolRequest{std::move(processedTypes)})});

        this->m_eventBus->emit(event::DescriptorPoolReady{});
        keepAlive = false;
    }
    else
    {
        keepAlive = true;
    }
}

DescriptorPoolRecord DescriptorPool::createRecord(DescriptorPoolRequest &&request) const
{
    uint32_t maxSets = 0;

    auto builder = StarDescriptorPool::Builder(*this->m_device);
    for (auto &active : request.requests)
    {
        builder.addPoolSize(active.first, active.second);
        maxSets += active.second;
    }

    if (request.maxSets != 0)
        maxSets = request.maxSets;

    builder.setMaxSets(maxSets);
    builder.setPoolFlags(request.poolFlags);

    return {builder.build()};
}

void DescriptorPool::notificationFromEventBusHandleDelete(const Handle &noLongerNeededSubscriberHandle)
{
    if (m_engineSceneInitCallbackDone == noLongerNeededSubscriberHandle)
    {
        m_engineSceneInitCallbackDone = Handle();
    }
}

std::vector<std::pair<vk::DescriptorType, const uint32_t>> DescriptorPool::emitAndGetRequests()
{
    assert(this->m_eventBus != nullptr);

    std::vector<std::pair<vk::DescriptorType, const uint32_t>> data;

    this->m_eventBus->emit(event::ConsumeDescriptorRequests{static_cast<void *>(&data)});

    return data;
}

} // namespace star::core::device::manager