#include <M5Unified.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <cstdio>

namespace {

constexpr const char* TAG = "SP_MAIN";

const char* board_to_string(m5::board_t board) {
    switch (board) {
        case m5::board_t::board_M5StickS3:     return "M5StickS3";
        case m5::board_t::board_M5StickCPlus2: return "M5StickCPlus2";
        case m5::board_t::board_M5StickCPlus:  return "M5StickCPlus";
        case m5::board_t::board_M5StickC:      return "M5StickC";
        case m5::board_t::board_M5Stack:       return "M5Stack";
        case m5::board_t::board_M5StackCore2:  return "M5StackCore2";
        case m5::board_t::board_M5StackCoreS3: return "M5StackCoreS3";
        case m5::board_t::board_M5AtomS3:      return "M5AtomS3";
        case m5::board_t::board_M5Cardputer:   return "M5Cardputer";
        case m5::board_t::board_unknown:       return "Unknown";
        default:                               return "Other";
    }
}

const char* imu_to_string(m5::imu_t imu) {
    switch (imu) {
        case m5::imu_t::imu_none:       return "None";
        case m5::imu_t::imu_sh200q:     return "SH200Q";
        case m5::imu_t::imu_mpu6050:    return "MPU6050";
        case m5::imu_t::imu_mpu6886:    return "MPU6886";
        case m5::imu_t::imu_mpu9250:    return "MPU9250";
        case m5::imu_t::imu_bmi270:     return "BMI270";
        case m5::imu_t::imu_lsm6ds3trc: return "LSM6DS3TRC";
        case m5::imu_t::imu_unknown:
        default:                        return "Unknown";
    }
}

}  // namespace

extern "C" void app_main(void) {
    auto cfg = M5.config();
    M5.begin(cfg);

    const m5::board_t board = M5.getBoard();
    const char* board_name = board_to_string(board);
    const bool imu_ok = M5.Imu.isEnabled();
    const char* imu_name = imu_to_string(M5.Imu.getType());
    const int32_t bat_init = M5.Power.getBatteryLevel();
    const int32_t disp_w = M5.Display.width();
    const int32_t disp_h = M5.Display.height();

    ESP_LOGI(TAG, "StillPalm v0.0 (Phase 0 Smoke Test)");
    ESP_LOGI(TAG, "Board: %s (id=%d), Display: %ldx%ld",
             board_name, static_cast<int>(board),
             static_cast<long>(disp_w), static_cast<long>(disp_h));
    ESP_LOGI(TAG, "IMU: %s (type=%s), Battery: %ld%%",
             imu_ok ? "OK" : "DISABLED", imu_name, static_cast<long>(bat_init));

    M5.Display.setRotation(0);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextWrap(false);

    const bool compact = (M5.Display.width() < 100);
    const uint8_t title_size = compact ? 1 : 2;
    const uint8_t body_size = 1;
    const int32_t line_h = compact ? 12 : 16;
    int32_t y = 4;

    M5.Display.setTextSize(title_size);
    M5.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5.Display.setCursor(4, y);
    M5.Display.print(compact ? "StillPalm v0" : "StillPalm");
    y += compact ? 14 : 22;

    M5.Display.setTextSize(body_size);
    M5.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5.Display.setCursor(4, y);
    M5.Display.printf("v0.0  %s", board_name);
    y += line_h;

    M5.Display.setCursor(4, y);
    M5.Display.setTextColor(imu_ok ? TFT_GREEN : TFT_RED, TFT_BLACK);
    M5.Display.printf("IMU: %s", imu_ok ? imu_name : "FAIL");
    y += line_h;

    const int32_t y_bat = y;
    y += line_h + 4;

    M5.Display.drawFastHLine(4, y - 3, M5.Display.width() - 8, TFT_DARKGREY);

    const int32_t y_acc_hdr = y;
    M5.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5.Display.setCursor(4, y_acc_hdr);
    M5.Display.print("ACC (g)");
    const int32_t y_acc = y_acc_hdr + line_h;

    const int32_t y_gyr_hdr = y_acc + (line_h * 3) + 4;
    M5.Display.setTextColor(TFT_ORANGE, TFT_BLACK);
    M5.Display.setCursor(4, y_gyr_hdr);
    M5.Display.print("GYR (dps)");
    const int32_t y_gyr = y_gyr_hdr + line_h;

    uint32_t tick = 0;
    char buf[32];

    while (true) {
        M5.update();

        m5::IMU_Class::imu_data_t imu{};
        if (imu_ok) {
            M5.Imu.update();
            M5.Imu.getImuData(&imu);
        }

        const int32_t bat = M5.Power.getBatteryLevel();
        const bool chg = M5.Power.isCharging();

        M5.Display.setTextSize(body_size);
        M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);

        if (bat >= 0) {
            std::snprintf(buf, sizeof(buf), "BAT: %3ld%%%s   ",
                          static_cast<long>(bat), chg ? " CHG" : "");
        } else {
            std::snprintf(buf, sizeof(buf), "BAT:  --%%      ");
        }
        M5.Display.setCursor(4, y_bat);
        M5.Display.print(buf);

        if (imu_ok) {
            std::snprintf(buf, sizeof(buf), "X: %+6.2f   ", imu.accel.x);
            M5.Display.setCursor(4, y_acc);
            M5.Display.print(buf);

            std::snprintf(buf, sizeof(buf), "Y: %+6.2f   ", imu.accel.y);
            M5.Display.setCursor(4, y_acc + line_h);
            M5.Display.print(buf);

            std::snprintf(buf, sizeof(buf), "Z: %+6.2f   ", imu.accel.z);
            M5.Display.setCursor(4, y_acc + line_h * 2);
            M5.Display.print(buf);

            std::snprintf(buf, sizeof(buf), "X: %+7.1f  ", imu.gyro.x);
            M5.Display.setCursor(4, y_gyr);
            M5.Display.print(buf);

            std::snprintf(buf, sizeof(buf), "Y: %+7.1f  ", imu.gyro.y);
            M5.Display.setCursor(4, y_gyr + line_h);
            M5.Display.print(buf);

            std::snprintf(buf, sizeof(buf), "Z: %+7.1f  ", imu.gyro.z);
            M5.Display.setCursor(4, y_gyr + line_h * 2);
            M5.Display.print(buf);
        }

        if ((tick % 20) == 0) {
            ESP_LOGI(TAG, "bat=%ld%% chg=%d acc=[%+.2f,%+.2f,%+.2f] gyr=[%+.1f,%+.1f,%+.1f]",
                     static_cast<long>(bat), chg ? 1 : 0,
                     imu.accel.x, imu.accel.y, imu.accel.z,
                     imu.gyro.x, imu.gyro.y, imu.gyro.z);
        }

        ++tick;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
