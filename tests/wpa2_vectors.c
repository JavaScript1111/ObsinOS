#include "wpa2.h"
#include <stdio.h>
#include <string.h>
#include "mbedtls/nist_kw.h"

/* The host-side test never uses RNG; satisfy this kernel-configured hook only. */
int mbedtls_hardware_poll(void* data, unsigned char* output,
                           size_t len, size_t* olen) {
    (void)data;
    (void)output;
    (void)len;
    if (olen) *olen = 0;
    return -1;
}

static int expect_hex(const uint8_t* actual, size_t length, const char* expected) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < length; i++) {
        if (digits[actual[i] >> 4] != expected[i * 2] ||
            digits[actual[i] & 0x0f] != expected[i * 2 + 1]) return 0;
    }
    return expected[length * 2] == '\0';
}

static void put_be16(uint8_t* dst, uint16_t value) {
    dst[0] = (uint8_t)(value >> 8);
    dst[1] = (uint8_t)value;
}

static void init_eapol_key(uint8_t* frame, size_t length, uint16_t info,
                           const uint8_t replay[8], const uint8_t nonce[32],
                           uint16_t key_data_len) {
    memset(frame, 0, length);
    frame[0] = 2;
    frame[1] = 3;
    put_be16(frame + 2, (uint16_t)(length - 4));
    frame[4] = 2;
    put_be16(frame + 5, info);
    put_be16(frame + 7, 16);
    memcpy(frame + 9, replay, 8);
    if (nonce) memcpy(frame + 17, nonce, 32);
    put_be16(frame + 97, key_data_len);
}

int main(void) {
    static const uint8_t passphrase[] = "password";
    static const uint8_t ssid[] = "IEEE";
    static const char expected_pmk[] =
        "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e";
    uint8_t pmk[32];
    if (!Wpa2DerivePsk(passphrase, sizeof(passphrase) - 1, ssid,
                       sizeof(ssid) - 1, pmk) ||
        !expect_hex(pmk, sizeof(pmk), expected_pmk)) {
        fprintf(stderr, "WPA2 PMK vector failed\n");
        return 1;
    }
    if (Wpa2DerivePsk((const uint8_t*)"short", 5, ssid,
                      sizeof(ssid) - 1, pmk)) {
        fprintf(stderr, "WPA2 accepted a too-short passphrase\n");
        return 1;
    }
    uint8_t rng_probe[32];
    memset(rng_probe, 0xa5, sizeof(rng_probe));
    if (Wpa2GenerateSnonce(rng_probe) || !expect_hex(rng_probe, sizeof(rng_probe),
        "0000000000000000000000000000000000000000000000000000000000000000")) {
        fprintf(stderr, "WPA2 SNonce RNG did not fail closed\n");
        return 1;
    }

    uint8_t aa[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    uint8_t spa[6] = {0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb};
    uint8_t anonce[32], snonce[32], ptk[64];
    for (size_t i = 0; i < 32; i++) {
        anonce[i] = (uint8_t)i;
        snonce[i] = (uint8_t)(i + 32);
    }
    static const char expected_ptk[] =
        "85c98eca56145629359ac8830bb66a59c5562d473fddcb4eee9ce4de54e1cb1a"
        "12cdd4448325c84079abcd76b1b89f8f39075727a0673585944517f86841394d";
    if (!Wpa2DerivePtk(pmk, aa, spa, anonce, snonce, ptk) ||
        !expect_hex(ptk, sizeof(ptk), expected_ptk)) {
        fprintf(stderr, "WPA2 PTK vector failed\n");
        return 1;
    }

    uint8_t kck[16], frame[100], mic[16];
    for (size_t i = 0; i < sizeof(kck); i++) kck[i] = (uint8_t)i;
    for (size_t i = 0; i < sizeof(frame); i++) frame[i] = (uint8_t)i;
    static const char expected_mic[] = "2229a57323134601d2e4bce94a1faed6";
    if (!Wpa2CalculateMic(kck, frame, sizeof(frame), 40, mic) ||
        !expect_hex(mic, sizeof(mic), expected_mic)) {
        fprintf(stderr, "WPA2 EAPOL MIC vector failed\n");
        return 1;
    }
    memcpy(frame + 40, mic, sizeof(mic));
    if (!Wpa2VerifyMic(kck, frame, sizeof(frame), 40)) {
        fprintf(stderr, "WPA2 valid EAPOL MIC was rejected\n");
        return 1;
    }
    frame[7] ^= 1;
    if (Wpa2VerifyMic(kck, frame, sizeof(frame), 40)) {
        fprintf(stderr, "WPA2 accepted a tampered EAPOL MIC frame\n");
        return 1;
    }

    uint8_t mac_header[24] = {
        0x08, 0x00, 0x00, 0x00,
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15,
        0x20, 0x21, 0x22, 0x23, 0x24, 0x25,
        0x30, 0x31, 0x32, 0x33, 0x34, 0x35,
        0x00, 0x00
    };
    static const uint8_t payload[] = "encrypted IPv4 frame payload";
    uint8_t ccmp_frame[128], recovered[64], temporal_key[16];
    for (size_t i = 0; i < sizeof(temporal_key); i++) temporal_key[i] = (uint8_t)(0xa0 + i);
    size_t ccmp_frame_len = 0, recovered_len = 0;
    uint8_t recovered_key_id = 0;
    uint64_t recovered_pn = 0;
    if (!Wpa2CcmpEncrypt(temporal_key, mac_header, sizeof(mac_header), payload,
                         sizeof(payload) - 1, 2, 0x123456789abcULL,
                         ccmp_frame, sizeof(ccmp_frame), &ccmp_frame_len) ||
        !Wpa2CcmpDecrypt(temporal_key, ccmp_frame, ccmp_frame_len, recovered,
                         sizeof(recovered), &recovered_len, &recovered_key_id,
                         &recovered_pn) ||
        recovered_len != sizeof(payload) - 1 || recovered_key_id != 2 ||
        recovered_pn != 0x123456789abcULL ||
        memcmp(recovered, payload, recovered_len) != 0) {
        fprintf(stderr, "WPA2 CCMP encrypt/decrypt round-trip failed\n");
        return 1;
    }
    ccmp_frame[ccmp_frame_len - 1] ^= 0x80;
    memset(recovered, 0xa5, sizeof(recovered));
    if (Wpa2CcmpDecrypt(temporal_key, ccmp_frame, ccmp_frame_len, recovered,
                        sizeof(recovered), &recovered_len, &recovered_key_id,
                        &recovered_pn) || recovered_len != 0 || recovered[0] != 0) {
        fprintf(stderr, "WPA2 CCMP accepted a modified authentication tag\n");
        return 1;
    }

    WPA2_REPLAY_STATE replay = {0};
    if (!Wpa2ReplayAccept(&replay, 10) || Wpa2ReplayAccept(&replay, 10) ||
        !Wpa2ReplayAccept(&replay, 9) || Wpa2ReplayAccept(&replay, 9) ||
        !Wpa2ReplayAccept(&replay, 11) || !Wpa2ReplayAccept(&replay, 100) ||
        Wpa2ReplayAccept(&replay, 11)) {
        fprintf(stderr, "WPA2 replay-window checks failed\n");
        return 1;
    }

    /* Exercise the WPA2-Personal EAPOL M1 -> M2 -> M3 -> M4 path with a
     * synthetic AP, including MIC validation and AES key unwrap of its GTK. */
    const uint8_t station_mac[6] = {0x02, 0x10, 0x20, 0x30, 0x40, 0x50};
    const uint8_t ap_mac[6] = {0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};
    const uint8_t rsn_ie[] = {0x30, 0x02, 0x01, 0x00};
    WPA2_SUPPLICANT no_rng_supplicant;
    if (Wpa2SupplicantInitRandom(&no_rng_supplicant, passphrase,
            sizeof(passphrase) - 1, ssid, sizeof(ssid) - 1,
            station_mac, ap_mac, rsn_ie, sizeof(rsn_ie)) ||
        no_rng_supplicant.state != WPA2_SUPPLICANT_IDLE) {
        fprintf(stderr, "WPA2 supplicant did not fail closed without system RNG\n");
        return 1;
    }
    uint8_t fixed_snonce[32], synthetic_anonce[32];
    for (size_t i = 0; i < 32; i++) {
        fixed_snonce[i] = (uint8_t)(0x80 + i);
        synthetic_anonce[i] = (uint8_t)(0x20 + i);
    }
    WPA2_SUPPLICANT supplicant;
    if (!Wpa2SupplicantInit(&supplicant, passphrase, sizeof(passphrase) - 1,
                            ssid, sizeof(ssid) - 1, station_mac, ap_mac,
                            rsn_ie, sizeof(rsn_ie), fixed_snonce)) {
        fprintf(stderr, "WPA2 supplicant init failed\n");
        return 1;
    }
    uint8_t replay_counter[8] = {0, 0, 0, 0, 0, 0, 0, 1};
    uint8_t m1[99], response[1024];
    size_t response_len = 0;
    init_eapol_key(m1, sizeof(m1), 0x008a, replay_counter,
                   synthetic_anonce, 0);
    if (!Wpa2SupplicantProcessEapol(&supplicant, m1, sizeof(m1), response,
                                    sizeof(response), &response_len) ||
        response_len != 99 + sizeof(rsn_ie) ||
        supplicant.state != WPA2_SUPPLICANT_WAIT_M3 ||
        !Wpa2VerifyMic(supplicant.ptk, response, response_len, 81) ||
        memcmp(response + 99, rsn_ie, sizeof(rsn_ie)) != 0) {
        fprintf(stderr, "WPA2 M1/M2 supplicant exchange failed\n");
        return 1;
    }

    uint8_t gtk_kde[24];
    gtk_kde[0] = 0xdd;
    gtk_kde[1] = 22;
    gtk_kde[2] = 0x00; gtk_kde[3] = 0x0f; gtk_kde[4] = 0xac; gtk_kde[5] = 0x01;
    gtk_kde[6] = 2; /* GTK key id 2 */
    gtk_kde[7] = 0;
    for (size_t i = 0; i < 16; i++) gtk_kde[8 + i] = (uint8_t)(0x60 + i);
    uint8_t m3[99 + 32];
    const uint16_t m3_info = 0x13ca;
    uint8_t replay_counter_m3[8] = {0, 0, 0, 0, 0, 0, 0, 2};
    init_eapol_key(m3, sizeof(m3), m3_info, replay_counter_m3,
                   synthetic_anonce, 32);
    mbedtls_nist_kw_context kw;
    mbedtls_nist_kw_init(&kw);
    size_t wrapped_len = 0;
    int kw_result = mbedtls_nist_kw_setkey(&kw, MBEDTLS_CIPHER_ID_AES,
                                           supplicant.ptk + 16, 128, 1);
    if (kw_result == 0)
        kw_result = mbedtls_nist_kw_wrap(&kw, MBEDTLS_KW_MODE_KW, gtk_kde,
            sizeof(gtk_kde), m3 + 99, &wrapped_len, sizeof(m3) - 99);
    mbedtls_nist_kw_free(&kw);
    if (kw_result != 0 || wrapped_len != 32 ||
        !Wpa2CalculateMic(supplicant.ptk, m3, sizeof(m3), 81, m3 + 81) ||
        !Wpa2SupplicantProcessEapol(&supplicant, m3, sizeof(m3), response,
                                    sizeof(response), &response_len) ||
        response_len != 99 || supplicant.state != WPA2_SUPPLICANT_COMPLETE ||
        memcmp(response + 9, replay_counter_m3, 8) != 0 ||
        !Wpa2VerifyMic(supplicant.ptk, response, response_len, 81)) {
        fprintf(stderr, "WPA2 M3/M4 supplicant exchange failed\n");
        return 1;
    }
    uint8_t installed_tk[16], installed_gtk[16], installed_gtk_id = 0;
    if (!Wpa2SupplicantGetKeys(&supplicant, installed_tk, installed_gtk,
                               &installed_gtk_id) || installed_gtk_id != 2 ||
        memcmp(installed_tk, supplicant.ptk + 32, 16) != 0 ||
        memcmp(installed_gtk, gtk_kde + 8, 16) != 0) {
        fprintf(stderr, "WPA2 supplicant key export failed\n");
        return 1;
    }
    Wpa2SupplicantClear(&supplicant);
    if (supplicant.state != WPA2_SUPPLICANT_IDLE || supplicant.ptk[0] != 0 ||
        supplicant.gtk[0] != 0) {
        fprintf(stderr, "WPA2 supplicant key clearing failed\n");
        return 1;
    }
    WPA2_SUPPLICANT failed_supplicant;
    if (!Wpa2SupplicantInit(&failed_supplicant, passphrase, sizeof(passphrase) - 1,
                            ssid, sizeof(ssid) - 1, station_mac, ap_mac,
                            rsn_ie, sizeof(rsn_ie), fixed_snonce) ||
        !Wpa2SupplicantProcessEapol(&failed_supplicant, m1, sizeof(m1), response,
                                    sizeof(response), &response_len)) {
        fprintf(stderr, "WPA2 negative-test setup failed\n");
        return 1;
    }
    uint8_t bad_m3[sizeof(m3)];
    memcpy(bad_m3, m3, sizeof(m3));
    bad_m3[81] ^= 1;
    if (Wpa2SupplicantProcessEapol(&failed_supplicant, bad_m3, sizeof(bad_m3),
                                   response, sizeof(response), &response_len) ||
        failed_supplicant.state != WPA2_SUPPLICANT_FAILED ||
        failed_supplicant.ptk[0] != 0 || failed_supplicant.gtk[0] != 0) {
        fprintf(stderr, "WPA2 supplicant did not reject bad MIC and clear keys\n");
        return 1;
    }
    WPA2_SUPPLICANT replay_supplicant;
    if (!Wpa2SupplicantInit(&replay_supplicant, passphrase, sizeof(passphrase) - 1,
                            ssid, sizeof(ssid) - 1, station_mac, ap_mac,
                            rsn_ie, sizeof(rsn_ie), fixed_snonce) ||
        !Wpa2SupplicantProcessEapol(&replay_supplicant, m1, sizeof(m1), response,
                                    sizeof(response), &response_len)) {
        fprintf(stderr, "WPA2 replay-test setup failed\n");
        return 1;
    }
    uint8_t stale_m3[sizeof(m3)];
    memcpy(stale_m3, m3, sizeof(m3));
    memcpy(stale_m3 + 9, replay_counter, sizeof(replay_counter));
    if (!Wpa2CalculateMic(replay_supplicant.ptk, stale_m3, sizeof(stale_m3),
                          81, stale_m3 + 81) ||
        Wpa2SupplicantProcessEapol(&replay_supplicant, stale_m3, sizeof(stale_m3),
                                   response, sizeof(response), &response_len) ||
        replay_supplicant.state != WPA2_SUPPLICANT_FAILED ||
        replay_supplicant.ptk[0] != 0) {
        fprintf(stderr, "WPA2 supplicant accepted a stale M3 replay counter\n");
        return 1;
    }

    puts("WPA2 PMK/PTK/EAPOL-MIC, CCMP, replay and M1-M4 tests passed");
    return 0;
}
