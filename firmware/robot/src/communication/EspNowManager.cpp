#include "EspNowManager.h"
#include <Preferences.h>

#include "../config/BoardConfig.h"

// NVS: namespace "elxie", key "remote_mac" = 6 bytes (Stage 5 pairing)
static const char *kPrefsNs = "elxie";
static const char *kPrefsKey = "remote_mac";
static const uint8_t kBroadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

EspNowManager &EspNowManager::getInstance()
{
    static EspNowManager instance;
    return instance;
}

bool EspNowManager::begin(const uint8_t *remoteMac)
{
    if (remoteMac)
        memcpy(peerMac, remoteMac, 6);
    memcpy(defaultMac, peerMac, 6);

    // A remote paired earlier (stored in flash) wins over the BoardConfig default.
    Preferences prefs;
    if (prefs.begin(kPrefsNs, true))
    {
        uint8_t stored[6];
        if (prefs.getBytes(kPrefsKey, stored, 6) == 6 && elxMacValid(stored))
        {
            memcpy(peerMac, stored, 6);
            storedRemote = true;
        }
        prefs.end();
    }

    WiFi.mode(WIFI_STA);
    delay(100);

    Serial.print("ESP-NOW MAC: ");
    Serial.println(WiFi.macAddress());

    if (esp_now_init() != ESP_OK)
    {
        Serial.println("ESP-NOW Init Failed!");
        return false;
    }

    esp_now_register_recv_cb(EspNowManager::onDataRecv);

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, peerMac, 6);
    peer.channel = 0;
    peer.encrypt = false;

    if (esp_now_add_peer(&peer) != ESP_OK)
    {
        Serial.println("ESP-NOW add_peer failed!");
    }

    // Broadcast peer for pairing beacons
    esp_now_peer_info_t bc = {};
    memcpy(bc.peer_addr, kBroadcast, 6);
    bc.channel = 0;
    bc.encrypt = false;
    esp_now_add_peer(&bc);

    char macStr[18];
    macToString(peerMac, macStr);
    if (storedRemote)
        Serial.printf("ESP-NOW remote: %s (paired)\n", macStr);
    else if (REMOTE_REQUIRE_PAIRING)
        Serial.println("ESP-NOW remote: none (not paired, remotes are ignored until pairing)");
    else
        Serial.printf("ESP-NOW remote: %s (BoardConfig default)\n", macStr);

    initialized = true;
    return true;
}

void EspNowManager::onDataRecv(const uint8_t *mac_addr, const uint8_t *data, int len)
{
    EspNowManager &mgr = getInstance();

    // Pairing request from any remote, only while pairing mode is on
    if (mgr.pairing && elxPairIs(data, len, "ELXR", sizeof(ElxPairMsg)))
    {
        if (elxMacValid(mac_addr) && !mgr.pairRequestSeen)
        {
            memcpy(mgr.pairCandidate, mac_addr, 6);
            mgr.pairRequestSeen = true;
        }
        return;
    }
    // The remote we just paired with did not hear our confirm and is still asking.
    if (!mgr.pairing && elxPairIs(data, len, "ELXR", sizeof(ElxPairMsg)) && memcmp(mac_addr, mgr.peerMac, 6) == 0)
    {
        mgr.resendConfirm = true;
        return;
    }

    // Never paired: no remote controls this robot (REMOTE_REQUIRE_PAIRING).
    if (!mgr.remoteAllowed())
        return;

    for (int i = 0; i < 6; i++)
    {
        if (mac_addr[i] != mgr.peerMac[i])
            return;
    }

    if (elxPairIs(data, len, "ELXS", sizeof(ElxRemoteStatus)))
    {
        ElxRemoteStatus st;
        memcpy(&st, data, sizeof st);
        mgr.remoteBattMv = st.battMv;
        mgr.remoteBattPct = st.battPct > 100 ? 100 : st.battPct;
        mgr.remoteBattMs = millis();
        return;
    }

    if (elxPairIs(data, len, "ELXI", sizeof(ElxRemoteInfo)))
    {
        if (!mgr.remoteInfoSeen || memcmp(&mgr.remoteInfoPkt, data, sizeof(ElxRemoteInfo)) != 0)
        {
            memcpy(&mgr.remoteInfoPkt, data, sizeof(ElxRemoteInfo));
            mgr.remoteInfoNew = true;
        }
        mgr.remoteInfoSeen = true;
        return;
    }

    if (len == sizeof(LegacyRemoteCommandPacket))
    {
        portENTER_CRITICAL(&mgr.dataMux);
        memcpy(&mgr.latestLegacyCmd, data, sizeof(LegacyRemoteCommandPacket));
        mgr.lastRxMs = millis();
        mgr.latestLegacyCmdReceivedAtMs = mgr.lastRxMs;
        mgr.haveNewCmd = true;
        portEXIT_CRITICAL(&mgr.dataMux);
    }
}

bool EspNowManager::remoteInfo(char fw[17], uint8_t &stickRotated, int &centreX, int &centreY) const
{
    if (!remoteInfoSeen)
        return false;
    memcpy(fw, remoteInfoPkt.fw, 16);
    fw[16] = 0;
    stickRotated = remoteInfoPkt.stickRotated;
    centreX = remoteInfoPkt.centreX4 * 4;
    centreY = remoteInfoPkt.centreY4 * 4;
    return true;
}

void EspNowManager::update()
{
    if (remoteInfoNew)
    {
        // Who is driving: a remote flashed from another download shows up here at once.
        remoteInfoNew = false;
        char fw[17];
        uint8_t rot;
        int cx, cy;
        if (remoteInfo(fw, rot, cx, cy))
        {
            Serial.printf("[Remote] fw %s stick=%s centre X %d Y %d\n", fw, rot ? "rotated" : "normal", cx, cy);
            if (strcmp(fw, ROBOT_FW_DATE) != 0)
                Serial.printf("[Remote] WARNING remote fw %s, robot fw %s: flash both from the same download\n", fw,
                              ROBOT_FW_DATE);
        }
    }

    if (resendConfirm)
    {
        resendConfirm = false;
        ElxPairMsg ok;
        memcpy(ok.magic, "ELXK", 4);
        ok.version = ELX_PAIR_VERSION;
        WiFi.macAddress(ok.mac);
        esp_now_send(peerMac, (const uint8_t *)&ok, sizeof(ok));
    }
    if (!pairing)
        return;

    const uint32_t now = millis();
    if (pairRequestSeen)
    {
        // Save the remote, switch to it, and confirm a few times (ESP-NOW has no delivery guarantee).
        uint8_t mac[6];
        memcpy(mac, pairCandidate, 6);
        Preferences prefs;
        if (prefs.begin(kPrefsNs, false))
        {
            prefs.putBytes(kPrefsKey, mac, 6);
            prefs.end();
        }
        storedRemote = true;
        setPeer(mac);

        ElxPairMsg ok;
        memcpy(ok.magic, "ELXK", 4);
        ok.version = ELX_PAIR_VERSION;
        WiFi.macAddress(ok.mac);
        for (int i = 0; i < 5; i++)
        {
            esp_now_send(peerMac, (const uint8_t *)&ok, sizeof(ok));
            delay(20);
        }
        pairing = false;
        pairRequestSeen = false;
        pairResult = PairResult::PAIRED;
        pairResultPending = true;
        char macStr[18];
        macToString(mac, macStr);
        Serial.printf("PAIR OK remote %s\n", macStr);
        return;
    }
    if ((int32_t)(now - pairingEndMs) >= 0)
    {
        pairing = false;
        pairResult = PairResult::TIMEOUT;
        pairResultPending = true;
        Serial.println("PAIR TIMEOUT no remote answered");
        return;
    }
    if (now - lastBeaconMs >= 200)
    {
        lastBeaconMs = now;
        sendBeacon();
    }
}

void EspNowManager::sendBeacon()
{
    ElxPairBeacon b;
    memcpy(b.magic, "ELXB", 4);
    b.version = ELX_PAIR_VERSION;
    WiFi.macAddress(b.mac);
    memset(b.name, 0, sizeof(b.name));
    strncpy(b.name, "ELXIE", sizeof(b.name));
    esp_now_send(kBroadcast, (const uint8_t *)&b, sizeof(b));
}

void EspNowManager::startPairing(uint32_t durationMs)
{
    if (!initialized)
        return;
    pairRequestSeen = false;
    pairResultPending = false;
    pairingEndMs = millis() + durationMs;
    lastBeaconMs = 0;
    pairing = true;
    char me[18];
    uint8_t mac[6];
    WiFi.macAddress(mac);
    macToString(mac, me);
    Serial.printf("PAIR START robot %s, waiting %lu s for a remote\n", me, (unsigned long)(durationMs / 1000));
}

void EspNowManager::stopPairing()
{
    if (!pairing)
        return;
    pairing = false;
    pairResult = PairResult::CANCELLED;
    pairResultPending = true;
    Serial.println("PAIR CANCELLED");
}

uint32_t EspNowManager::pairingMsLeft() const
{
    if (!pairing)
        return 0;
    int32_t left = (int32_t)(pairingEndMs - millis());
    return left > 0 ? (uint32_t)left : 0;
}

bool EspNowManager::takePairResult(PairResult &out)
{
    if (!pairResultPending)
        return false;
    pairResultPending = false;
    out = pairResult;
    return true;
}

void EspNowManager::forgetRemote()
{
    Preferences prefs;
    if (prefs.begin(kPrefsNs, false))
    {
        prefs.remove(kPrefsKey);
        prefs.end();
    }
    storedRemote = false;
    setPeer(defaultMac);
    Serial.println(REMOTE_REQUIRE_PAIRING ? "PAIR FORGOTTEN (no remote until paired again)"
                                          : "PAIR FORGOTTEN (back to the BoardConfig remote)");
}

void EspNowManager::setPeer(const uint8_t *mac)
{
    if (initialized && memcmp(mac, peerMac, 6) != 0)
        esp_now_del_peer(peerMac);
    portENTER_CRITICAL(&dataMux);
    memcpy(peerMac, mac, 6);
    lastRxMs = 0;
    haveNewCmd = false;
    portEXIT_CRITICAL(&dataMux);
    if (initialized && !esp_now_is_peer_exist(peerMac))
    {
        esp_now_peer_info_t peer = {};
        memcpy(peer.peer_addr, peerMac, 6);
        peer.channel = 0;
        peer.encrypt = false;
        esp_now_add_peer(&peer);
    }
}

void EspNowManager::macToString(const uint8_t *mac, char *out)
{
    sprintf(out, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

bool EspNowManager::sendFeedback(uint8_t alert)
{
    if (!initialized || !remoteAllowed())
        return false;

    uint8_t buf[sizeof(LegacyRemoteFeedbackPacket)];
    size_t len = EspNowProtocol::encodeLegacyFeedback(alert, buf, sizeof(buf));
    if (len == 0)
        return false;

    return esp_now_send(peerMac, buf, len) == ESP_OK;
}

bool EspNowManager::sendFeedbackPacket(const RemoteFeedbackPacket &fb)
{
    if (!initialized || !remoteAllowed())
        return false;

    uint8_t buf[sizeof(RemoteFeedbackPacket)];
    size_t len = EspNowProtocol::encodeTargetFeedback(fb, buf, sizeof(buf));
    if (len == 0)
        return false;

    return esp_now_send(peerMac, buf, len) == ESP_OK;
}

bool EspNowManager::isConnected() const
{
    return (millis() - lastRxMs) < 500;
}

bool EspNowManager::getLatestLegacyCommand(LegacyRemoteCommandPacket &packetOut, uint32_t *receivedAtMsOut)
{
    if (!haveNewCmd)
        return false;

    portENTER_CRITICAL(&dataMux);
    packetOut = latestLegacyCmd;
    if (receivedAtMsOut)
        *receivedAtMsOut = latestLegacyCmdReceivedAtMs;
    haveNewCmd = false;
    portEXIT_CRITICAL(&dataMux);

    return true;
}

bool EspNowManager::peekLegacyCommand(LegacyRemoteCommandPacket &packetOut)
{
    if (lastRxMs == 0)
        return false;

    portENTER_CRITICAL(&dataMux);
    packetOut = latestLegacyCmd;
    portEXIT_CRITICAL(&dataMux);

    return true;
}

bool EspNowManager::getLatestInputEvent(InputEvent &eventOut)
{
    LegacyRemoteCommandPacket packet;
    uint32_t receivedAtMs = 0;
    if (!getLatestLegacyCommand(packet, &receivedAtMs))
        return false;

    eventOut = EspNowProtocol::normalizeLegacyInput(packet);
    eventOut.receivedAtMs = receivedAtMs;
    eventOut.hasReceivedAt = true;
    return true;
}

bool EspNowManager::remoteAllowed() const
{
    return storedRemote || !REMOTE_REQUIRE_PAIRING;
}

bool EspNowManager::remoteBattery(uint8_t &pct, uint16_t &mv) const
{
    if (!remoteAllowed() || remoteBattMs == 0 || millis() - remoteBattMs > 10000)
        return false;
    pct = remoteBattPct;
    mv = remoteBattMv;
    return true;
}
