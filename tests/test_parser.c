// SPDX-License-Identifier: GPL-3.0-or-later

#include "../lto_cm_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        if(!(condition)) {                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
            failures++;                                                                   \
        }                                                                                 \
    } while(0)

static bool close_to(double actual, double expected, double tolerance) {
    const double difference = actual > expected ? actual - expected : expected - actual;
    return difference <= tolerance;
}

static uint8_t* load_fixture(const char* path, size_t* size) {
    FILE* file = fopen(path, "rb");
    if(!file) return NULL;
    fseek(file, 0, SEEK_END);
    const long length = ftell(file);
    rewind(file);
    if(length <= 0) {
        fclose(file);
        return NULL;
    }
    uint8_t* data = malloc((size_t)length);
    if(!data || (fread(data, 1, (size_t)length, file) != (size_t)length)) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

static void test_lto5_health(void) {
    size_t size = 0;
    uint8_t* data = load_fixture("tests/fixtures/lto5_health.bin", &size);
    CHECK(data != NULL);
    if(!data) return;

    LtoCmParser parser = {
        .data = data,
        .size = size,
        .blocks_read = NULL,
        .block_count = size / LTO_CM_BLOCK_SIZE,
    };
    LtoMediaInfo info = {0};
    LtoHealth health;
    CHECK(lto_cm_identify_media(&parser, &info));
    CHECK(info.media_kind == LtoMediaData);
    CHECK(info.generation == 5U);
    CHECK(info.cartridge_type == 0x0010U);
    CHECK(!info.worm);
    CHECK(lto_cm_parse_health(&parser, &info, &health));
    CHECK(strcmp(health.manufacture_date, "2024-01-02") == 0);
    CHECK(health.load_count == 42U);
    CHECK(!health.uninitialized);
    CHECK(close_to(health.written_tb, 0.002473, 0.000000001));
    CHECK(close_to(health.read_tb, 0.004946, 0.000000001));
    CHECK(close_to(health.fve, 3000.0 / (80.0 * 7800.0), 0.000000001));
    CHECK(health.write_retries == 11U);
    CHECK(health.read_retries == 12U);
    CHECK(health.unrecovered_writes == 13U);
    CHECK(health.unrecovered_reads == 14U);
    CHECK(health.suspended_writes == 15U);
    CHECK(health.fatal_suspended_writes == 16U);
    CHECK(health.lp3_passes == 17U);
    CHECK(health.midpoint_passes == 18U);
    CHECK(health.max_tape_temp == 42U);

    uint8_t read_map[128];
    memset(read_map, 1, sizeof(read_map));
    read_map[0x2A0U / LTO_CM_BLOCK_SIZE] = 0;
    parser.blocks_read = read_map;
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    free(data);
}

static void test_cleaning_32byte_status(void) {
    size_t size = 0;
    uint8_t* data = load_fixture("tests/fixtures/cleaning_32byte.bin", &size);
    CHECK(data != NULL);
    if(!data) return;

    const LtoCmParser parser = {
        .data = data,
        .size = size,
        .blocks_read = NULL,
        .block_count = size / LTO_CM_BLOCK_SIZE,
    };
    LtoMediaInfo info = {0};
    LtoCleaning cleaning;
    CHECK(lto_cm_identify_media(&parser, &info));
    CHECK(info.media_kind == LtoMediaCleaning);
    CHECK(info.cartridge_type == 0x8001U);
    CHECK(lto_cm_parse_cleaning(&parser, &cleaning));
    CHECK(strcmp(cleaning.manufacture_date, "2024-02-03") == 0);
    CHECK(cleaning.cleans_performed == 10U);
    CHECK(cleaning.tape_length_quarter_m == 1200U);
    CHECK(cleaning.last_location_quarter_m == 220U);
    CHECK(cleaning.estimated_remaining == 42U);
    CHECK(!cleaning.expired);
    free(data);
}

static void test_cleaning_unused(void) {
    size_t size = 0;
    uint8_t* data = load_fixture("tests/fixtures/cleaning_unused.bin", &size);
    CHECK(data != NULL);
    if(!data) return;

    LtoCmParser parser = {
        .data = data,
        .size = size,
        .blocks_read = NULL,
        .block_count = size / LTO_CM_BLOCK_SIZE,
    };
    LtoMediaInfo info = {0};
    LtoCleaning cleaning;
    CHECK(lto_cm_identify_media(&parser, &info));
    CHECK(info.media_kind == LtoMediaCleaning);
    CHECK(info.cartridge_type == 0x8001U);
    CHECK(lto_cm_is_unused_media(&parser));
    CHECK(!lto_cm_has_factory_layout(&parser));
    CHECK(lto_cm_parse_cleaning(&parser, &cleaning));
    CHECK(!cleaning.status_available);
    CHECK(cleaning.cleans_performed == 0U);
    CHECK(cleaning.tape_length_quarter_m == 1276U);
    CHECK(cleaning.last_location_quarter_m == 0U);
    CHECK(cleaning.estimated_remaining == 56U);
    CHECK(!cleaning.expired);
    CHECK(strcmp(cleaning.manufacture_date, "2024-03-04") == 0);

    /* Reproduce the targeted health read: bootstrap blocks plus the page table. */
    uint8_t read_map[128];
    memset(read_map, 0, sizeof(read_map));
    for(size_t i = 0; i < 4U; i++) read_map[i] = 1;
    for(size_t i = 6U; i < 14U; i++) read_map[i] = 1;
    parser.blocks_read = read_map;
    CHECK(lto_cm_parse_cleaning(&parser, &cleaning));
    read_map[0xC0U / LTO_CM_BLOCK_SIZE] = 0;
    CHECK(!lto_cm_is_unused_media(&parser));
    CHECK(!lto_cm_parse_cleaning(&parser, &cleaning));
    read_map[0xC0U / LTO_CM_BLOCK_SIZE] = 1;
    parser.blocks_read = NULL;

    /* A drive-written page means the cartridge is no longer factory fresh, so a
     * missing status page must stay an error. */
    data[0xC0] = 0x01;
    data[0xC1] = 0x08;
    CHECK(!lto_cm_is_unused_media(&parser));
    CHECK(!lto_cm_parse_cleaning(&parser, &cleaning));
    data[0xC0] = 0x0F;
    data[0xC1] = 0xFE;

    /* The same factory-fresh layout without a status page is valid data media. */
    data[0x56] = 0x00;
    data[0x57] = 0x10;
    LtoMediaInfo data_info = {0};
    LtoHealth health;
    CHECK(lto_cm_identify_media(&parser, &data_info));
    CHECK(data_info.media_kind == LtoMediaData);
    CHECK(data_info.generation == 5U);
    CHECK(lto_cm_is_unused_media(&parser));
    CHECK(lto_cm_parse_health(&parser, &data_info, &health));
    CHECK(health.uninitialized);
    CHECK(health.load_count == 0U);
    CHECK(strcmp(health.manufacture_date, "2024-03-04") == 0);

    /* Factory-fresh media may also carry vendor extension pages; the report must
     * not depend on the stricter factory-layout match. */
    data[0x100] = 0x31;
    data[0x101] = 0x05;
    data[0x102] = 0x00;
    data[0x103] = 0x40;
    data[0x140] = 0x01;
    data[0x141] = 0x80;
    data[0x142] = 0x00;
    data[0x143] = 0x40;
    data[0xC0] = 0x01;
    data[0xC1] = 0x05;
    data[0xC2] = 0x01;
    data[0xC3] = 0x00;
    data[0xC4] = 0x01;
    data[0xC5] = 0x80;
    data[0xC6] = 0x01;
    data[0xC7] = 0x40;
    for(size_t off = 0xC8U; off < 0xF8U; off += 4U) {
        data[off] = 0x0F;
        data[off + 1U] = 0xFE;
        data[off + 2U] = 0x01;
        data[off + 3U] = 0x00;
    }
    data[0xF8] = 0x0F;
    data[0xF9] = 0xFF;
    data[0xFA] = 0x01;
    data[0xFB] = 0x00;
    CHECK(!lto_cm_has_factory_layout(&parser));
    CHECK(lto_cm_is_unused_media(&parser));
    CHECK(lto_cm_parse_health(&parser, &data_info, &health));
    CHECK(health.uninitialized);
    data[0x10F] = 0x01;
    CHECK(!lto_cm_parse_health(&parser, &data_info, &health));
    data[0x10F] = 0x00;

    data[0x56] = 0x80;
    data[0x57] = 0x01;
    free(data);
}

static void test_listed_status_page_must_be_readable(void) {
    size_t size = 0;
    uint8_t* data = load_fixture("tests/fixtures/cleaning_unused.bin", &size);
    CHECK(data != NULL);
    if(!data) return;

    /* List a cartridge status page but declare a page shorter than the
     * application needs. A listed-but-unusable page is corruption, not a
     * factory-fresh cartridge, and must not be reported as unused. */
    data[0xC0] = 0x01;
    data[0xC1] = 0x05;
    data[0xC2] = 0x01;
    data[0xC3] = 0x40;
    data[0x140] = 0x01;
    data[0x141] = 0x05;
    data[0x142] = 0x00;
    data[0x143] = 0x14;

    LtoCmParser parser = {
        .data = data,
        .size = size,
        .blocks_read = NULL,
        .block_count = size / LTO_CM_BLOCK_SIZE,
    };
    LtoCleaning cleaning;
    /* The directory itself looks factory-fresh, but the parsing step must not
     * accept the unusable status page as a never-loaded cartridge. */
    CHECK(lto_cm_is_unused_media(&parser));
    CHECK(!lto_cm_parse_cleaning(&parser, &cleaning));

    /* A short page is still short for data cartridges. */
    data[0x56] = 0x00;
    data[0x57] = 0x10;
    LtoMediaInfo info = {0};
    LtoHealth health;
    CHECK(lto_cm_identify_media(&parser, &info));
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    free(data);
}

static void test_uninitialized(const char* path) {
    size_t size = 0;
    uint8_t* data = load_fixture(path, &size);
    CHECK(data != NULL);
    if(!data) return;
    uint8_t read_map[256];
    memset(read_map, 1, sizeof(read_map));
    LtoCmParser parser = {data, size, read_map, size / LTO_CM_BLOCK_SIZE};
    LtoMediaInfo info = {0};
    LtoHealth health;
    CHECK(lto_cm_identify_media(&parser, &info));
    CHECK(info.generation == 5U);
    CHECK(lto_cm_has_factory_layout(&parser));
    CHECK(lto_cm_parse_health(&parser, &info, &health));
    CHECK(health.uninitialized);
    CHECK(health.load_count == 0U);
    CHECK(!health.enhanced_metrics);
    uint16_t status = 0;
    CHECK(lto_cm_find_page(&parser, 0x105U, &status));
    /* Reproduce the targeted health read: bootstrap, directory, status only. */
    memset(read_map, 0, sizeof(read_map));
    for(size_t i = 0; i < 4U; i++) read_map[i] = 1;
    for(size_t i = 8U; i < 16U; i++) read_map[i] = 1;
    read_map[status / 32U] = 1;
    read_map[status / 32U + 1U] = 1;
    CHECK(lto_cm_parse_health(&parser, &info, &health));
    data[status + 15U] = 1;
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    data[status + 15U] = 0;
    read_map[status / 32U] = 0;
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    read_map[status / 32U] = 1;
    read_map[0x140U / 32U] = 0;
    CHECK(!lto_cm_has_factory_layout(&parser));
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    read_map[0x140U / 32U] = 1;
    data[0x110] = 0x11;
    data[0x111] = 0x08;
    CHECK(!lto_cm_has_factory_layout(&parser));
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    data[0x111] = 0x01;
    CHECK(!lto_cm_has_factory_layout(&parser));
    CHECK(!lto_cm_parse_health(&parser, &info, &health));
    free(data);
}

static void test_unused_cleaning_dump(const char* path) {
    size_t size = 0;
    uint8_t* data = load_fixture(path, &size);
    CHECK(data != NULL);
    if(!data) return;
    const LtoCmParser parser = {
        .data = data,
        .size = size,
        .blocks_read = NULL,
        .block_count = size / LTO_CM_BLOCK_SIZE,
    };
    LtoMediaInfo info = {0};
    LtoCleaning cleaning;
    CHECK(lto_cm_identify_media(&parser, &info));
    CHECK(info.media_kind == LtoMediaCleaning);
    CHECK(lto_cm_is_unused_media(&parser));
    CHECK(lto_cm_parse_cleaning(&parser, &cleaning));
    CHECK(!cleaning.status_available);
    CHECK(cleaning.cleans_performed == 0U);
    CHECK(cleaning.last_location_quarter_m == 0U);
    CHECK(cleaning.tape_length_quarter_m > 0U);
    CHECK(!cleaning.expired);
    free(data);
}

int main(int argc, char** argv) {
    test_uninitialized("tests/fixtures/lto5_uninitialized.bin");
    if(argc > 1) test_uninitialized(argv[1]);
    if(argc > 2) test_unused_cleaning_dump(argv[2]);
    test_lto5_health();
    test_cleaning_32byte_status();
    test_cleaning_unused();
    test_listed_status_page_must_be_readable();
    if(failures != 0) {
        fprintf(stderr, "%d parser regression test(s) failed\n", failures);
        return 1;
    }
    puts("All parser regression tests passed");
    return 0;
}
