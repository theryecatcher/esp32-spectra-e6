#pragma once

#include <Arduino.h>
#include <HTTPClient.h>

#include <memory>
#include <map>

struct DownloadResult {
  uint8_t* data;
  size_t size;
  int httpCode;
  String etag;

  DownloadResult() : data(nullptr), size(0), httpCode(0), etag("") {}

  ~DownloadResult() {
    if (data != nullptr) {
      free(data);
    }
  }
};

struct HttpOptions {
  bool verifySSL;
  std::map<String, String> headers;
  String cachedETag;
  bool expectBMP;

  HttpOptions() : verifySSL(true), expectBMP(true) {}
};

class HttpDownloader {
 public:
  HttpDownloader();
  ~HttpDownloader();

  std::unique_ptr<DownloadResult> download(const String& url, const String& cachedETag = "");
  std::unique_ptr<DownloadResult> downloadWithOptions(const String& url, const HttpOptions& options);
  String urlEncode(const String& str);

 private:
  std::unique_ptr<DownloadResult> downloadChunked(WiFiClient* stream);
  std::unique_ptr<DownloadResult> downloadRegular(WiFiClient* stream);
};
