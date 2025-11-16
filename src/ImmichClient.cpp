#include "ImmichClient.h"

#include <ArduinoJson.h>
#include <WiFi.h>

ImmichClient::ImmichClient(const String& baseUrl, const String& apiKey, bool verifySSL)
    : baseUrl(baseUrl), apiKey(apiKey), verifySSL(verifySSL) {
  // Remove trailing slash from base URL if present
  if (this->baseUrl.endsWith("/")) {
    this->baseUrl.remove(this->baseUrl.length() - 1);
  }
}

ImmichClient::~ImmichClient() {}

void ImmichClient::setAlbumIds(const String& albumIdsStr) {
  albumIds.clear();

  // Parse comma-separated album IDs
  String ids = albumIdsStr;
  ids.trim();

  int startIndex = 0;
  while (startIndex < ids.length()) {
    int commaIndex = ids.indexOf(',', startIndex);
    String albumId;

    if (commaIndex == -1) {
      albumId = ids.substring(startIndex);
    } else {
      albumId = ids.substring(startIndex, commaIndex);
    }

    albumId.trim();
    if (albumId.length() > 0) {
      albumIds.push_back(albumId);
      Serial.println("Added album ID: " + albumId);
    }

    if (commaIndex == -1) break;
    startIndex = commaIndex + 1;
  }

  Serial.printf("Loaded %d album IDs\n", albumIds.size());
}

String ImmichClient::getRandomImageUrl() {
  if (albumIds.empty()) {
    lastError = "No album IDs configured";
    Serial.println("Error: " + lastError);
    return "";
  }

  std::vector<ImmichAsset> assets;
  if (!fetchAssetsFromAlbums(assets)) {
    // lastError is already set by fetchAssetsFromAlbums
    return "";
  }

  if (assets.empty()) {
    lastError = "No assets found in configured albums";
    Serial.println("Error: " + lastError);
    return "";
  }

  // Select a random asset
  randomSeed(esp_random());
  int randomIndex = random(0, assets.size());
  ImmichAsset& selectedAsset = assets[randomIndex];

  Serial.printf("Selected random asset %d of %d: %s\n", randomIndex + 1, assets.size(), selectedAsset.id.c_str());

  return buildAssetDownloadUrl(selectedAsset.id);
}

bool ImmichClient::fetchAssetsFromAlbums(std::vector<ImmichAsset>& assets) {
  assets.clear();

  for (const String& albumId : albumIds) {
    Serial.println("Fetching assets from album: " + albumId);
    if (!fetchAssetsFromAlbum(albumId, assets)) {
      Serial.println("Warning: Failed to fetch assets from album " + albumId);
      // Continue with other albums instead of failing completely
    }
  }

  return !assets.empty();
}

bool ImmichClient::fetchAssetsFromAlbum(const String& albumId, std::vector<ImmichAsset>& assets) {
  String url = baseUrl + "/api/albums/" + albumId;
  String response;

  int httpCode = performGetRequest(url, response);

  if (httpCode != 200) {
    lastError = "Failed to fetch album info (HTTP " + String(httpCode) + ")";
    Serial.println("Error: " + lastError);
    return false;
  }

  if (!parseAlbumAssets(response, assets)) {
    lastError = "Failed to parse album assets";
    Serial.println("Error: " + lastError);
    return false;
  }

  return true;
}

bool ImmichClient::parseAlbumAssets(const String& jsonResponse, std::vector<ImmichAsset>& assets) {
  // Use JsonDocument with appropriate size
  // Allocate on heap to avoid stack overflow
  JsonDocument* doc = new JsonDocument();

  DeserializationError error = deserializeJson(*doc, jsonResponse);

  if (error) {
    Serial.print("JSON parsing failed: ");
    Serial.println(error.c_str());
    delete doc;
    return false;
  }

  // Get the assets array from the album response
  JsonArray assetsArray = (*doc)["assets"].as<JsonArray>();

  if (assetsArray.isNull()) {
    Serial.println("No assets array found in response");
    delete doc;
    return false;
  }

  int assetCount = 0;
  for (JsonVariant assetVariant : assetsArray) {
    JsonObject assetObj = assetVariant.as<JsonObject>();

    // Only include image assets (not videos)
    String type = assetObj["type"].as<String>();
    if (type != "IMAGE") {
      continue;
    }

    ImmichAsset asset;
    asset.id = assetObj["id"].as<String>();
    asset.originalPath = assetObj["originalPath"].as<String>();

    if (asset.id.length() > 0) {
      assets.push_back(asset);
      assetCount++;
    }
  }

  Serial.printf("Parsed %d image assets from album\n", assetCount);

  delete doc;
  return assetCount > 0;
}

String ImmichClient::buildAssetDownloadUrl(const String& assetId) {
  // Immich asset download URL format
  return baseUrl + "/api/assets/" + assetId + "/original";
}

int ImmichClient::performGetRequest(const String& url, String& response) {
  HTTPClient http;

  Serial.println("Immich API request: " + url);

  http.begin(url);
  http.setTimeout(10000);

  // Set SSL verification
  if (!verifySSL) {
    http.setInsecure();
  }

  // Add API key header
  http.addHeader("x-api-key", apiKey);
  http.addHeader("Accept", "application/json");

  int httpCode = http.GET();

  if (httpCode == 200) {
    response = http.getString();
    Serial.printf("Received %d bytes from Immich API\n", response.length());
  } else {
    Serial.printf("Immich API request failed with code: %d\n", httpCode);
    if (httpCode > 0) {
      String errorResponse = http.getString();
      Serial.println("Error response: " + errorResponse);
    }
  }

  http.end();
  return httpCode;
}
