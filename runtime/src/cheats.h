// The page CHEATS of PC SETTINGS (cheats.cpp). The switches themselves are settings like all others (port_settings.h, GFX_AMMO on).
#pragma once
#include <string>
#include <vector>
class SaveStore;
void cheats_init();                                                    // after the game code is linked, before the game starts
void cheats_play();                                                    // once per game tick, while a level runs
void cheats_online();                                                  // as long as net_online(): takes back what GOD MODE has put into the profile
void cheats_heal(unsigned body);                                        // GOD MODE: the player's soldier, while the engine works on it
bool cheats_menu();                                                    // the main menu asks as it updates: moves to the other campaign when UNLOCK ... was switched. True once after anything that changes what can be chosen
bool cheats_elite();                                                   // Elite can be chosen though the campaign is not finished
void cheats_saves(SaveStore& store, const std::string& name);            // the save the game uses
std::string cheats_save_dir(SaveStore& store, const std::string& name); // the folder a save of that name is kept in: the campaign with unlocked missions has one of its own
bool cheats_clean(const std::string& file, unsigned at, const unsigned char* d, unsigned size, std::vector<unsigned char>& out); // what the game writes into its save without a trace of GOD MODE; false: as it is
extern unsigned cheats_body;                                           // the player's soldier, for the log of tests
void cheats_ride(unsigned self);                                        // the same, the vehicle; not in the package's exe
