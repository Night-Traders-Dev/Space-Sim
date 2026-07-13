#include "Camera.hpp"
#include <algorithm>

OrbitCamera::OrbitCamera() {}

void OrbitCamera::clampPitch() {
    pitch = std::max(-1.55f, std::min(1.55f, pitch)); // ~±89°
}

void OrbitCamera::moveLocal(float forward, float right, float up) {
    glm::vec3 f = getForward();
    glm::vec3 r = getRight();
    glm::vec3 u = getUp();
    target += f * forward + r * right + u * up;
}

void OrbitCamera::orbit(float deltaYaw, float deltaPitch) {
    yaw += deltaYaw;
    pitch += deltaPitch;
    clampPitch();
}

void OrbitCamera::pan(float dx, float dy, float aspect, float fovY) {
    float vh = 2.0f * distance * tan(glm::radians(fovY) * 0.5f);
    target -= getRight() * dx * vh * aspect;
    target += getUp()    * dy * vh;
}

void OrbitCamera::zoom(float delta) {
    distance = std::max(distance + delta, 0.001f);
}

glm::vec3 OrbitCamera::getPosition() const {
    return target + glm::vec3(
        distance * cos(pitch) * sin(yaw),
        distance * sin(pitch),
        distance * cos(pitch) * cos(yaw)
    );
}

glm::mat4 OrbitCamera::getViewMatrix() const {
    return glm::lookAt(getPosition(), target, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 OrbitCamera::getProjectionMatrix(float aspect, float fovY, float nearZ, float farZ) const {
    return glm::perspective(glm::radians(fovY), aspect, nearZ, farZ);
}

glm::vec3 OrbitCamera::getForward() const {
    return glm::normalize(target - getPosition());
}

glm::vec3 OrbitCamera::getRight() const {
    return glm::normalize(glm::cross(getForward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::vec3 OrbitCamera::getUp() const {
    return glm::normalize(glm::cross(getRight(), getForward()));
}

bool OrbitCamera::screenToWorld(float ndcX, float ndcY, int screenW, int screenH,
                                glm::vec3& outWorld) const {
    float aspect = (float)screenW / (float)screenH;
    float fovY = glm::radians(45.0f);
    float nearZ = 0.1f;
    float viewX = ndcX * nearZ * tan(fovY * 0.5f) * aspect;
    float viewY = ndcY * nearZ * tan(fovY * 0.5f);

    glm::mat4 view = getViewMatrix();
    glm::mat4 invView = glm::inverse(view);
    glm::vec3 camPos = getPosition();
    glm::vec3 nearWorld = invView * glm::vec4(viewX, viewY, -nearZ, 1.0f);
    glm::vec3 rayDir = glm::normalize(nearWorld - camPos);

    // Project onto plane through target perpendicular to view direction
    glm::vec3 viewDir = glm::normalize(target - camPos);
    float denom = glm::dot(rayDir, viewDir);
    if (fabs(denom) < 1e-6f) return false;
    float t = glm::dot(target - camPos, viewDir) / denom;
    outWorld = camPos + rayDir * t;
    return true;
}
