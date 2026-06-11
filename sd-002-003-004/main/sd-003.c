#include <stdio.h>
#include <string.h>
#include <unistd.h>      // Thư viện hỗ trợ fsync
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Gọi file cấu hình chân phần cứng của dự án
#include "airsense_io.h"

void app_main(void) {
    esp_err_t ret;
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false, 
        .max_files = 5,                  
        .allocation_unit_size = 16 * 1024
    };

    sdmmc_card_t *card = NULL;
    const char mount_point[] = "/sdcard";

    printf("\n==================================================\n");
    printf("   BẮT ĐẦU CHUỖI TEST THAO TÁC NÓNG (HOT-PLUG)\n");
    printf("==================================================\n");
    printf("⚠️ LƯU Ý TRƯỚC KHI CHẠY:\n");
    printf("Hãy chắc chắn bạn ĐÃ RÚT THẺ SD ra khỏi mạch!\n");
    printf("Chuẩn bị sẵn thẻ trên tay để cắm vào khi có thông báo.\n");
    printf("Đếm ngược 3 giây để hệ thống bắt đầu...\n");
    vTaskDelay(3000 / portTICK_PERIOD_MS);

    // Khởi tạo bus SPI (Chỉ làm 1 lần cho cả 3 bài)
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
    if (ret != ESP_OK) { printf("\n[LỖI] Khởi tạo SPI thất bại.\n"); return; }

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    // -----------------------------------------------------------
    // ▶ BÀI TEST SD-002: KHÔNG CÓ THẺ
    // -----------------------------------------------------------
    printf("\n▶ BÀI TEST SD-002: KHỞI ĐỘNG KHÔNG CÓ THẺ\n");
    printf("  - Đang thử kết nối thẻ...\n");

    ret = esp_vfs_fat_sdspi_mount(mount_point, &host, &slot_config, &mount_config, &card);
    if (ret != ESP_OK) {
        printf("  - Hệ thống phát hiện không có thẻ!\n");
        printf("  => KẾT LUẬN SD-002: [ ĐẠT ]\n");
    } else {
        printf("  - Hệ thống phát hiện CÓ thẻ!\n");
        printf("  => KẾT LUẬN SD-002: [ THẤT BẠI ] (Bạn quên chưa rút thẻ ra trước khi nạp code)\n");
        esp_vfs_fat_sdcard_unmount(mount_point, card);
        return; // Bắt buộc dừng để làm lại
    }
    printf("--------------------------------------------------\n");

    // -----------------------------------------------------------
    // CHỜ NGƯỜI DÙNG CẮM THẺ VÀO ĐỂ LÀM BÀI 003
    // -----------------------------------------------------------
    printf("\n[ YÊU CẦU CỦA HỆ THỐNG ]\n");
    printf(">>> HÃY CẮM THẺ SD VÀO KHE NGAY BÂY GIỜ! <<<\n");
    printf("Đang chờ thẻ...\n");

    while (1) {
        ret = esp_vfs_fat_sdspi_mount(mount_point, &host, &slot_config, &mount_config, &card);
        if (ret == ESP_OK) {
            printf("\n  - Đã nhận diện thẻ: %s\n", card->cid.name);
            break;
        }
        vTaskDelay(1000 / portTICK_PERIOD_MS); // Quét lại sau mỗi giây
    }
    printf("--------------------------------------------------\n");

    // -----------------------------------------------------------
    // ▶ BÀI TEST SD-003: RÚT THẺ KHI ĐANG CHẠY
    // -----------------------------------------------------------
    printf("\n▶ BÀI TEST SD-003: RÚT THẺ ĐỘT NGỘT\n");
    FILE *f = fopen("/sdcard/hotplug_test.txt", "w");
    if (f == NULL) { printf("  - Lỗi không tạo được file!\n"); return; }

    printf("  - Bắt đầu ghi dữ liệu chậm...\n");
    printf(">>> CHUẨN BỊ TAY... HÃY RÚT NÓNG THẺ NGAY TRONG LÚC NÀY! <<<\n\n");

    bool is_removed = false;
    for (int i = 1; i <= 30; i++) {
        int w = fprintf(f, "Ghi dong thu %d\n", i);
        fflush(f);
        int s = fsync(fileno(f));

        if (w < 0 || s < 0) {
            printf("\n  - Phát hiện mất kết nối! Lệnh ghi bị hệ thống từ chối.\n");
            is_removed = true;
            break; // Thoát vòng lặp khi thẻ bị rút
        } else {
            printf("  ...Đang ghi dòng %d\n", i);
        }
        vTaskDelay(1500 / portTICK_PERIOD_MS); // Nghỉ 1.5 giây mỗi dòng để bạn có đủ thời gian rút
    }

    if (is_removed) {
        printf("  => KẾT LUẬN SD-003: [ ĐẠT ] (Bắt được lỗi phần cứng)\n");
    } else {
        printf("  => KẾT LUẬN SD-003: [ THẤT BẠI ] (Bạn không rút thẻ)\n");
    }

    // Bắt buộc dọn dẹp hệ thống file ảo (VFS) dù thẻ đã bị rút để làm bài 004
    fclose(f);
    esp_vfs_fat_sdcard_unmount(mount_point, card);
    printf("--------------------------------------------------\n");

    // -----------------------------------------------------------
    // ▶ BÀI TEST SD-004: CẮM LẠI SD (PHỤC HỒI)
    // -----------------------------------------------------------
    printf("\n▶ BÀI TEST SD-004: PHỤC HỒI KHI CẮM LẠI THẺ\n");
    printf(">>> HÃY CẮM LẠI CHIẾC THẺ ĐÓ VÀO KHE! <<<\n");
    printf("Hệ thống đang cố gắng tự động Mount lại...\n");

    int retry_count = 0;
    while (1) {
        ret = esp_vfs_fat_sdspi_mount(mount_point, &host, &slot_config, &mount_config, &card);
        if (ret == ESP_OK) {
            printf("\n  - Mount lại thành công!\n");
            printf("  => KẾT LUẬN SD-004: [ ĐẠT ] (Hệ thống phục hồi an toàn, không bị treo)\n");
            break;
        }
        retry_count++;
        if (retry_count % 3 == 0) printf("  ... Vẫn đang đợi thẻ...\n");
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
    printf("--------------------------------------------------\n");

    // Dọn dẹp hoàn toàn để kết thúc
    esp_vfs_fat_sdcard_unmount(mount_point, card);
    spi_bus_free(host.slot);
    printf("\n==================================================\n");
    printf("      HOÀN TẤT CHUỖI TEST THAO TÁC NÓNG\n");
    printf("==================================================\n");
}