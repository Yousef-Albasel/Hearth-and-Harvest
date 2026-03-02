#pragma once

#include <string>
#include <map>

class LSystem {
public:
    LSystem() : axiom("F") {}
    
    void SetAxiom(const std::string& a) { axiom = a; }
    void AddRule(char symbol, const std::string& replacement) { rules[symbol] = replacement; }
    void ClearRules() { rules.clear(); }
    
    std::string Generate(int iterations) const {
        std::string current = axiom;
        for (int i = 0; i < iterations; ++i) {
            std::string next;
            next.reserve(current.size() * 2);
            for (char c : current) {
                auto it = rules.find(c);
                if (it != rules.end()) {
                    next += it->second;
                } else {
                    next += c;
                }
            }
            current = std::move(next);
        }
        return current;
    }
    
    const std::string& GetAxiom() const { return axiom; }
    const std::map<char, std::string>& GetRules() const { return rules; }
    
private:
    std::string axiom;
    std::map<char, std::string> rules;
};
