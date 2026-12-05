#pragma once

enum class CharacterState {
    Idle,
    Walking,
    Running,
    UsingTool,
    Jumping,
    Sitting  // the Idle clip with a seated pose layered on top (NPC::sitAmount)
};

class StateMachine {
public:
    CharacterState current;
    CharacterState previous;

    float transitionTime = 0.0f;
    float transitionDuration = 0.0f;
    bool isTransitioning = false;

    StateMachine(CharacterState start = CharacterState::Idle)
        : current(start), previous(start) {}

    void ChangeState(CharacterState newState, float duration = 0.0f) {
        if (newState == current) return;

        previous = current;
        current = newState;
        transitionDuration = duration;
        transitionTime = 0.0f;
        isTransitioning = duration > 0.0f;
    }

    void Update(float dt) {
        if (!isTransitioning) return;

        transitionTime += dt;
        if (transitionTime >= transitionDuration) {
            isTransitioning = false;
        }
    }

    float GetBlend() const {
        if (!isTransitioning) return 1.0f;
        return transitionTime / transitionDuration;
    }

    float GetInverseBlend() const {
        return 1.0f - GetBlend();
    }
};