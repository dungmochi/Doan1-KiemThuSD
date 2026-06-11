#include <stdio.h>
#include <string.h>
#include <unistd.h>      // Thư viện chứa lệnh fsync()
#include <sys/stat.h>
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// File cấu hình chân phần cứng 
#include "airsense_io.h"

void app_main(void) {
    esp_err_t ret;
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false, 
        .max_files = 5,
        .allocation_unit_size = 16 * 1024
    };

    sdmmc_card_t *card;
    const char mount_point[] = "/sdcard";
    const char file_path[] = "/sdcard/sd014_test.txt";

    printf("\n--- BẮT ĐẦU BÀI TEST SD-014: MẤT NGUỒN KHI ĐANG GHI ---\n");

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
        printf("LỖI: Không thể đọc thẻ.\n");
        return;
    }

    // ==========================================
    // KIỂM TRA XEM ĐÂY LÀ LẦN CHẠY NÀO (TRƯỚC HAY SAU KHI MẤT ĐIỆN)
    // ==========================================
    struct stat st;
    if (stat(file_path, &st) == 0) {
        // PHA 2: SAU KHI BỊ NGẮT NGUỒN VÀ KHỞI ĐỘNG LẠI
        printf("Hệ thống phát hiện file đang ghi dở từ phiên làm việc trước...\n");
        printf("Đang mở file ra kiểm tra (Khối sơ đồ 3)...\n");
        
        FILE *f = fopen(file_path, "r");
        if (f != NULL) {
            char line[64];
            int line_count = 0;
            printf("--- Nội dung cứu được ---\n");
            while (fgets(line, sizeof(line), f) != NULL) {
                printf("%s", line);
                line_count++;
            }
            fclose(f);
            
            // Khối hình thoi: Dữ liệu cũ còn nguyên?
            if (line_count > 0) {
                printf("\n>>> KẾT LUẬN SD-014: ĐẠT - An toàn nguồn (Đã cứu được %d dòng) <<<\n", line_count);
            } else {
                printf("\n>>> KẾT LUẬN SD-014: THẤT BẠI - File trống rỗng, mất trắng dữ liệu <<<\n");
            }
            
            // Xóa file đi để lần sau có thể test lại từ đầu
            unlink(file_path); 
        } else {
            printf("\n>>> KẾT LUẬN SD-014: THẤT BẠI - File bị hỏng, không thể mở đọc <<<\n");
        }

    } else {
        // PHA 1: CHƯA CÓ FILE, BẮT ĐẦU GHI VÀ CHỜ BỊ CẮT ĐIỆN
        printf("Tạo file mới. Bắt đầu ghi dữ liệu chậm...\n");
        FILE *f = fopen(file_path, "w");
        if (f == NULL) return;

        for (int i = 1; i <= 100; i++) {
            fprintf(f, "Du lieu quan trong - Dong so %d\n", i);
            
            // BÍ QUYẾT CHỐNG MẤT DỮ LIỆU: Ép dữ liệu từ RAM xuống thẻ nhớ ngay lập tức!
            fflush(f);
            fsync(fileno(f)); 

            printf("Đang ghi dòng %d... [HÃY BẤM NÚT EN/RST HOẶC RÚT DÂY ĐIỆN NGAY BÂY GIỜ!]\n", i);
            
            vTaskDelay(pdMS_TO_TICKS(1000)); // Dừng 1 giây để cho bạn kịp rút điện
        }
        
        fclose(f);
        printf("Ghi xong mà bạn không rút điện à? Test lại đi nhé!\n");
    }

    // Dọn dẹp
    esp_vfs_fat_sdcard_unmount(mount_point, card);
    spi_bus_free(host.slot);
}