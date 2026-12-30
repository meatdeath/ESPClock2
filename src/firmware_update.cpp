#include "main.h"
#include "firmware_update.h"

void handleFirmwareUpdateSettings(void)
{
    if (server.method() == HTTP_POST)
    {
        if (!server.hasArg("enabled"))
        {
            server.send(400, "application/json", "{\"error\":\"missing_enabled\"}");
            return;
        }

        String value = server.arg("enabled");
        if (value != "true" && value != "false")
        {
            server.send(400, "application/json", "{\"error\":\"invalid_enabled\"}");
            return;
        }

        bool enabled = value == "true";
        if (prefs.putBool("auto_fw_update", enabled) != sizeof(bool))
        {
            server.send(500, "application/json", "{\"error\":\"setting_save_failed\"}");
            return;
        }
    }

    bool enabled = prefs.getBool("auto_fw_update", false);
    server.send(200, "application/json",
                String("{\"auto_update\":") + (enabled ? "true}" : "false}"));
}

#ifdef ESP32
#include <HTTPUpdate.h>
#include <NetworkClientSecure.h>
#include <time.h>

namespace {

const char* FIRMWARE_VERSIONS_URL =
    "https://api.github.com/repos/meatdeath/EspClock2Binaries/contents/?per_page=100";
const char* FIRMWARE_BASE_URL =
    "https://raw.githubusercontent.com/meatdeath/EspClock2Binaries/main/";

struct FirmwareVersion {
    uint32_t major;
    uint32_t minor;
    uint32_t build;
};

String currentFirmwareVersion()
{
    return String(VERSION_MAJOR) + "." + String(VERSION_MINOR) + "." +
           String(VERSION_BUILD);
}

bool parseVersion(const String& text, FirmwareVersion& version)
{
    uint32_t parts[3];
    int start = 0;

    for (int i = 0; i < 3; i++)
    {
        int end = (i == 2) ? text.length() : text.indexOf('.', start);
        if (end < 0 || end == start)
        {
            return false;
        }

        String part = text.substring(start, end);
        uint32_t value = 0;
        for (size_t digit = 0; digit < part.length(); digit++)
        {
            if (part[digit] < '0' || part[digit] > '9')
            {
                return false;
            }
            uint8_t digitValue = part[digit] - '0';
            if (value > (UINT32_MAX - digitValue) / 10)
            {
                return false;
            }
            value = value * 10 + digitValue;
        }

        parts[i] = value;
        start = end + 1;
    }

    if (start != text.length() + 1)
    {
        return false;
    }

    version = { parts[0], parts[1], parts[2] };
    return true;
}

bool isNewerVersion(const FirmwareVersion& candidate,
                    const FirmwareVersion& current)
{
    if (candidate.major != current.major) return candidate.major > current.major;
    if (candidate.minor != current.minor) return candidate.minor > current.minor;
    return candidate.build > current.build;
}

bool systemTimeIsValid()
{
    if (time(nullptr) >= 1704067200)
    {
        return true;
    }

    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    for (uint8_t attempt = 0; attempt < 20; attempt++)
    {
        if (time(nullptr) >= 1704067200)
        {
            return true;
        }
        delay(500);
    }
    return false;
}

bool findLatestFirmwareVersion(String& latestVersion)
{
    if (!systemTimeIsValid())
    {
        Serial.println("System time is not synchronized; cannot verify GitHub TLS certificate");
        return false;
    }

    NetworkClientSecure client;
    client.useBuiltinCACertBundle();

    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin(client, FIRMWARE_VERSIONS_URL))
    {
        Serial.println("Unable to initialize GitHub firmware version request");
        return false;
    }

    http.addHeader("Accept", "application/vnd.github+json");
    http.addHeader("User-Agent", "ESPClock2");
    int status = http.GET();
    if (status != HTTP_CODE_OK)
    {
        Serial.printf("GitHub firmware version request failed: HTTP %d\n", status);
        http.end();
        return false;
    }

    JSONVar entries = JSON.parse(http.getString());
    http.end();
    if (JSON.typeof(entries) != "array")
    {
        Serial.println("GitHub firmware version response is not a JSON array");
        return false;
    }

    FirmwareVersion latest = { 0, 0, 0 };
    bool foundVersion = false;
    for (uint32_t i = 0; i < entries.length(); i++)
    {
        JSONVar entry = entries[i];
        if (String((const char*)entry["type"]) != "dir")
        {
            continue;
        }

        String name = (const char*)entry["name"];
        FirmwareVersion candidate;
        if (parseVersion(name, candidate) &&
            (!foundVersion || isNewerVersion(candidate, latest)))
        {
            latest = candidate;
            latestVersion = name;
            foundVersion = true;
        }
    }

    if (!foundVersion)
    {
        Serial.println("No versioned firmware directories found on GitHub");
    }
    return foundVersion;
}

enum class FirmwareInstallResult {
    success,
    filesystemFailed,
    firmwareFailed
};

FirmwareInstallResult installFirmwareVersion(const String& version, String& error)
{
    display_UpdateString();

    NetworkClientSecure client;
    client.useBuiltinCACertBundle();

    HTTPUpdate updater;
    updater.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    updater.rebootOnUpdate(false);
    String versionUrl = String(FIRMWARE_BASE_URL) + version + "/";
    String filesystemUrl = versionUrl + "littlefs.bin";

    // The partition table labels the LittleFS data partition as "spiffs".
    if (updater.updateSpiffs(client, filesystemUrl, currentFirmwareVersion()) !=
        HTTP_UPDATE_OK)
    {
        error = updater.getLastErrorString();
        return FirmwareInstallResult::filesystemFailed;
    }

    String firmwareUrl = versionUrl + "firmware.bin";
    if (updater.update(client, firmwareUrl, currentFirmwareVersion()) != HTTP_UPDATE_OK)
    {
        error = updater.getLastErrorString();
        return FirmwareInstallResult::firmwareFailed;
    }

    return FirmwareInstallResult::success;
}

}

void handleFirmwareVersion(void)
{
    String latestVersion;
    if (!findLatestFirmwareVersion(latestVersion))
    {
        server.send(503, "application/json",
                    "{\"error\":\"firmware_version_unavailable\"}");
        return;
    }

    FirmwareVersion latest;
    FirmwareVersion current;
    parseVersion(latestVersion, latest);
    parseVersion(currentFirmwareVersion(), current);
    bool updateAvailable = isNewerVersion(latest, current);

    String response = "{\"current\":\"" + currentFirmwareVersion() +
        "\",\"latest\":\"" + latestVersion +
        "\",\"available\":" + (updateAvailable ? "true" : "false") + "}";
    server.send(200, "application/json", response);
}

void handleFirmwareUpdate(void)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        server.send(503, "application/json", "{\"error\":\"wifi_unavailable\"}");
        return;
    }

    String latestVersion;
    if (!findLatestFirmwareVersion(latestVersion))
    {
        server.send(503, "application/json",
                    "{\"error\":\"firmware_version_unavailable\"}");
        return;
    }

    FirmwareVersion latest;
    FirmwareVersion current;
    if (!parseVersion(latestVersion, latest) ||
        !parseVersion(currentFirmwareVersion(), current) ||
        !isNewerVersion(latest, current))
    {
        server.send(409, "application/json", "{\"error\":\"no_update_available\"}");
        return;
    }

    String installError;
    FirmwareInstallResult result = installFirmwareVersion(latestVersion, installError);
    if (result != FirmwareInstallResult::success)
    {
        if (result == FirmwareInstallResult::filesystemFailed)
        {
            Serial.printf("LittleFS update for %s failed: %s\n",
                          latestVersion.c_str(), installError.c_str());
            server.send(500, "application/json",
                        "{\"error\":\"filesystem_update_failed\"}");
        }
        else
        {
            Serial.printf("Firmware update to %s failed after LittleFS was updated: %s\n",
                          latestVersion.c_str(), installError.c_str());
            server.send(500, "application/json",
                        "{\"error\":\"firmware_update_failed\"}");
        }
        return;
    }

    String response = "{\"updated\":true,\"version\":\"" + latestVersion + "\"}";
    server.send(200, "application/json", response);
    restart = true;
}

void checkFirmwareUpdateAutomatically(void)
{
    if (!prefs.getBool("auto_fw_update", false) || WiFi.status() != WL_CONNECTED)
    {
        return;
    }

    String latestVersion;
    if (!findLatestFirmwareVersion(latestVersion))
    {
        return;
    }

    FirmwareVersion latest;
    FirmwareVersion current;
    if (!parseVersion(latestVersion, latest) ||
        !parseVersion(currentFirmwareVersion(), current) ||
        !isNewerVersion(latest, current))
    {
        return;
    }

    Serial.printf("Automatic firmware update to %s is available\n",
                  latestVersion.c_str());
    String installError;
    FirmwareInstallResult result = installFirmwareVersion(latestVersion, installError);
    if (result != FirmwareInstallResult::success)
    {
        Serial.printf("Automatic update to %s failed: %s\n",
                      latestVersion.c_str(), installError.c_str());
        return;
    }

    Serial.printf("Automatic update to %s completed; restarting\n",
                  latestVersion.c_str());
    restart = true;
}

#else

void handleFirmwareVersion(void)
{
    server.send(501, "application/json", "{\"error\":\"esp32_only\"}");
}

void handleFirmwareUpdate(void)
{
    server.send(501, "application/json", "{\"error\":\"esp32_only\"}");
}

void checkFirmwareUpdateAutomatically(void)
{
}

#endif
