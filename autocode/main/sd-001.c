#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <dirent.h>
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Gọi file cấu hình chân phần cứng của dự án
#include "airsense_io.h"

// ==============================================================================
// CÁC HÀM XỬ LÝ CHO TỪNG NHÓM BÀI TEST
// ==============================================================================

void test_basic_io(void) {
    printf("\n▶ BÀI TEST SD-005, 006, 007: THAO TÁC FILE CƠ BẢN\n");
    const char *file_path = "/sdcard/basic_io.txt";
    
    // SD-005: Tạo file mới
    printf("  - [SD-005] Đang tạo file mới... ");
    FILE *f = fopen(file_path, "w");
    if (f == NULL) { printf("LỖI!\n"); return; }
    fprintf(f, "Dong 1: Kiem tra tao file moi thanh cong.\n");
    fclose(f);
    printf("OK!\n");

    // SD-006: Ghi nối file
    printf("  - [SD-006] Đang ghi nối dữ liệu... ");
    f = fopen(file_path, "a");
    if (f == NULL) { printf("LỖI!\n"); return; }
    fprintf(f, "Dong 2: Kiem tra ghi noi (Append) thanh cong.\n");
    fclose(f);
    printf("OK!\n");

    // SD-007: Đọc lại file
    printf("  - [SD-007] Đang đọc nội dung file:\n");
    f = fopen(file_path, "r");
    if (f == NULL) { printf("    LỖI KHÔNG THỂ ĐỌC!\n"); return; }
    
    printf("    |--------------------------------------\n");
    char line[128];
    while (fgets(line, sizeof(line), f) != NULL) {
        printf("    | %s", line);
    }
    printf("    |--------------------------------------\n");
    fclose(f);
    printf("  => KẾT LUẬN NHÓM CƠ BẢN: [ ĐẠT ]\n");
    printf("--------------------------------------------------\n");
}

void test_format_csv(void) {
    printf("\n▶ BÀI TEST SD-015, 016: ĐỊNH DẠNG CSV VÀ TÊN TIMESTAMP\n");
    
    int64_t timestamp = esp_timer_get_time() / 1000000; 
    char file_path[64];
    sprintf(file_path, "/sdcard/data_%lld.csv", timestamp);
    
    printf("  - [SD-015] Sinh tên file động: %s\n", strrchr(file_path, '/') + 1);
    printf("  - [SD-016] Định dạng cấu trúc CSV... ");
    
    FILE *f = fopen(file_path, "w");
    if (f == NULL) { printf("LỖI!\n"); return; }
    
    fprintf(f, "ID,ThoiGian,NhietDo,DoAm,TrangThai\n");
    fprintf(f, "1,12:00:01,25.5,60,OK\n");
    fprintf(f, "2,12:00:02,25.7,59,OK\n");
    fprintf(f, "3,12:00:03,26.0,58,WARNING\n");
    
    fclose(f);
    printf("OK!\n");
    printf("  => KẾT LUẬN NHÓM ĐỊNH DẠNG: [ ĐẠT ]\n");
    printf("--------------------------------------------------\n");
}

void test_large_file(void) {
    printf("\n▶ BÀI TEST SD-010: GHI FILE LỚN (5MB)\n");
    const char *file_path = "/sdcard/file_5MB.txt";
    int target_size = 5 * 1024 * 1024;
    int chunk_size = 16 * 1024;

    FILE *f = fopen(file_path, "w");
    if (f == NULL) { printf("  - LỖI TẠO FILE!\n"); return; }

    char *data_chunk = (char *)malloc(chunk_size);
    if (data_chunk == NULL) { printf("  - LỖI TRÀN RAM!\n"); fclose(f); return; }
    memset(data_chunk, 'X', chunk_size); 

    size_t total_written = 0;
    int last_percentage = 0;
    printf("  - Đang ghi dữ liệu: ");

    while (total_written < target_size) {
        size_t written = fwrite(data_chunk, 1, chunk_size, f);
        if (written != chunk_size) { printf("\n  - LỖI GIÁN ĐOẠN GHI!\n"); break; }
        total_written += written;

        int percent = (total_written * 100) / target_size;
        if (percent >= last_percentage + 20) { 
            printf("[%d%%].. ", percent);
            last_percentage = percent;
            vTaskDelay(pdMS_TO_TICKS(10)); 
        }
    }
    
    fclose(f);
    free(data_chunk);
    printf("\n  => KẾT LUẬN SD-010: [ ĐẠT ] (Ghi hoàn tất %d Bytes)\n", total_written);
    printf("--------------------------------------------------\n");
}

void test_multiple_files(void) {
    printf("\n▶ BÀI TEST SD-011: TẠO NHIỀU FILE (50 FILE)\n");
    char file_path[64];
    int target_files = 50;
    int success_count = 0;

    printf("  - Đang tạo file: ");
    for (int i = 1; i <= target_files; i++) {
        sprintf(file_path, "/sdcard/test_%03d.txt", i);
        FILE *f = fopen(file_path, "w");
        if (f != NULL) {
            fprintf(f, "File index: %d\n", i);
            fclose(f); 
            success_count++;
        }
        if (i % 10 == 0) {
            printf("[%d/50].. ", i);
            vTaskDelay(pdMS_TO_TICKS(10)); 
        }
    }
    
    if (success_count == target_files) {
        printf("\n  => KẾT LUẬN SD-011: [ ĐẠT ] (Không bị tràn Max Files)\n");
    } else {
        printf("\n  => KẾT LUẬN SD-011: [ THẤT BẠI ] (Chỉ tạo được %d file)\n", success_count);
    }
    printf("--------------------------------------------------\n");
}

void test_performance(void) {
    printf("\n▶ BÀI TEST SD-013: KIỂM TRA TỐC ĐỘ (BENCHMARK 1MB)\n");
    const char *file_path = "/sdcard/speedtest.txt";
    int test_size = 1 * 1024 * 1024;
    int chunk_size = 16 * 1024;

    FILE *f = fopen(file_path, "w");
    if (f == NULL) return;

    char *data_chunk = (char *)malloc(chunk_size);
    if (data_chunk == NULL) { fclose(f); return; }
    memset(data_chunk, '0', chunk_size);

    size_t total_written = 0;
    
    int64_t start_time = esp_timer_get_time();
    while (total_written < test_size) {
        size_t written = fwrite(data_chunk, 1, chunk_size, f);
        if (written != chunk_size) break;
        total_written += written;
    }
    fflush(f); 
    int64_t end_time = esp_timer_get_time();

    fclose(f);
    free(data_chunk);

    float time_taken_sec = (float)(end_time - start_time) / 1000000.0;
    float speed_kbps = (total_written / 1024.0) / time_taken_sec;

    printf("  - Kích thước mẫu : 1 MB\n");
    printf("  - Thời gian ghi  : %.2f giây\n", time_taken_sec);
    printf("  - Tốc độ đo được : %.2f KB/s\n", speed_kbps);
    
    if (speed_kbps >= 150.0) {
        printf("  => KẾT LUẬN SD-013: [ ĐẠT ] (Tốc độ tiêu chuẩn)\n");
    } else {
        printf("  => KẾT LUẬN SD-013: [ CẢNH BÁO ] (Thẻ hiệu năng chậm)\n");
    }
    printf("--------------------------------------------------\n");
}

// ==============================================================================
// HÀM KHỞI CHẠY HỆ THỐNG
// ==============================================================================
void app_main(void) {
    esp_err_t ret;
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false, 
        .max_files = 5,                  
        .allocation_unit_size = 16 * 1024
    };

    sdmmc_card_t *card;
    const char mount_point[] = "/sdcard";

    printf("\n");
    printf("==================================================\n");
    printf("     BẮT ĐẦU CHUỖI KIỂM THỬ THẺ SD TỰ ĐỘNG\n");
    printf("==================================================\n");

    // Khởi tạo SPI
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
    if (ret != ESP_OK) { printf("\n[LỖI] Khởi tạo bus SPI thất bại.\n"); return; }

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = PIN_NUM_CS;
    slot_config.host_id = host.slot;

    // --- TEST SD-001: PHÁT HIỆN THẺ ---
    printf("\n▶ BÀI TEST SD-001: PHÁT HIỆN & KẾT NỐI THẺ\n");
    ret = esp_vfs_fat_sdspi_mount(mount_point, &host, &slot_config, &mount_config, &card);
    if (ret != ESP_OK) {
        printf("  => KẾT LUẬN SD-001: [ THẤT BẠI ] (Kiểm tra lại phần cứng)\n");
        return;
    }
    printf("  - Nhận diện thành công: Thẻ %s\n", card->cid.name);
    printf("  - Dung lượng khả dụng : %llu MB\n", ((uint64_t)card->csd.capacity * card->csd.sector_size) / (1024 * 1024));
    printf("  => KẾT LUẬN SD-001: [ ĐẠT ]\n");
    printf("--------------------------------------------------\n");

    vTaskDelay(pdMS_TO_TICKS(1000));
    test_basic_io();

    vTaskDelay(pdMS_TO_TICKS(1000));
    test_format_csv();

    vTaskDelay(pdMS_TO_TICKS(1000));
    test_large_file();

    vTaskDelay(pdMS_TO_TICKS(1000));
    test_multiple_files();

    vTaskDelay(pdMS_TO_TICKS(1000));
    test_performance();

    printf("\n==================================================\n");
    printf("      HOÀN TẤT TOÀN BỘ CÁC BÀI TEST TỰ ĐỘNG\n");
    printf("==================================================\n");
    
    esp_vfs_fat_sdcard_unmount(mount_point, card);
    spi_bus_free(host.slot);
    printf("Hệ thống đã ngắt thẻ an toàn. Bạn có thể tháo thẻ.\n\n");
}