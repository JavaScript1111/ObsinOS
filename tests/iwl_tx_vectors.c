#include "../src/net/iwl_tx.h"
#include "../src/include/wifi_mgmt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t read_le16(const uint8_t* bytes) {
    return (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8);
}

static uint32_t read_le32(const uint8_t* bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint64_t read_le64(const uint8_t* bytes) {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= (uint64_t)bytes[i] << (8U * i);
    return value;
}

int main(void) {
    uint8_t queue_command[IWL_TXQ_CONFIG_ADD_BYTES];
    assert(IwlTxqBuildAddCommandV3(queue_command, sizeof(queue_command),
                                   1U << 3, 8, 256,
                                   IWL_TXQ_FLAG_TFD_SHORT_FORMAT,
                                   0x12345000ULL, 0x23456000ULL));
    assert(read_le32(queue_command) == IWL_TXQ_CONFIG_ADD_OPERATION);
    assert(read_le32(queue_command + 4) == (1U << 3));
    assert(queue_command[8] == 8);
    assert(queue_command[9] == 0 && queue_command[10] == 0 &&
           queue_command[11] == 0);
    assert(read_le32(queue_command + 12) == IWL_TXQ_FLAG_TFD_SHORT_FORMAT);
    assert(read_le32(queue_command + 16) == 5); /* log2(256) - 3 */
    assert(read_le64(queue_command + 20) == 0x12345000ULL);
    assert(read_le64(queue_command + 28) == 0x23456000ULL);
    assert(!IwlTxqBuildAddCommandV3(queue_command, sizeof(queue_command),
                                    1U, 0, 24, 0, 0x1000, 0x2000));
    assert(!IwlTxqBuildAddCommandV3(queue_command, sizeof(queue_command),
                                    1U, 0, 256,
                                    IWL_TXQ_FLAG_ENABLE_QUEUE,
                                    0x1000, 0x2000));

    const uint8_t station[6] = {0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE};
    const uint8_t bssid[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
    uint8_t frame[WIFI_MGMT_FRAME_MAX];
    size_t frame_length = 0;
    assert(WifiBuildOpenSystemAuthRequest(station, bssid, 9, frame,
                                           sizeof(frame), &frame_length));

    uint8_t command[IWL_TX_CMD_V9_MAX_BYTES];
    size_t command_length = 0;
    uint32_t flags = IWL_TX_FLAG_HIGH_PRIORITY | IWL_TX_FLAG_CMD_RATE;
    uint32_t rate_n_flags = 0x12345678U;
    assert(IwlTxBuildManagementCmdV9(command, sizeof(command), flags,
                                     rate_n_flags, frame, frame_length,
                                     &command_length));
    assert(command_length == IWL_TX_CMD_V9_HEADER_BYTES + frame_length);
    assert(read_le16(command) == frame_length);
    assert(read_le16(command + 2) == 0);
    assert(read_le32(command + 4) == flags);
    for (size_t i = 8; i < 16; ++i) assert(command[i] == 0);
    assert(read_le32(command + 16) == rate_n_flags);
    assert(memcmp(command + IWL_TX_CMD_V9_HEADER_BYTES, frame,
                  frame_length) == 0);

    assert(!IwlTxBuildManagementCmdV9(command, command_length - 1U, flags,
                                      rate_n_flags, frame, frame_length,
                                      &command_length));
    assert(command_length == 0);
    assert(!IwlTxBuildManagementCmdV9(command, sizeof(command),
                                      0x80000000U, rate_n_flags, frame,
                                      frame_length, &command_length));
    assert(command_length == 0);
    frame[0] = 0x08; /* data frame, outside this management-only builder */
    assert(!IwlTxBuildManagementCmdV9(command, sizeof(command), flags,
                                      rate_n_flags, frame, frame_length,
                                      &command_length));
    assert(command_length == 0);

    puts("AX200 TX_CMD v9 management payload vectors passed");
    return 0;
}
