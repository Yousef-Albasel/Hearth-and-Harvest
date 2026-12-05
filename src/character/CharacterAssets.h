#pragma once
#include "Vendor/Model/AnimationRig.h"
#include <map>
#include <memory>
#include <string>
class Texture;
enum class CharacterState;

enum class ModelType {
    Peasant1 = 0,
    Peasant2,
    Peasant3,
    Peasant4,
    Peasant5,
    Peasant6,
    CityDweller1,
    CityDweller2,
    RichCitizen1,
    RichCitizen2,
    RichCitizen3,
    RichCitizen4,
    King,
    Queen,
    COUNT
};

const char* GetModelTypeName(ModelType type);
std::string GetModelPath(ModelType type);
const char* GetModelId(ModelType type);
bool FindModelById(const std::string& id, ModelType& type);


// Game asset layout, rig conventions, texture sampling, and state names.
vendor::AnimationBinding GetCharacterAnimationBinding();
std::map<std::string, std::string> DiscoverCharacterAnimations(const std::string& modelPath);
std::shared_ptr<Texture> LoadCharacterTexture(const std::string& modelPath);
const char* GetCharacterStateClip(CharacterState state);
