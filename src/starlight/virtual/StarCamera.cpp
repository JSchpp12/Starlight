#include "StarCamera.hpp"

#include "core/device/DeviceContext.hpp"
#include "core/Exceptions.hpp"

#include <glm/gtc/matrix_transform.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/transform.hpp>

star::StarCamera::StarCamera(const uint32_t &width, const uint32_t &height) : m_resolution(glm::ivec2{width, height})
{
}
star::StarCamera::StarCamera(const uint32_t &width, const uint32_t &height, const float &horizontalFieldOfView,
                             const float &nearClippingPlaneDistance, const float &farClippingPlaneDistance)
    : m_resolution(glm::ivec2{width, height}), m_horizontalFieldOfView(horizontalFieldOfView),
      m_nearClippingPlaneDistance(nearClippingPlaneDistance), m_farClippingPlaneDistance(farClippingPlaneDistance)
{
}

glm::mat4 star::StarCamera::getViewMatrix() const
{
    return glm::lookAt(this->getPosition(), this->getPosition() + glm::vec3(this->getForwardVector()),
                       glm::vec3(this->getUpVector()));
}

glm::mat4 star::StarCamera::getProjectionMatrix(ProjectionType projType) const
{
    if (projType == ProjectionType::orthographic)
    {
        STAR_THROW("Orthographic projections are not yet supported");
    }
    auto projection =
        glm::perspective(getVerticalFieldOfView(true), (float)this->m_resolution.x / (float)this->m_resolution.y,
                         this->m_nearClippingPlaneDistance, this->m_farClippingPlaneDistance);

    // vulkan is flipped along y axis
    projection[1][1] *= -1;
    return projection;
}

float star::StarCamera::getHorizontalFieldOfView(const bool &inRadians) const
{
    if (inRadians)
        return glm::radians(this->m_horizontalFieldOfView);
    else
        return this->m_horizontalFieldOfView;
}

float star::StarCamera::getVerticalFieldOfView(const bool &inRadians) const
{
    const float verticalRadians = glm::radians(this->m_horizontalFieldOfView);
    const float resultRadians =
        2.0f * glm::atan(glm::tan(verticalRadians / 2.0f) / (float)(this->m_resolution.x / (float)this->m_resolution.y));

    if (inRadians)
        return resultRadians;
    else
        return glm::degrees(resultRadians);
}