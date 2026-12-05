#include "CharacterAssets.h"
#include "StateMachine.h"
#include "Vendor/Texture.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

const char* GetModelId(ModelType type) {
    // Stable save/API identifiers: independent of enum ordering, display names and asset paths.
    switch(type) {
    case ModelType::Peasant1: return "peasant_1";
    case ModelType::Peasant2: return "peasant_2";
    case ModelType::Peasant3: return "peasant_3";
    case ModelType::Peasant4: return "peasant_4";
    case ModelType::Peasant5: return "peasant_5";
    case ModelType::Peasant6: return "peasant_6";
    case ModelType::CityDweller1: return "city_dweller_1";
    case ModelType::CityDweller2: return "city_dweller_2";
    case ModelType::RichCitizen1: return "rich_citizen_1";
    case ModelType::RichCitizen2: return "rich_citizen_2";
    case ModelType::RichCitizen3: return "rich_citizen_3";
    case ModelType::RichCitizen4: return "rich_citizen_4";
    case ModelType::King: return "king";
    case ModelType::Queen: return "queen";
    default: return "unknown";
    }
}
bool FindModelById(const std::string& id, ModelType& type) {
    for(int i=0;i<int(ModelType::COUNT);++i) if(id==GetModelId(static_cast<ModelType>(i))) {
        type=static_cast<ModelType>(i); return true;
    }
    return false;
}

const char* GetModelTypeName(ModelType type) {
    switch (type) {
    case ModelType::Peasant1:      return "Peasant 1";
    case ModelType::Peasant2:      return "Peasant 2";
    case ModelType::Peasant3:      return "Peasant 3";
    case ModelType::Peasant4:      return "Peasant 4";
    case ModelType::Peasant5:      return "Peasant 5";
    case ModelType::Peasant6:      return "Peasant 6";
    case ModelType::CityDweller1:  return "City Dweller 1";
    case ModelType::CityDweller2:  return "City Dweller 2";
    case ModelType::RichCitizen1:  return "Rich Citizen 1";
    case ModelType::RichCitizen2:  return "Rich Citizen 2";
    case ModelType::RichCitizen3:  return "Rich Citizen 3";
    case ModelType::RichCitizen4:  return "Rich Citizen 4";
    case ModelType::King:          return "King";
    case ModelType::Queen:         return "Queen";
    default:                       return "Unknown";
    }
}

std::string GetModelPath(ModelType type) {
    // All selectable characters share the people_unity rig.
    const std::string base = "../assets/fbx/people_unity/";
    switch (type) {
    case ModelType::Peasant1:      return base + "peasant_1.fbx";
    case ModelType::Peasant2:      return base + "peasant_2.fbx";
    case ModelType::Peasant3:      return base + "peasant_3.fbx";
    case ModelType::Peasant4:      return base + "peasant_4.fbx";
    case ModelType::Peasant5:      return base + "peasant_5.fbx";
    case ModelType::Peasant6:      return base + "peasant_6.fbx";
    case ModelType::CityDweller1:  return base + "city_dwellers_1.fbx";
    case ModelType::CityDweller2:  return base + "city_dwellers_2.fbx";
    case ModelType::RichCitizen1:  return base + "rich_citizzens_1.fbx";
    case ModelType::RichCitizen2:  return base + "rich_citizzens_2.fbx";
    case ModelType::RichCitizen3:  return base + "rich_citizzens_3.fbx";
    case ModelType::RichCitizen4:  return base + "rich_citizzens_4.fbx";
    case ModelType::King:          return base + "king.fbx";
    case ModelType::Queen:         return base + "queen.fbx";
    default:                       return base + "peasant_1.fbx";
    }
}


vendor::AnimationBinding GetCharacterAnimationBinding() {
    vendor::AnimationBinding binding;
    binding.requiredNodes = {"Pelvis", "Thigh_L", "Calf_L", "Foot_L", "Thigh_R", "Calf_R", "Foot_R", "Upperarm_L", "Upperarm_R"};
    binding.translationNodes = {"Armature", "Root", "Pelvis"};
    binding.scaleReferenceNodes = {"Calf_L", "Foot_L"};
    binding.minimumMatchedChannels = 2;
    return binding;
}

std::map<std::string, std::string> DiscoverCharacterAnimations(const std::string& modelPath) {
    const auto folder = std::filesystem::path(modelPath).parent_path();
    std::map<std::string, std::string> clips;
    std::set<std::string> modelFiles;
    for (int type = 0; type < static_cast<int>(ModelType::COUNT); ++type)
        modelFiles.insert(std::filesystem::path(GetModelPath(static_cast<ModelType>(type))).filename().string());
    modelFiles.insert(std::filesystem::path(modelPath).filename().string());
    // Support clips beside the existing Walking.fbx as well as the dedicated
    // folder. The dedicated folder takes precedence for duplicate names.
    for (const auto& animationFolder : {folder, folder / "animations"}) {
        std::error_code error;
        std::filesystem::directory_iterator it(animationFolder, error), end;
        for (; !error && it != end; it.increment(error)) {
            const auto path = it->path();
            auto extension = path.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (it->is_regular_file(error) && extension == ".fbx" && modelFiles.count(path.filename().string()) == 0)
                clips[path.stem().string()] = path.string();
        }
    }
    return clips;
}

std::shared_ptr<Texture> LoadCharacterTexture(const std::string& modelPath) {
    const auto path = std::filesystem::path(modelPath).parent_path().parent_path().parent_path()
        / "texture" / "people_texture_map.png";
    static std::map<std::string, std::weak_ptr<Texture>> cache;
    const auto key = std::filesystem::absolute(path).lexically_normal().string();
    if (auto texture = cache[key].lock()) {
        if (texture->IsLoaded()) return texture;
    }
    auto texture = std::make_shared<Texture>(key.c_str(), TextureSampling::ColorPalette);
    cache[key] = texture;
    return texture;
}

const char* GetCharacterStateClip(CharacterState state) {
    switch (state) {
    case CharacterState::Idle: return "Idle";
    case CharacterState::Walking: return "Walking";
    case CharacterState::Running: return "Running";
    case CharacterState::UsingTool: return "UsingTool";
    case CharacterState::Jumping: return "Jumping";
    case CharacterState::Sitting: return "Sitting";
    default: return "";
    }
}
