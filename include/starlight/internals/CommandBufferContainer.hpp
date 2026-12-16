#pragma once

#include "MappedHandleContainer.hpp"
#include "OneTimeCommandBufferSynchronizer.hpp"
#include "StarCommandBuffer.hpp"
#include "device/StarDevice.hpp"
#include "device/managers/Queue.hpp"
#include "starlight/core/condition/GpuTimelineWait.hpp"
#include "starlight/core/logging/LoggingFactory.hpp"
#include "starlight/internals/PreRecordActions.hpp"
#include "starlight/internals/RecordingReadinessGate.hpp"
#include "starlight/setup/RenderResourceSetup.hpp"

#include <absl/container/flat_hash_map.h>
#include <star_common/FrameTracker.hpp>
#include <star_common/Handle.hpp>

#include <vulkan/vulkan.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace star
{
namespace core::device::manager
{
class Semaphore;
}

class CommandBufferContainer
{
  public:
    struct CompleteRequest
    {
        std::function<void(StarCommandBuffer &, const common::FrameTracker &, const uint64_t &)> recordBufferCallback;
        std::unique_ptr<StarCommandBuffer> commandBuffer;
        Queue_Type type;
        StarQueue *queueToUse;
        bool recordOnce;
        vk::PipelineStageFlags waitStage;
        Command_Buffer_Order order;
        std::optional<std::function<void(const int &)>> beforeBufferSubmissionCallback;
        std::optional<StarCommandBuffer::SubmissionOverride> overrideBufferSubmissionCallback;
        OneTimeCommandBufferSynchronizer oneTimeWaitSemaphoreInfo;
        /// @brief Conditions this pass must pass before it records.
        RecordingReadinessGate passConditions;
        /// @brief Parked pre-recording actions, each consulted against its own conditions at every evaluation.
        PreRecordActions preRecordActions;
        /// @brief True when conditions were registered since the last evaluation.
        bool conditionsUnrun{false};
        setup::RenderResourceSetup renderResourceSetup;

        [[nodiscard]] star::core::condition::ConditionStateReport runCPURecordingWaits();
        void recordEmpty(uint8_t frameInFlightIndex);

        /// @brief Register extra conditions this pass must pass before it records.
        void addConditions(star::core::condition::ReadinessCondition condition,
                           star::core::condition::ConditionFailureMode failureMode =
                               star::core::condition::ConditionFailureMode::RecordEmptyAndRetryNextFrame)
        {
            if (condition.empty())
                return;

            conditionsUnrun = true;
            if (!passConditions.insert(std::move(condition), failureMode))
                core::logging::warning("CommandBufferContainer: failed to add pass recording condition");
        }

        /// @brief Register one-time GPU wait conditions on this pass's submission; independent of the CPU readiness
        /// gate.
        /// @returns false when no wait was registered.
        [[nodiscard]] bool setGPUWaitConditionsOneTime(
            std::span<const star::core::condition::GpuTimelineWait> waits) noexcept
        {
            bool added = false;
            for (const auto &wait : waits)
            {
                if (wait.semaphoreRecord.isInitialized())
                {
                    oneTimeWaitSemaphoreInfo.registerWait(wait.semaphoreRecord, wait.stages);
                    added = true;
                }
            }
            return added;
        }

        /// @brief Register a single one-time GPU wait and return a token that can undo it on rollback.
        /// @returns empty when the wait's semaphore record is not initialized.
        [[nodiscard]] std::optional<OneTimeCommandBufferSynchronizer::WaitRegistration> registerGPUWaitConditionOneTime(
            const star::core::condition::GpuTimelineWait &wait)
        {
            if (!wait.semaphoreRecord.isInitialized())
                return std::nullopt;

            return oneTimeWaitSemaphoreInfo.registerWaitTracked(wait.semaphoreRecord, wait.stages);
        }

        /// @brief Undo a registration returned by registerGPUWaitConditionOneTime.
        void rollbackGPUWaitConditionOneTime(const OneTimeCommandBufferSynchronizer::WaitRegistration &registration)
        {
            oneTimeWaitSemaphoreInfo.rollbackWait(registration);
        }

        /// @brief Park a pre-recording action together with the CPU readiness conditions it carries.
        /// @returns false when @p conditions is empty or holds too many owners, or the action pool is full.
        bool addPreRecordAction(core::actions::SwapMaterialAction action,
                                star::core::condition::ReadinessCondition conditions) noexcept
        {
            conditionsUnrun = true;
            return preRecordActions.add(std::move(action), std::move(conditions));
        }

        /// @brief Adds a definition prepared by CommandOrderService and returns its stable id.
        setup::RenderResourceSetup::DefinitionId add(setup::RenderResourceSetup::ResourcePrepDefinition definition);
        /// @brief Abandon an unrecorded definition after a rolled-back swap.
        void abandon(setup::RenderResourceSetup::DefinitionId id, const core::graphics::SemaphoreSyncPoint &gate);
        [[nodiscard]] bool isDone() const;
        [[nodiscard]] bool hasWork() const;
        void recordSetup(vk::CommandBuffer commandBuffer, const core::graphics::SemaphoreSyncPoint &recordingGate);
        void pollSetupReleases(core::device::DeviceContext &context);
        void cleanupSetup(core::device::DeviceContext &context);

        ~CompleteRequest();
        CompleteRequest(
            std::function<void(StarCommandBuffer &, const common::FrameTracker &, const uint64_t &)>
                recordBufferCallback,
            std::unique_ptr<StarCommandBuffer> commandBuffer, const Queue_Type &type, const bool &recordOnce,
            const vk::PipelineStageFlags &waitStage, const Command_Buffer_Order &order,
            std::optional<std::function<void(const int &)>> beforeSubmissionCallback =
                std::optional<std::function<void(const int &)>>(),
            std::optional<StarCommandBuffer::SubmissionOverride> overrideBufferSubmissionCallback = std::nullopt);

        vk::Semaphore submitCommandBuffer(core::device::StarDevice &device, const common::FrameTracker &frameTracker,
                                          absl::flat_hash_map<star::Queue_Type, StarQueue *> &queues,
                                          std::vector<vk::Semaphore> *beforeSemaphores = nullptr);
    };

    CommandBufferContainer(core::device::StarDevice &device, const uint8_t &numImagesInFlight);

    /// @brief Resolve every registered one-time wait for the coming submissions.
    /// @details Called by ManagerCommandBuffer each frame before any buffer is submitted.
    void prepRender(core::device::manager::Semaphore &semaphoreManager);

    void cleanup(core::device::StarDevice &device);

    vk::Semaphore submitGroupWhenReady(core::device::StarDevice &device, const star::Command_Buffer_Order &order,
                                       const common::FrameTracker &frameTracker, const uint64_t &currentFrameIndex,
                                       absl::flat_hash_map<star::Queue_Type, StarQueue *> &queues,
                                       std::vector<vk::Semaphore> *waitSemaphores = nullptr);

    star::Handle add(std::shared_ptr<CompleteRequest> newRequest, const bool &willBeSubmittedEachFrame,
                     const star::Queue_Type &type, const star::Command_Buffer_Order &order,
                     const star::Command_Buffer_Order_Index &subOrder);

    bool shouldSubmitThisBuffer(const Handle &bufferHandle);

    void resetThisBufferStatus(const Handle &bufferHandle);

    void setToSubmitThisBuffer(const Handle &bufferHandle);

    CompleteRequest &get(const star::Handle &bufferHandle);

    size_t size()
    {
        return this->allBuffers.size();
    }

  private:
    struct GenericBufferGroupInfo
    {
        std::unordered_map<star::Queue_Type, std::vector<size_t>> bufferOrderGroupsIndices =
            std::unordered_map<star::Queue_Type, std::vector<size_t>>();
        std::unordered_map<star::Queue_Type, std::vector<vk::Semaphore>> semaphores =
            std::unordered_map<star::Queue_Type, std::vector<vk::Semaphore>>();
        std::unordered_map<star::Queue_Type, std::vector<vk::Fence>> fences =
            std::unordered_map<star::Queue_Type, std::vector<vk::Fence>>();

        GenericBufferGroupInfo(const int &numFramesInFlight, core::device::StarDevice &device)
        {
            vk::SemaphoreCreateInfo semaphoreInfo = vk::SemaphoreCreateInfo();
            semaphoreInfo.sType = vk::StructureType::eSemaphoreCreateInfo;

            vk::FenceCreateInfo fenceInfo = vk::FenceCreateInfo();
            fenceInfo.sType = vk::StructureType::eFenceCreateInfo;
            fenceInfo.flags = vk::FenceCreateFlagBits::eSignaled;
            for (int j = 0; j < numFramesInFlight; j++)
            {
                for (int i = star::Queue_Type::Tgraphics; i != star::Queue_Type::Tcompute; i++)
                {
                    vk::Fence newFence = device.getVulkanDevice().createFence(fenceInfo);
                    this->fences[static_cast<star::Queue_Type>(i)].push_back(newFence);

                    this->semaphores[static_cast<star::Queue_Type>(i)].push_back(
                        device.getVulkanDevice().createSemaphore(semaphoreInfo));
                }
            }
        };

        ~GenericBufferGroupInfo()
        {
            assert(this->semaphores.empty() && "Not all semaphores have been destroyed");
        };

        void cleanup(core::device::StarDevice &device)
        {
            {
                std::vector<star::Queue_Type> types;
                for (auto &typeSemaphore : this->semaphores)
                {
                    for (auto &semaphore : typeSemaphore.second)
                    {
                        device.getVulkanDevice().destroySemaphore(semaphore);
                    }
                    types.push_back(typeSemaphore.first);
                }

                for (const auto &type : types)
                    this->semaphores.erase(type);
            }
            {
                std::vector<star::Queue_Type> types;
                for (auto &typeFence : this->fences)
                {
                    for (auto &fence : typeFence.second)
                    {
                        device.getVulkanDevice().destroyFence(fence);
                    }
                }

                for (const auto &type : types)
                    this->fences.erase(type);
            }
        }
    };
    std::vector<std::shared_ptr<CompleteRequest>> allBuffers = std::vector<std::shared_ptr<CompleteRequest>>();
    std::unordered_map<star::Command_Buffer_Order, std::vector<Handle>> bufferGroupsWithSubOrders =
        std::unordered_map<star::Command_Buffer_Order, std::vector<Handle>>();

    // 0 - no
    // 1 - dynamic submit
    // 2 - standard always submit
    std::vector<unsigned char> bufferSubmissionStatus = std::vector<unsigned char>();
    // Indicates if all semaphores are updated with the proper order of execution
    bool subOrderSemaphoresUpToDate = false;

    void updateSemaphores();
};
} // namespace star