#include "looks.h"

#include <cctype>

namespace {
std::string Plain(const std::string &text) {   // "CS:GO" and "csgo" are the same
    std::string s;
    for (const char c : text) if (isalnum(static_cast<unsigned char>(c))) s += static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}
}

const std::vector<looks::Look> &looks::All() {
    static const std::vector<Look> all = {
        {"classic", "Classic", "The normal CS 1.6", {}},
        {"csgo", "CS:GO", "HUD at the sides, buy wheel, round radar", {
            {"crosshair_style", 1}, {"crosshair_size", 9}, {"crosshair_gap", 4}, {"crosshair_thickness", 2}, {"crosshair_outline", 1},
            {"scope_style", 1}, {"scope_gap_x", 0}, {"scope_gap_y", 0},
            {"viewmodel_offset_x", 1}, {"viewmodel_offset_y", 1}, {"viewmodel_offset_z", -1}, {"viewmodel_bob", .5f}, {"viewmodel_sway", .5f},
            {"radar_style", 1}, {"radar_scale", 1.2f},
            {"hud_style", 2}, {"damage_style", 1}, {"weapons_style", 1}, {"scoreboard_style", 1}, {"buymenu_style", 2},
            {"messages_y", 18}, {"messages_background", 150}, {"messages_red", 255}, {"messages_green", 255}, {"messages_blue", 255},
            {"killfeed_y", 2}, {"killfeed_background", 160}, {"killfeed_me", 1}, {"killfeed_me_red", 225}, {"killfeed_me_green", 0}, {"killfeed_me_blue", 0},
            {"killfeed_ct_red", 111}, {"killfeed_ct_green", 156}, {"killfeed_ct_blue", 230}, {"killfeed_t_red", 234}, {"killfeed_t_green", 190}, {"killfeed_t_blue", 84},
            {"killfeed_icon_red", 255}, {"killfeed_icon_green", 255}, {"killfeed_icon_blue", 255},
            {"chat_typing", 1}, {"chat_red", 255}, {"chat_green", 255}, {"chat_blue", 255},
            {"chat_ct_red", 111}, {"chat_ct_green", 156}, {"chat_ct_blue", 230}, {"chat_t_red", 234}, {"chat_t_green", 190}, {"chat_t_blue", 84}}},
        {"cs2", "CS2", "HUD near the middle, buy columns, larger radar", {
            {"crosshair_style", 1}, {"crosshair_size", 5}, {"crosshair_gap", 2}, {"crosshair_thickness", 2}, {"crosshair_outline", 1},
            {"scope_style", 1}, {"scope_gap_x", 0}, {"scope_gap_y", 0},
            {"viewmodel_offset_x", 2}, {"viewmodel_offset_y", 2}, {"viewmodel_offset_z", -2}, {"viewmodel_bob", .3f}, {"viewmodel_sway", .5f},
            {"radar_style", 1}, {"radar_scale", 1.4f}, {"radar_range", 1700}, {"radar_alpha", 200},
            {"hud_style", 3}, {"damage_style", 1}, {"weapons_style", 2}, {"scoreboard_style", 1}, {"buymenu_style", 3},
            {"messages_y", 14}, {"messages_background", 110}, {"messages_red", 255}, {"messages_green", 255}, {"messages_blue", 255},
            {"killfeed_y", 2}, {"killfeed_background", 120}, {"killfeed_me", 1}, {"killfeed_me_red", 225}, {"killfeed_me_green", 0}, {"killfeed_me_blue", 0},
            {"killfeed_ct_red", 125}, {"killfeed_ct_green", 175}, {"killfeed_ct_blue", 255}, {"killfeed_t_red", 240}, {"killfeed_t_green", 200}, {"killfeed_t_blue", 80},
            {"killfeed_icon_red", 255}, {"killfeed_icon_green", 255}, {"killfeed_icon_blue", 255},
            {"chat_y", 92}, {"chat_typing", 1}, {"chat_red", 255}, {"chat_green", 255}, {"chat_blue", 255},
            {"chat_ct_red", 125}, {"chat_ct_green", 175}, {"chat_ct_blue", 255}, {"chat_t_red", 240}, {"chat_t_green", 200}, {"chat_t_blue", 80}}},
        {"minimal", "Minimal", "Small and white, little on the screen", {
            {"crosshair_style", 1}, {"crosshair_size", 4}, {"crosshair_gap", 3}, {"crosshair_thickness", 1},
            {"scope_style", 1}, {"scope_gap_x", 0}, {"scope_gap_y", 0},
            {"viewmodel_offset_x", 2}, {"viewmodel_offset_y", -1}, {"viewmodel_offset_z", -2}, {"viewmodel_bob", 0},
            {"radar_style", 1}, {"radar_scale", .7f}, {"radar_alpha", 120},
            {"hud_style", 1}, {"hud_scale", .7f}, {"hud_background", 0}, {"hud_red", 235}, {"hud_green", 235}, {"hud_blue", 235},
            {"damage_style", 1}, {"damage_scale", .8f}, {"damage_alpha", 170},
            {"weapons_style", 2}, {"weapons_scale", .7f}, {"weapons_background", 0}, {"weapons_time", 1},
            {"scoreboard_style", 1}, {"scoreboard_scale", .9f}, {"scoreboard_alpha", 170}, {"buymenu_style", 1}, {"buymenu_scale", .8f},
            {"messages_y", 18}, {"messages_scale", .9f}, {"messages_red", 235}, {"messages_green", 235}, {"messages_blue", 235},
            {"killfeed_y", 2}, {"killfeed_scale", .9f}, {"killfeed_time", 4}, {"killfeed_icon_red", 235}, {"killfeed_icon_green", 235}, {"killfeed_icon_blue", 235},
            {"chat_scale", .9f}, {"chat_typing", 1}, {"chat_red", 235}, {"chat_green", 235}, {"chat_blue", 235}}},
    };
    return all;
}
const looks::Look *looks::Find(const std::string &name) {
    for (const Look &look : All()) if (Plain(look.key) == Plain(name)) return &look;
    return nullptr;
}
bool looks::Belongs(const std::string &setting) {
    if (setting == "rt") return false;
    for (const char *other : {"rt_", "firstperson_", "stats_", "smoke_", "flash_"}) if (setting.starts_with(other)) return false;
    return true;
}
