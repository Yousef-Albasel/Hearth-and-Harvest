#pragma once
#include "ai/LlmClient.h"
#include <string>
#include <vector>

struct NPCTraits;

// What the model is told about a villager. No Scene dependency, so the console checks
// and the training-data tools build exactly the prompt the game uses.
namespace ai {

// The fixed part of a villager's prompt: who they are, how they talk, the rules of the world,
// and a few example exchanges in their own voice (persona "examples"). Cached per villager.
std::string PersonaPrompt(const std::string& id, const NPCTraits& traits);

// True when a reply sounds like an assistant instead of a villager ("I can't help with that",
// "as an AI", "I'm sorry, but I cannot"...). Checked on the streamed text, so it can stop early.
bool BreaksCharacter(const std::string& reply);

// Added to the player's line when a reply broke character, before asking once more.
std::string StayInCharacterNudge(const NPCTraits& traits);

} // namespace ai
