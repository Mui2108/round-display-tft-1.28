#pragma once

class WebServer;

void prepareBluetoothSetup(bool onlyRemembered = false);
void registerBluetoothSetupRoutes(WebServer &server);
