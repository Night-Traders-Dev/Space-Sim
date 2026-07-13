#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

class OrbitCamera {
public:
    OrbitCamera();

    // Movement in camera-local frame
    void moveLocal(float forward, float right, float up);

    // Orbit around target
    void orbit(float deltaYaw, float deltaPitch);

    // Pan target in screen space
    void pan(float dx, float dy, float aspect, float fovY);

    // Zoom (change orbit distance)
    void zoom(float delta);

    // Getters
    glm::mat4 getViewMatrix() const;
    glm::mat4 getProjectionMatrix(float aspect, float fovY, float nearZ, float farZ) const;
    glm::vec3 getPosition() const;
    glm::vec3 getTarget() const { return target; }
    float getDistance() const { return distance; }
    float getYaw()   const { return yaw; }
    float getPitch() const { return pitch; }

    // Setters
    void setTarget(const glm::vec3& t) { target = t; }
    void setDistance(float d) { distance = std::max(d, 0.001f); }
    void setYaw(float y)   { yaw = y; }
    void setPitch(float p) { pitch = p; clampPitch(); }

    // Derive camera basis vectors in world space
    glm::vec3 getForward() const;
    glm::vec3 getRight()   const;
    glm::vec3 getUp()      const;

    // Project mouse ray onto plane through target perpendicular to view direction
    // Returns the world-space hit point
    bool screenToWorld(float ndcX, float ndcY, int screenW, int screenH,
                       glm::vec3& outWorld) const;

private:
    void clampPitch();

    glm::vec3 target = glm::vec3(0.0f);
    float distance = 70.0f;
    float yaw = 0.0f;      // radians, horizontal orbit angle
    float pitch = 0.7f;    // radians, vertical orbit angle (clamped)
};
