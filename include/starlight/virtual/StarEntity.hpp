#pragma once

#include "Enums.hpp"

#include <glm/glm.hpp>

namespace star
{
class StarEntity
{
  public:
    StarEntity();
    explicit StarEntity(const glm::vec3 &position);
    StarEntity(const glm::vec3 &position, const glm::vec3 &scale);
    virtual ~StarEntity() = default;
    StarEntity(const StarEntity &) = default;
    StarEntity &operator=(const StarEntity &) = default;
    StarEntity(StarEntity &&) = default;
    StarEntity &operator=(StarEntity &&) = default;

    /// <summary>
    /// Apply translation to object's current position vector and update accordingly
    /// </summary>
    /// <param name="movement"></param>
    virtual void moveRelative(const glm::vec3 &movement);

    /// <summary>
    /// Move entity in a direction defined by a normalized direction vector.
    /// </summary>
    /// <param name="movementDirection">Movement direction vector. Will be normalized.</param>
    /// <param name="movementAmt">Ammount to move the entity by</param>
    virtual void moveRelative(const glm::vec3 &movementDirection, const float &movementAmt);

    /// <summary>
    /// Rotate object about a relative axis
    /// </summary>
    /// <param name="amt">Ammount of rotation to apply</param>
    /// <param name="rotationVector">Vector around which to apply rotation</param>
    /// <param name="inDegrees">Is the amount provided in degrees</param>
    void rotateRelative(Type::Axis axis, const float &amt, bool inDegrees = true);

    void rotateGlobal(Type::Axis axis, const float &amt, bool inDegrees = true);

    glm::vec3 getScale() const;
    StarEntity &setScale(const glm::vec3 &scale);
    virtual StarEntity &setPosition(glm::vec3 newPosition);
    StarEntity &setForwardVector(const glm::vec3 &newForward);

    const glm::vec4 &getForwardVector() const
    {
        return this->m_rotationMat[2];
    }
    const glm::vec4 &getUpVector() const
    {
        return this->m_rotationMat[1];
    }
    virtual glm::mat4 getDisplayMatrix() const
    {
        return m_translationMat * m_rotationMat * m_scaleMat;
    }
    const glm::mat4 &getRotationMat() const
    {
        return m_rotationMat;
    }
    const glm::vec3 &getPosition() const
    {
        return m_positionCoords;
    }

  protected:
    glm::vec3 m_positionCoords = glm::vec3();
    glm::mat4 m_rotationMat = glm::mat4(1.0f);
    glm::mat4 m_translationMat = glm::mat4(1.0f);
    glm::mat4 m_scaleMat = glm::mat4(1.0f);
};
} // namespace star