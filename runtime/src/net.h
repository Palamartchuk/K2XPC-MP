// Online play (net.cpp). Off, and without any effect, unless KZ_NET names a settings file.
#pragma once
#include "runtime.h"
ImportFn net_lookup(const char* name);   // the online version of an import; nullptr: offline.cpp's is used
void net_upload_asked();                 // the page that sends the campaign's statistics is open (port_menu.cpp)
void net_callbacks(PPUContext& ctx);     // what the network has to tell the game, on its own thread
