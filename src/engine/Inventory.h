#pragma once

enum class ItemType {
    None = 0,
    Pitchfork
};

inline const char* ItemTypeName(ItemType t) {
    switch (t) {
        case ItemType::Pitchfork: return "Pitchfork";
        default: return "Empty";
    }
}

struct InventorySlot {
    ItemType type = ItemType::None;
    bool occupied = false;
};

class Inventory {
public:
    static const int NUM_SLOTS = 3;
    
    Inventory() : activeSlot(0) {
        for (int i = 0; i < NUM_SLOTS; i++) {
            slots[i].type = ItemType::None;
            slots[i].occupied = false;
        }
    }
    
    bool AddItem(ItemType type) {
        for (int i = 0; i < NUM_SLOTS; i++) {
            if (!slots[i].occupied) {
                slots[i].type = type;
                slots[i].occupied = true;
                return true;
            }
        }
        return false; // Inventory full
    }
    
    ItemType RemoveActive() {
        if (slots[activeSlot].occupied) {
            ItemType t = slots[activeSlot].type;
            slots[activeSlot].type = ItemType::None;
            slots[activeSlot].occupied = false;
            return t;
        }
        return ItemType::None;
    }
    
    void SetActiveSlot(int i) {
        if (i >= 0 && i < NUM_SLOTS) {
            activeSlot = i;
        }
    }
    
    ItemType GetActiveItem() const {
        return slots[activeSlot].occupied ? slots[activeSlot].type : ItemType::None;
    }
    
    int GetActiveSlot() const { return activeSlot; }
    
    bool HasItem(int slot) const {
        return slot >= 0 && slot < NUM_SLOTS && slots[slot].occupied;
    }
    
    ItemType GetItem(int slot) const {
        if (slot >= 0 && slot < NUM_SLOTS && slots[slot].occupied)
            return slots[slot].type;
        return ItemType::None;
    }
    
private:
    InventorySlot slots[NUM_SLOTS];
    int activeSlot;
};
