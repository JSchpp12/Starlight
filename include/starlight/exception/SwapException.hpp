#pragma once

#include <cstdint>
#include <string>

namespace star::exception
{
/// @brief Why a swap request could not be recorded.
struct SwapException
{
    enum class Reason : std::uint8_t
    {
        UnknownMaterial,
        IncompatibleResource,
        PreparationFailed,
        UnknownCommandBufferPass,
        OutOfSpace,
        GpuWaitConditionsInvalid,
        SwapAlreadyPending
    };

    Reason reason{Reason::UnknownMaterial};
    std::string detail;

    [[nodiscard]] const char *what() const noexcept
    {
        switch (reason)
        {
        case Reason::UnknownMaterial:
            return "unknown material";
        case Reason::IncompatibleResource:
            return "incompatible incoming resource";
        case Reason::PreparationFailed:
            return "resource preparation failed";
        case Reason::UnknownCommandBufferPass:
            return "the target command buffer for ownership is unknown";
        case Reason::OutOfSpace:
            return "the target command buffer is out of action/condition container space";
        case Reason::GpuWaitConditionsInvalid:
            return "the incoming resource GPU wait conditions are invalid";
        case Reason::SwapAlreadyPending:
            return "a swap is already in flight for this material";
        }

        return "swap rejected";
    }
};
} // namespace star::exception
