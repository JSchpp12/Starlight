#pragma once

#include "starlight/core/graphics/GPUWorkSyncInfo.hpp"
#include "starlight/setup/RenderResourceSetup.hpp"

#include <star_common/Handle.hpp>

#include <absl/container/flat_hash_map.h>

#include <optional>
#include <vector>

namespace star::core::device
{
class StarDevice;

namespace manager
{
class Image;
class Buffer;
} // namespace manager
} // namespace star::core::device

namespace star::service::detail::material
{
/// @brief What the registering service keeps about one swap in flight, keyed on the swapping material.
struct PendingSwap
{
    star::Handle pass;
    star::setup::RenderResourceSetup::DefinitionId definition;
    /// @brief Empty when the owning pass could not report one; retired resources are then held to teardown.
    std::optional<star::core::graphics::SemaphoreSyncPoint> gate;
    star::Handle previousResource;
    star::Handle newResource;
};

/// @brief One resource whose deletion waits on its swap's recording gate: the recording that consumed it may
/// still be executing when the swap resolves.
struct RetiredResource
{
    star::Handle handle;
    /// @brief Empty when the owning pass could not report one; such entries are held for the shutdown backstop.
    std::optional<star::core::graphics::SemaphoreSyncPoint> gate;
};

/// @brief All retirement bookkeeping for material swaps.
class SwapRetirements
{
  public:
    /// @brief Store the pending record for @p material.
    /// @returns false when a record already exists for the material (the existing record is kept; the new swap's
    /// retirement would strand otherwise), true when recorded.
    bool recordPendingSwap(const star::Handle &material, PendingSwap record);

    /// @brief Drop the pending record for @p material and return it; empty when the material has no swap in
    /// flight.
    [[nodiscard]] std::optional<PendingSwap> takePendingSwap(const star::Handle &material);

    /// @brief Park a released resource with the recording gate of the swap that released it.
    void park(const star::Handle &resource, const std::optional<star::core::graphics::SemaphoreSyncPoint> &gate);

    /// @brief Delete parked resources whose recording gate has been reached and whose producer has published.
    void drain(core::device::StarDevice &device, core::device::manager::Image &imageManager,
               core::device::manager::Buffer &bufferManager);

    /// @brief Teardown backstop: delete parked published resources while the device is idle.
    void shutdown(core::device::StarDevice &device, core::device::manager::Image &imageManager,
                  core::device::manager::Buffer &bufferManager);

    [[nodiscard]] bool empty() const noexcept
    {
        return m_pendingSwaps.empty() && m_retired.empty();
    }

  private:
    absl::flat_hash_map<star::Handle, PendingSwap, star::HandleHash> m_pendingSwaps;
    std::vector<RetiredResource> m_retired;
};
} // namespace star::service::detail::material
