#include <M5Cardputer.h>
#include <SPI.h>
#include <SD.h>
#include <esp_timer.h>

namespace {
M5Canvas panel(&M5Cardputer.Display);
bool mounted = false;
uint64_t totalMiB = 0, usedMiB = 0;
bool details = false;
uint32_t lastDraw = 0;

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
        line(46, "microSD", mounted ? "Mounted" : "Unavailable");
        line(64, "Total", mounted ? String(uint32_t(totalMiB)) + " MiB" : String("-"));
        line(82, "Used", mounted ? String(uint32_t(usedMiB)) + " MiB" : String("-"));
        line(100, "Built", __DATE__ " " __TIME__);
    }
    panel.setTextFont(1);
    panel.setTextColor(0x7FFB);
    panel.drawString(details ? "02 / 02    ANY KEY  >  SYSTEM" : "01 / 02    ANY KEY  >  STORAGE", 9, 122);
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
    SPI.begin(40, 39, 14, 12);
    mounted = SD.begin(12, SPI, 4000000) && SD.cardType() != CARD_NONE;
    if (mounted) {
        totalMiB = SD.totalBytes() >> 20;
        usedMiB = SD.usedBytes() >> 20;
    }
}

void loop() {
    M5Cardputer.update();
    bool pressed = M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed();
    if (pressed) details = !details;
    if (pressed || millis() - lastDraw >= 1000) {
        lastDraw = millis();
        render();
    }
    delay(10);
}
