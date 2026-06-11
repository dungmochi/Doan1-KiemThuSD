#include <stdio.h>
#include <string.h>
#include <unistd.h>      // Bắt buộc phải có để dùng lệnh fsync()
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// File cấu hình chân phần cứng 
#include "airsense_io.h"

// ==========================================
// HÀM XỬ LÝ CHÍNH CỦA BÀI TEST SD-017
// ==========================================
void test_sd_017_flush_policy(void) {
    const char *file_path = "/sdcard/sd017_flush.txt";
    printf("\n--- BẮT ĐẦU BÀI TEST SD-017: CHÍNH SÁCH FLUSH DỮ LIỆU TỨC THÌ ---\n");

    FILE *f = fopen(file_path, "w"); // Mở file mới để ghi (ghi đè nếu đã có)
    if (f == NULL) {
        printf("LỖI: Không thể tạo file!\n");
        return;
    }

    printf("Hệ thống sẽ ghi từng dòng và ép lưu tức thì.\n");
    printf("CHUẨN BỊ SẴN TAY ĐỂ RÚT THẺ...\n\n");

    for (int i = 1; i <= 20; i++) {
        // 1. Khối sơ đồ: Ghi một dòng dữ liệu
        fprintf(f, "Dong du lieu kiem tra so %d - Flush Test\n", i);
        
        // 2. Khối sơ đồ: Lệnh ép dữ liệu xuống thẻ ngay
        fflush(f);             // Đẩy dữ liệu từ RAM C vào RAM hệ thống
        fsync(fileno(f));      // Đẩy dữ liệu từ RAM hệ thống xuống thẳng thẻ vật lý
        
        printf("[Đã ép lưu] Ghi xong dòng %d. >>> HÃY RÚT NÓNG THẺ NGAY BÂY GIỜ! <<<\n", i);
        
        // Dừng 3 giây để bạn có thời gian thao tác rút thẻ
        vTaskDelay(pdMS_TO_TICKS(3000)); 
    }

    fclose(f);
    printf("Hoàn tất 20 dòng. Test xong mà không rút thẻ à?\n");
}

// ==========================================
// HÀM KHỞI CHẠY HỆ THỐNG
// ==========================================
void app_main(void) {
    esp_err_t ret;
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false, 
        .max_files = 5,
        .allocation_unit_size = 16 * 1024
    };

    sdmmc_card_t *card;
    const char mount_point[] = "/sdcard";

    // Khởi tạo SPI và Mount thẻ
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .sclk_io_num = PIN_NUM_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };

    ret = spi_bus_initialize(host.slot, &bus_cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) return;

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    ret = esp_vfs_fat_sdspi_mount(mount_point, &host, &slot_config, &mount_config, &card);
    if (ret != ESP_OK) {
        printf("LỖI: Không thể kết nối thẻ. Vui lòng cắm thẻ vào trước khi bật nguồn.\n");
        return;
    }

    // Chạy bài test Flush
    test_sd_017_flush_policy();

    // Dọn dẹp (nếu không rút thẻ)
    esp_vfs_fat_sdcard_unmount(mount_point, card);
    spi_bus_free(host.slot);
}