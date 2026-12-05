#include "PersonaJson.h"
#include <fstream>

NPCTraits LoadNPCPersona(const std::filesystem::path& file) {
    try {
        std::ifstream input(file);
        if(!input) throw std::runtime_error("cannot open file");
        return nlohmann::json::parse(input).get<NPCTraits>();
    } catch(const std::exception& e) {
        throw std::runtime_error(file.string() + ": " + e.what());
    }
}
