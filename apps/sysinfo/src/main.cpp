#include <M5Cardputer.h>
#include "../../common/controls.h"
#include <driver/spi_common.h>
#include <driver/sdspi_host.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>
#include <ff.h>
#include <mbedtls/sha256.h>
#include <errno.h>
#include <esp_timer.h>
#include <esp_sleep.h>

namespace {
M5Canvas panel(&M5Cardputer.Display);
bool mounted = false;
uint64_t totalMiB = 0, usedKiB = 0;
bool details = false;
uint32_t lastDraw = 0;

String sdStatus = "Not checked";
sdmmc_card_t* card = nullptr;
spi_host_device_t busId = SPI2_HOST;
bool busReady = false;

String firstAttempt, fileStatus;
pocketops::Controls controls() {
    return pocketops::readControls(M5Cardputer.Keyboard);
}

void exitToLauncher() {
    panel.fillSprite(0x0863);
    panel.setTextColor(0x7FFB);
    panel.setTextFont(2);
    panel.drawCenterString("Returning to Launcher", 120, 40);
    panel.setTextColor(0xFFFF);
    panel.drawCenterString("ENTER at splash for menu", 120, 71);
    panel.pushSprite(0, 0);
    if (card) {
        esp_vfs_fat_sdcard_unmount("/sdcard", card);
        card = nullptr;
    }
    if (busReady) spi_bus_free(busId);
    // Wait for release so the launcher does not consume ESC as a shortcut.
    do {
        delay(15);
        M5Cardputer.update();
    } while (controls().reserved());
    delay(650);
    // Launcher can intercept deep-sleep wakes. Keep its boot policy intact.
    if (esp_sleep_enable_timer_wakeup(300000ULL) == ESP_OK) {
        M5Cardputer.Display.setBrightness(0);
        esp_deep_sleep_start();
    }
    ESP.restart();
}

void verifyPreviousRelease() {
    const char* expected = "5ae69349d728056b6cabeca5be276e664e548e0f9352b384cda50484eedc037a";
    size_t expectedSize = 594336;
    FILE* in = fopen("/sdcard/Projects/PocketOps/sysinfo-v0.1.2.bin", "rb");
    if (!in && errno == ENOENT) {
        expected = "94fd9c0054e71f3739bc01aa2a888f281c840ddd4f86b8af61f57b64cb24d650";
        expectedSize = 610416;
        in = fopen("/sdcard/Projects/PocketOps/sysinfo-v0.1.4.bin", "rb");
    }
    if (!in) {
        fileStatus = errno == ENOENT ? "File missing" : "Open failed";
        return;
    }
    static uint8_t block[4096];
    uint8_t hash[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok = mbedtls_sha256_starts_ret(&ctx, 0) == 0;
    size_t bytes = 0;
    while (ok && bytes <= expectedSize) {
        size_t n = fread(block, 1, sizeof(block), in);
        if (!n) break;
        bytes += n;
        ok = mbedtls_sha256_update_ret(&ctx, block, n) == 0;
        M5Cardputer.update();
        if (controls().exitRequested()) {
            fclose(in);
            mbedtls_sha256_free(&ctx);
            exitToLauncher();
            return;
        }
        delay(1);
    }
    ok = ok && !ferror(in) && mbedtls_sha256_finish_ret(&ctx, hash) == 0;
    fclose(in);
    mbedtls_sha256_free(&ctx);
    if (!ok) { fileStatus = "Read error"; return; }
    if (bytes != expectedSize) { fileStatus = "Size mismatch"; return; }
    char hex[65];
    for (int i = 0; i < 32; ++i) snprintf(hex + i*2, 3, "%02x", hash[i]);
    fileStatus = strcmp(hex, expected) == 0 ? "SHA-256 OK" : "Hash mismatch";
}

void probeStorage() {
    firstAttempt = "-";
    fileStatus = "-";
    mounted = false;
    if (card) {
        esp_vfs_fat_sdcard_unmount("/sdcard", card);
        card = nullptr;
    }
    if (!busReady) {
        pinMode(12, OUTPUT);
        digitalWrite(12, HIGH);
        spi_bus_config_t bus = {};
        bus.mosi_io_num = 14;
        bus.miso_io_num = 39;
        bus.sclk_io_num = 40;
        bus.quadwp_io_num = bus.quadhd_io_num = -1;
        bus.max_transfer_sz = 4096;
        // Never take over a bus already owned by the display driver.
        for (auto id : {SPI2_HOST, SPI3_HOST}) {
            esp_err_t err = spi_bus_initialize(id, &bus, SPI_DMA_CH_AUTO);
            if (err == ESP_OK) {
                busId = id;
                busReady = true;
                break;
            }
            sdStatus = "SPI 0x" + String(err, HEX);
        }
        if (!busReady) return;
    }
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = busId;
    sdspi_device_config_t dev = SDSPI_DEVICE_CONFIG_DEFAULT();
    dev.host_id = busId;
    dev.gpio_cs = GPIO_NUM_12;
    esp_vfs_fat_sdmmc_mount_config_t opts = {};
    opts.format_if_mount_failed = false;
    opts.max_files = 4;
    for (int khz : {10000, 1000}) {
        delay(150);
        host.max_freq_khz = khz;
        sdmmc_card_t* found = nullptr;
        esp_err_t err = esp_vfs_fat_sdspi_mount("/sdcard", &host, &dev, &opts, &found);
        if (err != ESP_OK) {
            sdStatus = "Mount 0x" + String(err, HEX);
            if (khz == 10000) firstAttempt = sdStatus;
            continue;
        }
        card = found;
        FATFS* fs = nullptr;
        DWORD freeClusters = 0;
        // System Info mounts only one FAT volume, at drive 0.
        FRESULT rc = f_getfree("0:", &freeClusters, &fs);
        if (rc != FR_OK || !fs) {
            sdStatus = "FAT " + String(int(rc));
            return;
        }
        const uint64_t clusterBytes = uint64_t(fs->csize) * card->csd.sector_size;
        totalMiB = (clusterBytes * (fs->n_fatent - 2)) >> 20;
        usedKiB = (clusterBytes * (fs->n_fatent - 2 - freeClusters)) >> 10;
        if (khz == 10000) firstAttempt = "OK";
        fileStatus = "Press T";
        mounted = true;
        sdStatus = "OK " + String(khz/1000) + " MHz";
        return;
    }
}

void line(int y, const char* label, const String& value) {
    panel.setTextColor(0x9D36);
    panel.drawString(label, 9, y);
    panel.setTextColor(0xFFFF);
    panel.drawRightString(value, 231, y);
}

void render() {
    panel.fillSprite(0x0863);
    panel.fillRect(0, 0, 240, 24, 0x126B);
    panel.setTextFont(2);
    panel.setTextColor(0x7FFB);
    panel.drawString("PocketOps  /  System Info", 8, 4);
    panel.drawRightString("v" APP_VERSION, 231, 4);
    if (!details) {
        line(28, "CPU", String(ESP.getChipModel()) + "  " + ESP.getCpuFreqMHz() + " MHz");
        line(46, "Free heap", String(ESP.getFreeHeap()/1024) + " KiB");
        line(64, "Flash", String(ESP.getFlashChipSize()/1048576) + " MiB");
        int battery = M5Cardputer.Power.getBatteryLevel();
        line(82, "Battery (est.)", battery < 0 ? String("N/A") : String(battery) + "%");
        line(100, "Uptime", String(uint32_t(esp_timer_get_time()/1000000)) + " s");
    } else {
        line(28, "10 MHz", firstAttempt);
        line(46, "microSD", sdStatus);
        line(64, "Total", mounted ? String(uint32_t(totalMiB)) + " MiB" : String("-"));
        line(82, "Used", mounted ? String(uint32_t(usedKiB)) + " KiB" : String("-"));
        line(100, "SD file", fileStatus);
    }
    panel.setTextFont(1);
    panel.setTextColor(0x7FFB);
    panel.drawString(details ? "FN+ESC:EXIT R:RETRY T:TEST SPC:SYS" : "FN+ESC:EXIT    SPC:STORAGE", 9, 122);
    panel.pushSprite(0, 0);
}
}

void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    // Keep the board's native landscape orientation. Rotation 1 is portrait on ADV.
    auto& screen = M5Cardputer.Display;
    if (screen.width() < screen.height()) {
        screen.setRotation(0);
    }
    panel.setColorDepth(8);
    panel.createSprite(screen.width(), screen.height());
    render();
    delay(250);
    probeStorage();
}

void loop() {
    M5Cardputer.update();
    if (controls().exitRequested()) { exitToLauncher(); return; }
    // Ignore both halves of a chord, including releases in either order.
    static bool armed = true;
    bool pressed = armed && M5Cardputer.Keyboard.isPressed() && !controls().reserved();
    armed = !M5Cardputer.Keyboard.isPressed();
    if (pressed && details && M5Cardputer.Keyboard.isKeyPressed('r')) {
        firstAttempt = fileStatus = "-";
        sdStatus = "Checking...";
        mounted = false;
        render();
        probeStorage();
    } else if (pressed && details && mounted && M5Cardputer.Keyboard.isKeyPressed('t')) {
        fileStatus = "Reading...";
        render();
        verifyPreviousRelease();
    } else if (pressed) {
        details = !details;
    }
    if (pressed || millis() - lastDraw >= 1000) {
        lastDraw = millis();
        render();
    }
    delay(10);
}
