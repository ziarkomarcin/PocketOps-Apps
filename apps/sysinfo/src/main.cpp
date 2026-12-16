#include <M5Cardputer.h>
#include "../../common/controls.h"
#include <driver/spi_common.h>
#include <driver/sdspi_host.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>
#include <ff.h>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#include "capacity.h"
#include <esp_timer.h>
#include <esp_sleep.h>

namespace {
M5Canvas panel(&M5Cardputer.Display);
bool mounted = false;
uint64_t totalBytes = 0, freeBytes = 0;
enum Page { SYSTEM_PAGE, MEMORY_PAGE, STORAGE_PAGE };
Page page = SYSTEM_PAGE;
sysinfo::FlashSpace flash{};
uint32_t slotBytes = 0;
void measureFlash() {
    sysinfo::Region list[96];
    size_t n = 0;
    auto it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
    while (it) {
        if (n >= 96) { esp_partition_iterator_release(it); return; }
        auto part = esp_partition_get(it);
        list[n++] = {part->address, part->size};
        it = esp_partition_next(it);
    }
    flash = sysinfo::measure(list, n, ESP.getFlashChipSize());
    auto running = esp_ota_get_running_partition();
    if (running) slotBytes = running->size;
}

String sizeText(uint64_t bytes) {
    if (bytes < 1024) return String(uint32_t(bytes)) + " B";
    if (bytes < 1048576) return String(uint32_t(bytes/1024)) + " KiB";
    if (bytes < 1073741824ULL) return String(double(bytes)/1048576.0, 2) + " MiB";
    return String(double(bytes)/1073741824.0, 3) + " GiB";
}
uint32_t lastDraw = 0;

String sdStatus = "Not checked";
sdmmc_card_t* card = nullptr;
spi_host_device_t busId = SPI2_HOST;
bool busReady = false;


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

void probeStorage() {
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
        if (fs->n_fatent < 2 || freeClusters > fs->n_fatent-2 || !clusterBytes) {
            sdStatus = "Invalid FAT";
            return;
        }
        totalBytes = clusterBytes * (fs->n_fatent - 2);
        freeBytes = clusterBytes * freeClusters;
        mounted = true;
        sdStatus = "Ready";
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
    panel.drawString("SysInfo", 8, 4);
    panel.drawRightString("v" APP_VERSION, 231, 4);
    panel.setTextColor(0xFFFF);
    panel.drawCenterString(page == SYSTEM_PAGE ? "System" : page == MEMORY_PAGE ? "Memory" : "Storage", 120, 4);
    if (page == SYSTEM_PAGE) {
        line(28, "CPU (MHz)", String(ESP.getChipModel()) + " (" + ESP.getCpuFreqMHz() + "MHz)");
        line(46, "Flash", sizeText(ESP.getFlashChipSize()));
        line(64, "Free Flash", flash.valid ? sizeText(flash.unallocated) : String("N/A"));
        int battery = M5Cardputer.Power.getBatteryLevel();
        line(82, "Battery (est.)", battery < 0 ? String("N/A") : String(battery) + "%");
        line(100, "Uptime", String(uint32_t(esp_timer_get_time()/1000000)) + " s");
    } else if (page == MEMORY_PAGE) {
        line(28, "RAM heap", sizeText(ESP.getHeapSize()));
        line(46, "Free RAM", sizeText(ESP.getFreeHeap()));
        line(64, "Largest RAM block", sizeText(ESP.getMaxAllocHeap()));
        line(82, "App partition", slotBytes ? sizeText(slotBytes) : String("N/A"));
        line(100, "Largest flash gap", flash.valid ? sizeText(flash.largestGap) : String("N/A"));
    } else {
        line(28, "microSD", sdStatus);
        line(46, "Total", mounted ? sizeText(totalBytes) : String("-"));
        line(64, "Used", mounted ? sizeText(totalBytes-freeBytes) : String("-"));
        line(82, "Free", mounted ? sizeText(freeBytes) : String("-"));
        panel.fillRoundRect(9, 106, 222, 6, 3, 0x2946);
        if (mounted && totalBytes > freeBytes) {
            const int pixels = int(222*(totalBytes-freeBytes)/totalBytes);
            panel.fillRect(9, 106, pixels ? pixels : 1, 6, 0x7FFB);
        }
    }
    panel.setTextFont(1);
    panel.setTextColor(0x7FFB);
    panel.drawString(page == STORAGE_PAGE ? "SPC:NEXT  R:REFRESH  FN+ESC:EXIT" : "SPC:NEXT  ESC:HOME  FN+ESC:EXIT", 9, 122);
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
    measureFlash();
    render();
    delay(250);
    probeStorage();
}

void loop() {
    M5Cardputer.update();
    if (controls().exitRequested()) { exitToLauncher(); return; }
    static bool armed = true;
    auto& kb = M5Cardputer.Keyboard;
    const auto keys = controls();
    const bool pressed = armed && kb.isPressed() && !keys.fn;
    armed = !kb.isPressed();
    if (pressed && keys.esc) {
        page = SYSTEM_PAGE;
    } else if (pressed && page == STORAGE_PAGE && kb.isKeyPressed('r')) {
        sdStatus = "Checking...";
        mounted = false;
        render();
        probeStorage();
    } else if (pressed && kb.isKeyPressed(' ')) {
        page = Page((int(page)+1)%3);
    }
    if (pressed || millis() - lastDraw >= 1000) {
        lastDraw = millis();
        render();
    }
    delay(10);
}
