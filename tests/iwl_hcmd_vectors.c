#include "../src/net/iwl_hcmd.h"
#include <stdio.h>
#include <string.h>

static int fail(const char* message) {
    fprintf(stderr, "%s\n", message);
    return 1;
}

int main(void) {
    uint8_t tfd[IWL_HCMD_TFD_BYTES];
    uint8_t command[IWL_HCMD_BUFFER_BYTES];
    uint8_t payload[] = {0x10, 0x20, 0x30, 0x40, 0x50};
    size_t length = 0;
    uint16_t sequence = 0;
    memset(tfd, 0xAA, sizeof(tfd));
    memset(command, 0xAA, sizeof(command));

    if (!IwlHcmdBuild(tfd, command, 0x12345000ULL, 9, 31,
                      0x42, 0x03, 0x07, payload, sizeof(payload),
                      &length, &sequence))
        return fail("valid AX200 host command was rejected");
    if (length != IWL_HCMD_HEADER_BYTES + sizeof(payload) || sequence != 0x091FU)
        return fail("AX200 wide command length/sequence was encoded incorrectly");
    if (command[0] != 0x42 || command[1] != 0x03 ||
        command[2] != 0x1F || command[3] != 0x09 ||
        command[4] != sizeof(payload) || command[5] != 0 ||
        command[6] != 0 || command[7] != 0x07 ||
        memcmp(command + IWL_HCMD_HEADER_BYTES, payload, sizeof(payload)) != 0)
        return fail("AX200 wide command header or payload bytes were incorrect");
    if (tfd[0] != 1 || tfd[1] != 0 ||
        tfd[2] != length || tfd[3] != 0 ||
        tfd[4] != 0x00 || tfd[5] != 0x50 || tfd[6] != 0x34 ||
        tfd[7] != 0x12 || tfd[8] != 0 || tfd[9] != 0 || tfd[10] != 0 ||
        tfd[11] != 0)
        return fail("AX200 Gen2 TFD entry was encoded incorrectly");
    for (size_t i = 14; i < sizeof(tfd); ++i)
        if (tfd[i] != 0) return fail("AX200 TFD reserved bytes were not zero");

    uint8_t large_payload[IWL_HCMD_MAX_PAYLOAD];
    for (size_t i = 0; i < sizeof(large_payload); ++i)
        large_payload[i] = (uint8_t)(i ^ 0xA5U);
    if (!IwlHcmdBuild(tfd, command, 0x12345000ULL, 0, 0,
                      0x0D, 0x01, 12, large_payload,
                      sizeof(large_payload), &length, &sequence) ||
        length != IWL_HCMD_BUFFER_BYTES ||
        memcmp(command + IWL_HCMD_HEADER_BYTES, large_payload,
               sizeof(large_payload)) != 0)
        return fail("large bounded AX200 UMAC scan command was not encoded");

    if (IwlHcmdBuild(tfd, command, 0x12345000ULL, 0, 0, 1, 0, 0,
                     payload, IWL_HCMD_MAX_PAYLOAD + 1U, &length, &sequence))
        return fail("oversized AX200 command payload was accepted");
    if (length != 0 || sequence != 0)
        return fail("failed AX200 host command did not clear output values");
    if (IwlHcmdBuild(tfd, command, 0xFFFFFF01ULL, 0, 0, 1, 0, 0,
                     payload, 0, &length, &sequence))
        return fail("AX200 command buffer crossing the 4-GiB DMA limit was accepted");
    if (IwlHcmdBuild(tfd, command, 0x1000ULL, 32, 0, 1, 0, 0,
                     payload, 0, &length, &sequence))
        return fail("out-of-range AX200 command queue ID was accepted");
    if (IwlHcmdBuild(tfd, command, 0x1000ULL, 0, 32, 1, 0, 0,
                     payload, 0, &length, &sequence))
        return fail("out-of-range AX200 command ring index was accepted");

    puts("AX200 wide host-command and Gen2 TFD vectors passed");
    return 0;
}
