#pragma once
// right hand coordinate system
// row-major notation

#include "StarEntity.hpp"

#include <glm/glm.hpp>

namespace star::core::device
{
class DeviceContext;
}

// Note: this camera system will fail if the user looks up the +y-axis
namespace star
{

// Camera object which will be used during rendering
class StarCamera : public StarEntity
{
  public:
    enum class ProjectionType
    {
        orthographic,
        perspective
    };

    StarCamera() = default;
    StarCamera(const uint32_t &width, const uint32_t &height);
    StarCamera(const uint32_t &width, const uint32_t &height, const float &horizontalFieldOfView,
               const float &nearClippingPlaneDistance, const float &farClippingPlaneDistance);
    virtual ~StarCamera() = default;

    virtual void frameUpdate(core::device::DeviceContext &context, const uint8_t &frameInFlightIndex) {};
    glm::mat4 getViewMatrix() const;
    glm::mat4 getProjectionMatrix(ProjectionType projType = ProjectionType::perspective) const;

    glm::ivec2 &getResolution()
    {
        return m_resolution;
    }
    const glm::ivec2 &getResolution() const
    {
        return this->m_resolution;
    }
    float getHorizontalFieldOfView(const bool &inRadians = false) const;
    float getVerticalFieldOfView(const bool &inRadians = false) const;
    float getNearClippingDistance() const
    {
        return this->m_nearClippingPlaneDistance;
    }
    float getFarClippingDistance() const
    {
        return this->m_farClippingPlaneDistance;
    }

  protected:
    glm::ivec2 m_resolution{0, 0};
    float m_horizontalFieldOfView = 90.0f, m_nearClippingPlaneDistance = 0.1f, m_farClippingPlaneDistance = 10000.0f;
};
} // namespace star