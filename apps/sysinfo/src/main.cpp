#include <M5Cardputer.h>
#include <driver/spi_common.h>
#include <driver/sdspi_host.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>
#include <ff.h>
#include <esp_timer.h>

namespace {
M5Canvas panel(&M5Cardputer.Display);
bool mounted = false;
uint64_t totalMiB = 0, usedMiB = 0;
bool details = false;
uint32_t lastDraw = 0;

String sdStatus = "Not checked";
sdmmc_card_t* card = nullptr;
spi_host_device_t busId = SPI2_HOST;
bool busReady = false;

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
        totalMiB = (clusterBytes * (fs->n_fatent - 2)) >> 20;
        usedMiB = (clusterBytes * (fs->n_fatent - 2 - freeClusters)) >> 20;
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
        line(28, "Target", "Cardputer ADV");
        line(46, "microSD", sdStatus);
        line(64, "Total", mounted ? String(uint32_t(totalMiB)) + " MiB" : String("-"));
        line(82, "Used", mounted ? String(uint32_t(usedMiB)) + " MiB" : String("-"));
        line(100, "Built", __DATE__ " " __TIME__);
    }
    panel.setTextFont(1);
    panel.setTextColor(0x7FFB);
    panel.drawString(details ? "02 / 02   R: RETRY   OTHER: SYSTEM" : "01 / 02    ANY KEY  >  STORAGE", 9, 122);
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
    bool pressed = M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed();
    if (pressed && details && M5Cardputer.Keyboard.isKeyPressed('r')) {
        sdStatus = "Checking...";
        mounted = false;
        render();
        probeStorage();
    } else if (pressed) {
        details = !details;
    }
    if (pressed || millis() - lastDraw >= 1000) {
        lastDraw = millis();
        render();
    }
    delay(10);
}
