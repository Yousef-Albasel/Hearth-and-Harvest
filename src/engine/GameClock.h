#pragma once
#include <cmath>
#include <cstdio>
#include <string>

// One global game clock. Game time is measured in hours since Day 1, 00:00.
// No GL/ImGui dependencies so world data code can use it.
struct GameClock {
    float minutesPerDay = 20.0f; // real minutes per game day
    double totalHours = 6.0;     // game hours since Day 1, 00:00 (starts at 6 AM)
    bool paused = false;

    // Advance by real seconds; returns elapsed game hours (0 when paused).
    double Advance(float realDt) {
        if (paused || realDt <= 0 || minutesPerDay <= 0) return 0.0;
        const double hours = double(realDt) / (double(minutesPerDay) * 60.0) * 24.0;
        totalHours += hours;
        return hours;
    }
    int Day() const { return int(std::floor(totalHours / 24.0)) + 1; }
    float HourOfDay() const { return float(std::fmod(totalHours, 24.0)); }
    float DayFraction() const { return HourOfDay() / 24.0f; }
    void SetHourOfDay(float hour) { totalHours = (Day() - 1) * 24.0 + std::fmod(std::fmax(hour, 0.0f), 24.0f); }
    std::string Label() const {
        const int minutes = int(HourOfDay() * 60.0f) % (24 * 60);
        char buffer[48];
        std::snprintf(buffer, sizeof(buffer), "Day %d, %02d:%02d", Day(), minutes / 60, minutes % 60);
        return buffer;
    }
};
