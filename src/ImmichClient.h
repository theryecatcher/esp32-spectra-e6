#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <vector>

struct ImmichAsset {
  String id;
  String originalPath;
};

class ImmichClient {
 public:
  ImmichClient(const String& baseUrl, const String& apiKey, bool verifySSL);
  ~ImmichClient();

  // Get a random image URL from the specified albums
  String getRandomImageUrl();

  // Set album IDs (comma-separated string)
  void setAlbumIds(const String& albumIds);

  // Get the last error message
  String getLastError() const { return lastError; }

 private:
  String baseUrl;
  String apiKey;
  bool verifySSL;
  std::vector<String> albumIds;
  String lastError;

  // Fetch all assets from the configured albums
  bool fetchAssetsFromAlbums(std::vector<ImmichAsset>& assets);

  // Fetch assets from a specific album
  bool fetchAssetsFromAlbum(const String& albumId, std::vector<ImmichAsset>& assets);

  // Parse album info to get asset IDs
  bool parseAlbumAssets(const String& jsonResponse, std::vector<ImmichAsset>& assets);

  // Build the URL for downloading an asset
  String buildAssetDownloadUrl(const String& assetId);

  // Perform HTTP GET request to Immich API
  int performGetRequest(const String& url, String& response);
};
