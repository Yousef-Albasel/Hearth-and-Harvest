#include "player/FirstPersonController.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

static void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    try {
        FirstPersonController player;
        player.SetPosition(glm::vec3(0.0f, 2.0f, 0.0f));
        player.Update(0.0f, 2.0f);
        Require(player.IsGrounded(), "Controller did not start grounded");
        Require(std::abs(player.GetEyePosition().y - 3.7f) < 0.0001f, "Wrong first-person eye height");
        player.Move(glm::vec3(1.0f, 10.0f, 1.0f), 5.0f, 1.0f);
        const auto moved = player.GetPosition();
        Require(std::abs(glm::length(glm::vec2(moved.x, moved.z)) - 5.0f) < 0.0001f, "Diagonal movement is too fast");
        Require(moved.y == 2.0f, "Looking upward caused flight in first person");
        player.Jump();
        player.Update(0.02f, 2.0f);
        Require(!player.IsGrounded() && player.GetPosition().y > 2.0f, "Jump failed");
        const auto velocity = player.GetVelocity();
        player.Jump();
        Require(player.GetVelocity().y == velocity.y, "Airborne double jump was allowed");
        for (int frame = 0; frame < 120; ++frame) player.Update(1.0f / 60.0f, 2.0f);
        Require(player.IsGrounded() && player.GetPosition().y == 2.0f, "Controller failed to land on terrain");
        player.Update(0.02f, 1.0f);
        Require(!player.IsGrounded() && player.GetPosition().y < 2.0f, "Controller did not fall after leaving a ledge");
        std::cout << "PASS: first-person movement, eye height, jumping, and terrain contact.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
