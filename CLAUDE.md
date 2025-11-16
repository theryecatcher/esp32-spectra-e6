# CLAUDE.md - AI Assistant Guide for ESP32 Spectra E6

## Project Overview

**ESP32 Spectra E6** is an embedded firmware project for displaying images on 6-color e-paper displays using ESP32 microcontrollers. The device fetches images from configurable URLs, processes them through a dithering service, and displays them with efficient power management using deep sleep mode.

**Key Characteristics:**
- **Language**: C++ (Arduino framework)
- **Platform**: ESP32-S3 (PlatformIO)
- **Target Hardware**: LilyGO T7-S3 development board
- **Display**: Waveshare 7.3" Spectra E6 (6-color e-paper)
- **License**: MIT
- **Author**: Shivan Taher
- **Blog Post**: https://blog.shvn.dev/posts/2025-esp32-spectra-e6/

## Architecture Overview

### Application Flow

```
Power On/Wake Up
    ↓
Initialize Serial (115200 baud)
    ↓
Load Configuration from NVS
    ↓
Initialize SPI & Display
    ↓
Turn On LED
    ↓
[Has WiFi Credentials?] ──No──→ Configuration Mode
    ↓ Yes                            ↓
Connect to WiFi                  Show QR Code Screen
    ↓                                ↓
[Connected?] ──No──→           Start Captive Portal
    ↓ Yes                            ↓
Download Image (HTTP + ETag)    User Configures WiFi
    ↓                                ↓
Process with Dithering          Save Config to NVS
    ↓                                ↓
Display on E-Paper              Reboot Device
    ↓
Show Battery Status
    ↓
Deep Sleep (30 min default)
    ↓
Wake Up & Repeat
```

### Key Design Patterns

1. **Abstract Base Class Pattern**: `Screen` interface with concrete implementations (`ImageScreen`, `ConfigurationScreen`)
2. **RAII Pattern**: `std::unique_ptr` for automatic memory management
3. **Callback Pattern**: Configuration server uses callbacks to communicate with main application
4. **Singleton Pattern**: Single display instance shared across screens
5. **Repository Pattern**: `ApplicationConfigStorage` abstracts NVS persistence

## Directory Structure

```
esp32-spectra-e6/
├── .github/
│   └── workflows/
│       ├── build-and-release.yml    # CI/CD: Auto-release on main branch push
│       └── build-pr.yml             # CI/CD: Build verification for PRs
├── .vscode/                         # VSCode workspace settings
├── boards/
│   └── lilygo-t7-s3.json           # Custom board definition (ESP32-S3, 16MB flash, PSRAM)
├── data/                            # SPIFFS filesystem (web interface assets)
│   ├── config.html                  # Mobile-responsive configuration UI (13KB)
│   └── process.bmp                  # Processing screen bitmap (377KB)
├── include/
│   └── boards.h                     # Hardware pin definitions (SPI, LED, battery ADC)
├── lib/                             # Project-local libraries (empty - uses PlatformIO registry)
├── src/                             # Main application source code
│   ├── main.cpp                     # Entry point, setup(), loop(), sleep management
│   ├── ApplicationConfig.h          # Configuration struct (WiFi + image URL)
│   ├── ApplicationConfigStorage.{h,cpp}  # NVS persistence layer
│   ├── Screen.h                     # Abstract base class for UI screens
│   ├── ImageScreen.{h,cpp}          # Image download, dithering, display logic
│   ├── ConfigurationScreen.{h,cpp}  # QR code setup screen
│   ├── ConfigurationServer.{h,cpp}  # Async web server (captive portal)
│   ├── WiFiConnection.{h,cpp}       # WiFi connection with retry logic (20 attempts)
│   ├── HttpDownloader.{h,cpp}       # HTTP client with ETag caching
│   ├── battery.{h,cpp}              # ADC-based battery voltage monitoring
│   ├── DisplayType.h                # GxEPD2 display configuration
│   ├── config_default.h             # Default empty configuration
│   └── config_dev.h                 # Development config (gitignored - DO NOT COMMIT)
├── test/                            # PlatformIO unit tests (currently empty)
├── platformio.ini                   # Build configuration and dependencies
├── .clang-format                    # Code formatting rules
├── .clangd                          # Clang LSP configuration
├── .gitignore                       # Excludes: .pio/, .cache/, src/config_dev.h
├── LICENSE                          # MIT License
├── README.md                        # User-facing documentation
├── renovate.json                    # Automated dependency updates
└── compile_commands.json            # Clang compilation database (8.2MB)
```

## Key Components

### 1. Main Application (`src/main.cpp`)

**Entry Point**: `setup()` function (runs once, then deep sleep)
**Main Loop**: `loop()` is intentionally empty - device uses deep sleep between refreshes

**Key Functions:**
- `setup()`: Initialize hardware, load config, connect WiFi, display screen, enter deep sleep
- `displayCurrentScreen(bool wifiConnected)`: Routes to configuration or image mode
- `updateConfiguration(const Configuration& config)`: Saves config and reboots device
- `goToSleep(uint64_t sleepTimeInSeconds)`: Enter deep sleep with timer wakeup
- `initializeDefaultConfig()`: Load from NVS or use defaults

**Critical Implementation Details:**
- Uses `std::unique_ptr<ApplicationConfig>` for automatic cleanup
- Configuration persisted to NVS before reboot
- Deep sleep uses timer wakeup (default 30 minutes = 1800 seconds)
- LED turned on during operation, off during sleep

### 2. Configuration System

**ApplicationConfig Struct** (`src/ApplicationConfig.h`):
```cpp
struct ApplicationConfig {
  char wifiSSID[64];        // Fixed-size buffer for NVS storage
  char wifiPassword[64];    // Fixed-size buffer for NVS storage
  char imageUrl[300];       // Fixed-size buffer for NVS storage
  static const int DISPLAY_ROTATION = 2;
  bool hasValidWiFiCredentials() const;
};
```

**Configuration Storage** (`src/ApplicationConfigStorage.{h,cpp}`):
- Uses ESP32 NVS (Non-Volatile Storage)
- Namespace: `"weather_config"`
- Key: `"app_config"`
- Serializes entire struct as binary blob
- Handles initialization and error cases

**Configuration Modes**:
1. **config_default.h**: Empty credentials (production)
2. **config_dev.h**: Development credentials (gitignored - create locally for testing)

### 3. Screen System

**Base Interface** (`src/Screen.h`):
```cpp
class Screen {
  virtual void render() = 0;
  virtual int nextRefreshInSeconds() = 0;
};
```

**ImageScreen** (`src/ImageScreen.{h,cpp}`):
- Downloads image via HTTP with ETag caching
- Processes through dithering service
- Parses 5-color bitmap (black, yellow, red, blue, green)
- Displays battery status overlay
- Returns 1800 seconds (30 minutes) for next refresh

**ConfigurationScreen** (`src/ConfigurationScreen.{h,cpp}`):
- Generates QR code for WiFi setup (points to captive portal)
- Displays SSID and password for manual connection
- Returns immediate refresh (0 seconds) after configuration

### 4. Networking

**WiFiConnection** (`src/WiFiConnection.{h,cpp}`):
- 20 retry attempts with 500ms delay
- Disconnects WiFi after use to save power
- Returns connection status

**HttpDownloader** (`src/HttpDownloader.{h,cpp}`):
- Implements HTTP GET with custom headers
- ETag caching support (stored in RTC memory across deep sleep)
- Chunks large responses for memory efficiency
- Returns download success status and ETag

**ConfigurationServer** (`src/ConfigurationServer.{h,cpp}`):
- Creates WiFi Access Point: SSID `"Framey-Config"` / Password `"configure123"`
- Runs async web server on port 80
- Serves `config.html` from SPIFFS
- Implements captive portal with DNS spoofing
- Callback-based configuration update

### 5. Hardware Abstraction

**Display Configuration** (`src/DisplayType.h`):
- Type: `GxEPD2_730c_ACeP_730` (7.3" 6-color e-paper)
- Buffer size: 65536 bytes (MAX_DISPLAY_BUFFER_SIZE)
- Rotation: 2 (landscape)
- Colors: Black, white, yellow, red, blue, green

**Pin Definitions** (`include/boards.h`):
```cpp
// SPI pins for e-paper
EPD_CS=10, EPD_DC=45, EPD_RSET=46, EPD_BUSY=47
EPD_SCLK=12, EPD_MOSI=11, EPD_MISO=-1

// Other peripherals
BATTERY_PIN=1   // ADC1_CH0 for battery voltage
LED_PIN=17      // Built-in LED (active high)
```

**Battery Monitoring** (`src/battery.{h,cpp}`):
- Reads ADC value from voltage divider
- Converts to voltage: `voltage = (adc_value / 4095.0) * 3.3 * 2.0`
- Returns battery percentage for LiPo batteries (3.0V-4.2V range)

## Development Environment

### Prerequisites

1. **PlatformIO Core**: Install via `pip install platformio`
2. **Python**: Version 3.13 (or compatible)
3. **VSCode** (optional): With PlatformIO IDE extension
4. **Git**: For version control

### Setup Steps

```bash
# Clone repository
git clone <repository-url>
cd esp32-spectra-e6

# Install dependencies (automatic via PlatformIO)
pio pkg install

# Build firmware
pio run --environment lilygo-t7-s3

# Build filesystem image
pio run --target buildfs --environment lilygo-t7-s3

# Upload firmware to device
pio run --target upload --environment lilygo-t7-s3

# Upload filesystem (web interface)
pio run --target uploadfs --environment lilygo-t7-s3

# Monitor serial output
pio device monitor --baud 460800
```

### Development Configuration

**Create `src/config_dev.h` for local development** (never commit this file):
```cpp
#pragma once

#define DEFAULT_WIFI_SSID "YourWiFiSSID"
#define DEFAULT_WIFI_PASSWORD "YourWiFiPassword"
#define DEFAULT_IMAGE_URL "https://example.com/image.png"
```

If `config_dev.h` doesn't exist, the build system falls back to `config_default.h` (empty credentials).

## Build System (PlatformIO)

### Configuration (`platformio.ini`)

**Platform**: `espressif32@6.4.0` (ESP-IDF 4.4)
**Board**: `lilygo-t7-s3` (custom definition in `boards/`)
**Framework**: Arduino
**Upload Speed**: 921600 baud
**Monitor Speed**: 460800 baud

**Build Flags**:
```ini
-DENABLE_GxEPD2_GFX=1           # Enable GxEPD2 graphics
-DMAX_DISPLAY_BUFFER_SIZE=65536 # 64KB display buffer
-DMAX_HEIGHT_3C=200             # Color buffer height limit
-DCORE_DEBUG_LEVEL=1            # Minimal debug output
-DARDUINO_USB_CDC_ON_BOOT=1     # Enable USB CDC for serial
```

### Dependencies

**External Libraries** (automatically managed):
```
zinggjm/GxEPD2@^1.5.5                    # E-paper display driver
olikraus/U8g2@^2.36.5                    # Graphics and fonts
U8g2_for_Adafruit_GFX                    # GFX adapter
ricmoo/qrcode@^0.0.1                     # QR code generation
ESPAsyncWebServer (GitHub)               # Async web server
AsyncTCP (GitHub)                        # Async TCP library
```

**ESP32 Built-in Libraries**:
- `WiFi.h` - WiFi connectivity
- `HTTPClient.h` - HTTP requests
- `SPIFFS.h` - Flash filesystem
- `nvs.h` / `nvs_flash.h` - Non-volatile storage
- `esp_sleep.h` - Deep sleep management
- `SPI.h` - SPI communication
- `DNSServer.h` - Captive portal

## Code Conventions

### Style Guidelines

1. **Formatting**: Use `.clang-format` configuration (run `pio run --target format`)
2. **Naming Conventions**:
   - Classes: PascalCase (`ApplicationConfig`, `ImageScreen`)
   - Variables: camelCase (`wifiConnected`, `appConfig`)
   - Constants: UPPER_SNAKE_CASE (`EPD_CS`, `BATTERY_PIN`)
   - Private methods: camelCase with underscore prefix convention
3. **File Organization**:
   - Header guards: `#pragma once` (preferred)
   - Header/implementation split: `.h` and `.cpp` files
   - Include order: Arduino headers → Standard library → Project headers

### Memory Management

1. **Use `std::unique_ptr`** for dynamic allocations:
   ```cpp
   std::unique_ptr<ApplicationConfig> appConfig;
   appConfig.reset(new ApplicationConfig());
   ```

2. **Avoid `new/delete`** - prefer RAII patterns

3. **Fixed-size buffers** for NVS storage (no std::string in structs)

4. **String handling**: Use `strncpy()` with explicit size limits to prevent buffer overflows

### Error Handling

1. **Serial logging**: Extensive use of `Serial.println()` for debugging
2. **Validation**: Check string lengths before copying to fixed buffers
3. **Fallback behavior**:
   - No WiFi credentials → Configuration mode
   - WiFi connection fails → Configuration mode
   - Download fails → Log error and sleep anyway

### Power Management

1. **Deep sleep is mandatory**: Device MUST enter deep sleep after each operation
2. **WiFi disconnection**: Always disconnect WiFi before sleep
3. **LED management**: Turn on during operation, off during sleep
4. **Timer wakeup**: Use `esp_sleep_enable_timer_wakeup()` with microsecond precision

## Common Development Tasks

### 1. Adding a New Configuration Field

**Step 1**: Update `ApplicationConfig` struct:
```cpp
struct ApplicationConfig {
  char wifiSSID[64];
  char wifiPassword[64];
  char imageUrl[300];
  int newField;  // Add new field
  // ...
};
```

**Step 2**: Update constructor initialization:
```cpp
ApplicationConfig() {
  // ... existing initialization
  newField = 0;  // Initialize new field
}
```

**Step 3**: No changes needed to `ApplicationConfigStorage` (serializes entire struct)

**Step 4**: Update web interface (`data/config.html`) if field should be user-configurable

**Step 5**: Update `updateConfiguration()` if new field requires validation

### 2. Changing Display Type

**Edit `src/DisplayType.h`**:
```cpp
// Example: Switch to different display size
#include <GxEPD2_BW.h>
using DisplayType = GxEPD2_BW<GxEPD2_750_T7, GxEPD2_750_T7::HEIGHT / 8>;
```

**Update pin definitions** in `include/boards.h` if necessary

**Rebuild and reflash**: `pio run --target upload`

### 3. Modifying Refresh Interval

**In `ImageScreen::nextRefreshInSeconds()`**:
```cpp
int ImageScreen::nextRefreshInSeconds() {
  return 3600;  // Change from 1800 (30 min) to 3600 (60 min)
}
```

### 4. Adding a New Screen Type

**Step 1**: Create new screen class inheriting from `Screen`:
```cpp
// src/MyNewScreen.h
#pragma once
#include "Screen.h"
#include "DisplayType.h"

class MyNewScreen : public Screen {
public:
  MyNewScreen(DisplayType& display);
  void render() override;
  int nextRefreshInSeconds() override;
private:
  DisplayType& display;
};
```

**Step 2**: Implement in `.cpp` file

**Step 3**: Update `displayCurrentScreen()` in `main.cpp` to route to new screen

### 5. Debugging Deep Sleep Issues

**Check wakeup cause**:
```cpp
esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
Serial.printf("Wakeup cause: %d\n", cause);
// ESP_SLEEP_WAKEUP_TIMER = 4
// ESP_SLEEP_WAKEUP_EXT0 = 2 (button)
```

**Verify sleep duration**:
```cpp
Serial.printf("Going to sleep for %llu seconds\n", sleepTimeInSeconds);
```

**Monitor via serial**: Connect before device sleeps to see final logs

### 6. Testing Without Hardware

**Limitations**: E-paper display code requires actual hardware
**Workarounds**:
- Test logic components in isolation (WiFiConnection, HttpDownloader, etc.)
- Use conditional compilation for display code:
  ```cpp
  #ifdef HARDWARE_AVAILABLE
    display.init();
  #endif
  ```

## CI/CD Workflows

### Build PR Workflow (`.github/workflows/build-pr.yml`)

**Trigger**: On pull requests
**Purpose**: Verify firmware compiles successfully
**Steps**:
1. Checkout code
2. Set up Python 3.13
3. Install PlatformIO
4. Build firmware
5. Build filesystem image

**Note**: Currently targets `lilygo-t5-v213` environment (may need updating to `lilygo-t7-s3`)

### Build and Release Workflow (`.github/workflows/build-and-release.yml`)

**Trigger**: Push to `main` branch or manual dispatch
**Purpose**: Automated releases with firmware binaries
**Steps**:
1. Build firmware and filesystem
2. Create artifacts with checksums
3. Create GitHub release with tag format: `vYYYYMMDD-{short_sha}`
4. Upload firmware binaries

**Artifacts**:
- `firmware.bin` - Main application binary
- `filesystem.bin` - SPIFFS image with web interface
- `checksums.txt` - SHA256 checksums

**Release includes flashing instructions** for esptool.py and PlatformIO

## Testing Guidelines

### Current State

**No automated tests** are currently implemented. The `test/` directory exists as a placeholder.

### Recommended Testing Strategy

1. **Unit Tests** (PlatformIO Unity framework):
   - Configuration serialization/deserialization
   - Battery voltage calculations
   - String validation functions

2. **Integration Tests**:
   - WiFi connection with mock credentials
   - HTTP download with mock server
   - Configuration save/load cycle

3. **Hardware Tests**:
   - Display rendering (visual inspection)
   - Deep sleep and wakeup (timing verification)
   - Battery monitoring accuracy

### Adding Unit Tests

**Create test file** `test/test_config.cpp`:
```cpp
#include <unity.h>
#include "ApplicationConfig.h"

void test_valid_credentials() {
  ApplicationConfig config;
  strcpy(config.wifiSSID, "TestSSID");
  strcpy(config.wifiPassword, "TestPassword");
  TEST_ASSERT_TRUE(config.hasValidWiFiCredentials());
}

void setup() {
  UNITY_BEGIN();
  RUN_TEST(test_valid_credentials);
  UNITY_END();
}

void loop() {}
```

**Run tests**: `pio test`

## Important Constraints & Considerations

### Memory Constraints

1. **ESP32-S3 has limited RAM**: ~320KB SRAM + optional PSRAM
2. **Display buffer**: 65KB maximum (MAX_DISPLAY_BUFFER_SIZE)
3. **Image processing**: Use chunked reading for large images
4. **String buffers**: Fixed-size arrays to prevent heap fragmentation
5. **NVS storage**: Limited to ~500KB depending on partition scheme

### Hardware Constraints

1. **E-paper refresh rate**: ~15-30 seconds for full refresh
2. **E-paper partial refresh**: Limited or not supported on this model
3. **Battery life**: Dependent on refresh interval and WiFi connection time
4. **ADC accuracy**: Battery voltage readings have ~50mV accuracy
5. **WiFi connection time**: Can take 5-10 seconds on first connect

### Network Constraints

1. **No HTTPS validation**: Uses HTTP for image downloads (consider security implications)
2. **No retry logic** for HTTP downloads (single attempt)
3. **ETag caching**: Stored in RTC memory (lost on hard reset)
4. **Captive portal**: Only works on 2.4GHz WiFi networks

### Development Constraints

1. **USB CDC serial**: Requires `ARDUINO_USB_CDC_ON_BOOT=1` flag
2. **Serial buffer**: Can overflow during rapid logging
3. **SPIFFS upload**: Overwrites existing filesystem
4. **Deep sleep debugging**: Serial connection lost during sleep

## Git Workflow

### Branch Strategy

**Main branch**: `main` (protected)
**Feature branches**: `feature/<description>` or `claude/<session-id>`
**Release tags**: `vYYYYMMDD-{short_sha}` (automated by CI)

### Commit Guidelines

1. **Use descriptive commit messages**:
   - Good: "Add ETag caching support to HttpDownloader"
   - Bad: "Fix bug"

2. **Keep commits focused**: One logical change per commit

3. **Reference issues**: Include issue numbers when applicable

### Pull Request Process

1. Create feature branch from `main`
2. Make changes and commit
3. Push to remote: `git push -u origin <branch-name>`
4. Create PR on GitHub
5. CI builds firmware automatically
6. Merge after review

### Files That Should NEVER Be Committed

- `src/config_dev.h` (contains credentials)
- `.pio/` directory (build artifacts)
- `.vscode/c_cpp_properties.json` (local VSCode config)
- `.cache/` directory

## Troubleshooting

### Build Issues

**Problem**: `fatal error: config_dev.h: No such file or directory`
**Solution**: This is expected if you don't have a dev config. The build system uses `config_default.h` as fallback.

**Problem**: `No module named 'platformio'`
**Solution**: Install PlatformIO: `pip install platformio`

**Problem**: `Error: Could not find the package with 'espressif32' requirements`
**Solution**: Update platform: `pio pkg update`

### Upload Issues

**Problem**: `Device not found on /dev/ttyUSB0`
**Solution**:
- Check USB cable (must support data transfer)
- Install CP210x drivers (for LilyGO boards)
- Try different USB port
- Check permissions: `sudo usermod -a -G dialout $USER`

**Problem**: `Failed to connect to ESP32`
**Solution**: Hold BOOT button while connecting, then release

### Runtime Issues

**Problem**: Device enters configuration mode despite valid credentials
**Solution**:
- Check WiFi network is 2.4GHz (ESP32 doesn't support 5GHz)
- Verify credentials in serial monitor output
- Check WiFi network is in range

**Problem**: Image not displaying correctly
**Solution**:
- Verify image URL is accessible
- Check image format (should be compatible with dithering service)
- Monitor serial output for download errors
- Verify display connections (SPI pins)

**Problem**: Device not waking up from sleep
**Solution**:
- Check serial output before sleep (confirms timer was set)
- Verify deep sleep duration is reasonable (not 0 or negative)
- Try power cycling device

**Problem**: Battery percentage always shows 0%
**Solution**:
- Check `BATTERY_PIN` definition matches hardware
- Verify voltage divider circuit (should be 2:1 ratio)
- Test ADC reading: `Serial.println(analogRead(BATTERY_PIN));`

### Serial Monitoring

**Connect to serial**: `pio device monitor --baud 460800`
**Filter output**: `pio device monitor --baud 460800 --filter esp32_exception_decoder`
**Exit monitor**: `Ctrl+C`

### Common Error Messages

**"WiFi connection failed"**: Check credentials and network availability
**"Failed to download image"**: Verify image URL and network connectivity
**"Failed to save configuration"**: NVS partition may be corrupted (erase flash)
**"Display initialization failed"**: Check SPI wiring and display connections

## Additional Resources

- **Blog Post**: https://blog.shvn.dev/posts/2025-esp32-spectra-e6/
- **PlatformIO Docs**: https://docs.platformio.org/
- **ESP32 Arduino Core**: https://github.com/espressif/arduino-esp32
- **GxEPD2 Library**: https://github.com/ZinggJM/GxEPD2
- **LilyGO T7-S3**: https://github.com/Xinyuan-LilyGO/T7-S3

## Quick Reference

### Serial Commands (None - device auto-runs)

This device has no interactive serial commands. All configuration is via web interface.

### Important Serial Output

```
Configuration loaded from persistent storage
WiFi credentials loaded: SSID='YourSSID', Password length=X
WiFi connected successfully
Downloaded image, size: X bytes
Going to deep sleep for 1800 seconds
```

### Key File Locations

| Purpose | File Path |
|---------|-----------|
| Entry point | `src/main.cpp` |
| Configuration struct | `src/ApplicationConfig.h` |
| Pin definitions | `include/boards.h` |
| Display settings | `src/DisplayType.h` |
| Build config | `platformio.ini` |
| Web interface | `data/config.html` |
| Dev credentials | `src/config_dev.h` (create locally) |

### Quick Build Commands

```bash
# Full rebuild
pio run --environment lilygo-t7-s3

# Clean and rebuild
pio run --target clean && pio run

# Upload firmware only
pio run --target upload

# Upload filesystem only
pio run --target uploadfs

# Full flash (firmware + filesystem)
pio run --target upload && pio run --target uploadfs

# Monitor serial
pio device monitor --baud 460800
```

---

**Last Updated**: 2025-11-16
**Document Version**: 1.0
**Target Firmware**: Latest main branch
