#include "GameManager.h"
#include <Arduino.h>

void GameManager::begin(DisplayController *display, LedController *leds, BuzzerController *buzzer, BleManager *ble, MotorController *motors)
{
    pDisplay = display;
    pLeds = leds;
    pBuzzer = buzzer;
    pBle = ble;
    pMotors = motors;
    pActiveEngine = nullptr;
}

bool GameManager::startGame(GameId gameId, uint8_t level, const String &msgId)
{
    (void)level;
    (void)msgId;
    abortGame();

    // No games are implemented yet.
    Serial.printf("[GameManager] Unsupported game ID: %d\n", (int)gameId);
    return false;
}

void GameManager::update(const SensorSnapshot &sensors)
{
    if (pActiveEngine && !pActiveEngine->isFinished())
    {
        pActiveEngine->update(sensors);
    }
}

void GameManager::handleInput(const InputEvent &input)
{
    if (pActiveEngine && !pActiveEngine->isFinished())
    {
        pActiveEngine->handleInput(input);
    }
}

void GameManager::abortGame()
{
    if (pActiveEngine)
    {
        pActiveEngine->abort();
        pActiveEngine = nullptr;
    }
}
