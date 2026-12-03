#include "../include/wpa2.h"
#include "../include/rtl.h"
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"
#include "mbedtls/ccm.h"
#include "mbedtls/nist_kw.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"

#define CCMP_HEADER_LEN 8U
#define CCMP_MIC_LEN 8U
#define CCMP_MAX_AAD_LEN 32U
#define CCMP_MAX_HEADER_LEN 36U
#define CCMP_MAX_PAYLOAD_LEN 65535U

#define WPA2_PMK_LEN 32
#define WPA2_PTK_LEN 64
#define WPA2_EAPOL_MIC_LEN 16

static bool wpa2_hmac_sha1(const uint8_t* key, size_t key_len,
                           const uint8_t* data, size_t data_len,
                           uint8_t output[20]) {
    const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    if (!md) return false;
    return mbedtls_md_hmac(md, key, key_len, data, data_len, output) == 0;
}

bool Wpa2DerivePsk(const uint8_t* passphrase, size_t passphrase_len,
                   const uint8_t* ssid, size_t ssid_len, uint8_t pmk[32]) {
    if (!passphrase || !ssid || !pmk || passphrase_len < 8 || passphrase_len > 63 ||
        ssid_len == 0 || ssid_len > 32) return false;
    for (size_t i = 0; i < passphrase_len; i++) {
        if (passphrase[i] < 0x20 || passphrase[i] > 0x7E) return false;
    }

    const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    if (!md) return false;
    mbedtls_md_context_t context;
    mbedtls_md_init(&context);
    int result = mbedtls_md_setup(&context, md, 1);
    if (result == 0) {
        result = mbedtls_pkcs5_pbkdf2_hmac(&context, passphrase,
            (uint32_t)passphrase_len, ssid, (uint32_t)ssid_len, 4096,
            WPA2_PMK_LEN, pmk);
    }
    mbedtls_md_free(&context);
    return result == 0;
}

static void copy_sorted_pair(uint8_t* output, const uint8_t* first,
                             const uint8_t* second, size_t length) {
    int order = memcmp(first, second, length);
    const uint8_t* low = order <= 0 ? first : second;
    const uint8_t* high = order <= 0 ? second : first;
    memcpy(output, low, length);
    memcpy(output + length, high, length);
}

bool Wpa2DerivePtk(const uint8_t pmk[32], const uint8_t authenticator[6],
                   const uint8_t supplicant[6], const uint8_t anonce[32],
                   const uint8_t snonce[32], uint8_t ptk[64]) {
    static const uint8_t label[] = "Pairwise key expansion";
    if (!pmk || !authenticator || !supplicant || !anonce || !snonce || !ptk) return false;

    /* IEEE 802.11i PRF-512: HMAC-SHA1(PMK, label || 0 || ordered context || i). */
    uint8_t context[76];
    copy_sorted_pair(context, authenticator, supplicant, 6);
    copy_sorted_pair(context + 12, anonce, snonce, 32);
    uint8_t seed[sizeof(label) + sizeof(context) + 1];
    memcpy(seed, label, sizeof(label)); /* Includes the label separator NUL. */
    memcpy(seed + sizeof(label), context, sizeof(context));

    uint8_t digest[20];
    size_t written = 0;
    for (uint8_t counter = 0; written < WPA2_PTK_LEN; counter++) {
        seed[sizeof(seed) - 1] = counter;
        if (!wpa2_hmac_sha1(pmk, WPA2_PMK_LEN, seed, sizeof(seed), digest)) {
            memset(context, 0, sizeof(context));
            memset(seed, 0, sizeof(seed));
            memset(digest, 0, sizeof(digest));
            memset(ptk, 0, WPA2_PTK_LEN);
            return false;
        }
        size_t take = WPA2_PTK_LEN - written;
        if (take > sizeof(digest)) take = sizeof(digest);
        memcpy(ptk + written, digest, take);
        written += take;
    }
    memset(context, 0, sizeof(context));
    memset(seed, 0, sizeof(seed));
    memset(digest, 0, sizeof(digest));
    return true;
}

bool Wpa2CalculateMic(const uint8_t kck[16], const uint8_t* eapol_frame,
                      size_t frame_len, size_t mic_offset, uint8_t mic[16]) {
    if (!kck || !eapol_frame || !mic || mic_offset > frame_len ||
        frame_len - mic_offset < WPA2_EAPOL_MIC_LEN) return false;
    const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    if (!md) return false;
    mbedtls_md_context_t context;
    uint8_t zero_mic[WPA2_EAPOL_MIC_LEN] = {0};
    uint8_t digest[20];
    mbedtls_md_init(&context);
    int result = mbedtls_md_setup(&context, md, 1);
    if (result == 0) result = mbedtls_md_hmac_starts(&context, kck, 16);
    if (result == 0 && mic_offset != 0)
        result = mbedtls_md_hmac_update(&context, eapol_frame, mic_offset);
    if (result == 0)
        result = mbedtls_md_hmac_update(&context, zero_mic, sizeof(zero_mic));
    size_t suffix_offset = mic_offset + WPA2_EAPOL_MIC_LEN;
    if (result == 0 && suffix_offset < frame_len)
        result = mbedtls_md_hmac_update(&context, eapol_frame + suffix_offset,
                                        frame_len - suffix_offset);
    if (result == 0) result = mbedtls_md_hmac_finish(&context, digest);
    if (result == 0) memcpy(mic, digest, WPA2_EAPOL_MIC_LEN);
    else memset(mic, 0, WPA2_EAPOL_MIC_LEN);
    memset(digest, 0, sizeof(digest));
    mbedtls_md_free(&context);
    return result == 0;
}

bool Wpa2VerifyMic(const uint8_t kck[16], const uint8_t* eapol_frame,
                   size_t frame_len, size_t mic_offset) {
    if (!eapol_frame || mic_offset > frame_len ||
        frame_len - mic_offset < WPA2_EAPOL_MIC_LEN) return false;
    uint8_t expected[WPA2_EAPOL_MIC_LEN];
    if (!Wpa2CalculateMic(kck, eapol_frame, frame_len, mic_offset, expected)) return false;
    uint8_t difference = 0;
    for (size_t i = 0; i < sizeof(expected); i++)
        difference |= expected[i] ^ eapol_frame[mic_offset + i];
    memset(expected, 0, sizeof(expected));
    return difference == 0;
}

/* Parse only the 802.11 data header forms needed by the first WPA2 client.
 * HT-control headers are accepted, but HT control itself is not authenticated
 * by CCMP per the 802.11 AAD definition. */
static bool ccmp_header_layout(const uint8_t* header, size_t length,
                               size_t* qos_offset, bool* has_addr4) {
    if (!header || !qos_offset || !has_addr4 || length < 24 ||
        length > CCMP_MAX_HEADER_LEN) return false;
    uint16_t fc = (uint16_t)header[0] | ((uint16_t)header[1] << 8);
    if (((fc >> 2) & 3U) != 2U) return false; /* Data frames only. */
    *has_addr4 = (fc & 0x0300U) == 0x0300U;
    bool qos = ((fc >> 4) & 0x8U) != 0;
    size_t expected = 24U + (*has_addr4 ? 6U : 0U) + (qos ? 2U : 0U);
    if (qos && (fc & 0x8000U)) expected += 4U; /* HT control follows QoS. */
    if (length != expected) return false;
    *qos_offset = qos ? 24U + (*has_addr4 ? 6U : 0U) : 0;
    return true;
}

static size_t ccmp_make_aad(const uint8_t* header, size_t header_len,
                            uint8_t aad[CCMP_MAX_AAD_LEN], uint8_t* priority) {
    size_t qos_offset = 0;
    bool has_addr4 = false;
    if (!ccmp_header_layout(header, header_len, &qos_offset, &has_addr4)) return 0;
    size_t length = 22U + (has_addr4 ? 6U : 0U) + (qos_offset ? 2U : 0U);
    if (length > CCMP_MAX_AAD_LEN) return 0;
    memset(aad, 0, CCMP_MAX_AAD_LEN);
    aad[0] = header[0] & 0x8fU;
    aad[1] = header[1] & 0xc7U;
    memcpy(aad + 2, header + 4, 18); /* A1, A2, A3 */
    aad[20] = header[22] & 0x0fU;   /* Fragment number only. */
    if (has_addr4) memcpy(aad + 22, header + 24, 6);
    *priority = 0;
    if (qos_offset) {
        uint8_t qos_tid = header[qos_offset] & 0x0fU;
        aad[22U + (has_addr4 ? 6U : 0U)] = qos_tid;
        *priority = qos_tid;
    }
    return length;
}

static void ccmp_make_nonce(uint8_t nonce[13], uint8_t priority,
                            const uint8_t transmitter[6], uint64_t pn) {
    nonce[0] = priority;
    memcpy(nonce + 1, transmitter, 6);
    for (unsigned i = 0; i < 6; i++)
        nonce[7 + i] = (uint8_t)(pn >> ((5U - i) * 8U));
}

static void ccmp_write_header(uint8_t out[CCMP_HEADER_LEN], uint64_t pn,
                              uint8_t key_id) {
    out[0] = (uint8_t)pn;
    out[1] = (uint8_t)(pn >> 8);
    out[2] = 0;
    out[3] = (uint8_t)(0x20U | ((key_id & 3U) << 6)); /* ExtIV. */
    out[4] = (uint8_t)(pn >> 16);
    out[5] = (uint8_t)(pn >> 24);
    out[6] = (uint8_t)(pn >> 32);
    out[7] = (uint8_t)(pn >> 40);
}

static bool ccmp_read_header(const uint8_t in[CCMP_HEADER_LEN],
                             uint64_t* pn, uint8_t* key_id) {
    if ((in[2] != 0) || (in[3] & 0x20U) == 0 || (in[3] & 0x1fU) != 0)
        return false;
    *pn = (uint64_t)in[0] | ((uint64_t)in[1] << 8) |
          ((uint64_t)in[4] << 16) | ((uint64_t)in[5] << 24) |
          ((uint64_t)in[6] << 32) | ((uint64_t)in[7] << 40);
    *key_id = (uint8_t)(in[3] >> 6);
    return *pn != 0;
}

bool Wpa2CcmpEncrypt(const uint8_t temporal_key[16], const uint8_t* mac_header,
                     size_t mac_header_len, const uint8_t* plaintext,
                     size_t plaintext_len, uint8_t key_id, uint64_t packet_number,
                     uint8_t* output, size_t output_capacity, size_t* output_len) {
    if (output_len) *output_len = 0;
    if (!temporal_key || !mac_header || (!plaintext && plaintext_len != 0) ||
        !output || !output_len || key_id > 3 || packet_number == 0 ||
        packet_number >= (1ULL << 48) || plaintext_len > CCMP_MAX_PAYLOAD_LEN ||
        mac_header_len > SIZE_MAX - CCMP_HEADER_LEN - CCMP_MIC_LEN ||
        plaintext_len > SIZE_MAX - mac_header_len - CCMP_HEADER_LEN - CCMP_MIC_LEN)
        return false;
    size_t required = mac_header_len + CCMP_HEADER_LEN + plaintext_len + CCMP_MIC_LEN;
    if (required > output_capacity) return false;
    size_t qos_offset;
    bool has_addr4;
    if (!ccmp_header_layout(mac_header, mac_header_len, &qos_offset, &has_addr4))
        return false;
    UNUSED(qos_offset);
    UNUSED(has_addr4);
    memcpy(output, mac_header, mac_header_len);
    output[1] |= 0x40U; /* Protected Frame bit. */
    uint8_t aad[CCMP_MAX_AAD_LEN], priority = 0, nonce[13], tag[CCMP_MIC_LEN];
    size_t aad_len = ccmp_make_aad(output, mac_header_len, aad, &priority);
    if (aad_len == 0) return false;
    ccmp_make_nonce(nonce, priority, output + 10, packet_number);
    uint8_t* ccmp = output + mac_header_len;
    ccmp_write_header(ccmp, packet_number, key_id);
    mbedtls_ccm_context context;
    mbedtls_ccm_init(&context);
    int result = mbedtls_ccm_setkey(&context, MBEDTLS_CIPHER_ID_AES,
                                    temporal_key, 128);
    if (result == 0)
        result = mbedtls_ccm_encrypt_and_tag(&context, plaintext_len, nonce,
            sizeof(nonce), aad, aad_len, plaintext, ccmp + CCMP_HEADER_LEN,
            tag, sizeof(tag));
    mbedtls_ccm_free(&context);
    if (result != 0) {
        memset(output, 0, required);
        memset(aad, 0, sizeof(aad));
        memset(nonce, 0, sizeof(nonce));
        memset(tag, 0, sizeof(tag));
        return false;
    }
    memcpy(ccmp + CCMP_HEADER_LEN + plaintext_len, tag, sizeof(tag));
    *output_len = required;
    memset(aad, 0, sizeof(aad));
    memset(nonce, 0, sizeof(nonce));
    memset(tag, 0, sizeof(tag));
    return true;
}

bool Wpa2CcmpDecrypt(const uint8_t temporal_key[16], const uint8_t* frame,
                     size_t frame_len, uint8_t* plaintext,
                     size_t plaintext_capacity, size_t* plaintext_len,
                     uint8_t* key_id, uint64_t* packet_number) {
    if (plaintext_len) *plaintext_len = 0;
    if (key_id) *key_id = 0;
    if (packet_number) *packet_number = 0;
    if (!temporal_key || !frame || !plaintext || !plaintext_len ||
        !key_id || !packet_number || frame_len < 24 + CCMP_HEADER_LEN + CCMP_MIC_LEN)
        return false;
    uint16_t fc = (uint16_t)frame[0] | ((uint16_t)frame[1] << 8);
    bool is_qos = (((fc >> 4) & 0x8U) != 0);
    bool frame_has_addr4 = (fc & 0x0300U) == 0x0300U;
    size_t header_len = 24U + (frame_has_addr4 ? 6U : 0U) +
                        (is_qos ? 2U : 0U) +
                        ((is_qos && (fc & 0x8000U)) ? 4U : 0U);
    if (frame_len < header_len + CCMP_HEADER_LEN + CCMP_MIC_LEN ||
        header_len > CCMP_MAX_HEADER_LEN) return false;
    size_t qos_offset;
    bool has_addr4;
    if (!ccmp_header_layout(frame, header_len, &qos_offset, &has_addr4)) return false;
    UNUSED(qos_offset);
    UNUSED(has_addr4);
    if ((frame[1] & 0x40U) == 0) return false;
    size_t body_len = frame_len - header_len - CCMP_HEADER_LEN - CCMP_MIC_LEN;
    if (body_len > plaintext_capacity || body_len > CCMP_MAX_PAYLOAD_LEN) return false;
    uint64_t pn = 0;
    uint8_t kid = 0;
    const uint8_t* ccmp = frame + header_len;
    if (!ccmp_read_header(ccmp, &pn, &kid)) return false;
    uint8_t aad[CCMP_MAX_AAD_LEN], priority = 0, nonce[13];
    size_t aad_len = ccmp_make_aad(frame, header_len, aad, &priority);
    if (aad_len == 0) return false;
    ccmp_make_nonce(nonce, priority, frame + 10, pn);
    mbedtls_ccm_context context;
    mbedtls_ccm_init(&context);
    int result = mbedtls_ccm_setkey(&context, MBEDTLS_CIPHER_ID_AES,
                                    temporal_key, 128);
    if (result == 0)
        result = mbedtls_ccm_auth_decrypt(&context, body_len, nonce, sizeof(nonce),
            aad, aad_len, ccmp + CCMP_HEADER_LEN, plaintext,
            ccmp + CCMP_HEADER_LEN + body_len, CCMP_MIC_LEN);
    mbedtls_ccm_free(&context);
    memset(aad, 0, sizeof(aad));
    memset(nonce, 0, sizeof(nonce));
    if (result != 0) {
        memset(plaintext, 0, body_len);
        return false;
    }
    *plaintext_len = body_len;
    *key_id = kid;
    *packet_number = pn;
    return true;
}

bool Wpa2ReplayAccept(WPA2_REPLAY_STATE* state, uint64_t packet_number) {
    if (!state || packet_number == 0 || packet_number >= (1ULL << 48)) return false;
    if (!state->initialized) {
        state->highest_packet_number = packet_number;
        state->seen_bitmap = 1;
        state->initialized = true;
        return true;
    }
    if (packet_number > state->highest_packet_number) {
        uint64_t advance = packet_number - state->highest_packet_number;
        state->seen_bitmap = advance >= 64 ? 1ULL : (state->seen_bitmap << advance) | 1ULL;
        state->highest_packet_number = packet_number;
        return true;
    }
    uint64_t distance = state->highest_packet_number - packet_number;
    if (distance >= 64) return false;
    uint64_t bit = 1ULL << distance;
    if (state->seen_bitmap & bit) return false;
    state->seen_bitmap |= bit;
    return true;
}

#define EAPOL_HDR_LEN 4U
#define EAPOL_KEY_FIXED_LEN 99U
#define EAPOL_TYPE_KEY 3U
#define EAPOL_DESC_RSN 2U
#define EAPOL_KEY_INFO_PAIRWISE 0x0008U
#define EAPOL_KEY_INFO_INSTALL 0x0040U
#define EAPOL_KEY_INFO_ACK 0x0080U
#define EAPOL_KEY_INFO_MIC 0x0100U
#define EAPOL_KEY_INFO_SECURE 0x0200U
#define EAPOL_KEY_INFO_ENCRYPTED 0x1000U
#define EAPOL_KEY_VERSION 2U
#define WPA2_KEYDATA_MAX 512U

static uint16_t read_be16(const uint8_t* p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint64_t read_be64(const uint8_t* p) {
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; i++) value = (value << 8) | p[i];
    return value;
}

static void write_be16(uint8_t* p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static bool all_zero(const uint8_t* bytes, size_t length) {
    uint8_t combined = 0;
    for (size_t i = 0; i < length; i++) combined |= bytes[i];
    return combined == 0;
}

static void supplicant_fail(WPA2_SUPPLICANT* supplicant) {
    memset(supplicant->pmk, 0, sizeof(supplicant->pmk));
    memset(supplicant->ptk, 0, sizeof(supplicant->ptk));
    memset(supplicant->snonce, 0, sizeof(supplicant->snonce));
    memset(supplicant->anonce, 0, sizeof(supplicant->anonce));
    memset(supplicant->gtk, 0, sizeof(supplicant->gtk));
    supplicant->gtk_id = 0;
    supplicant->replay_counter = 0;
    supplicant->state = WPA2_SUPPLICANT_FAILED;
}

bool Wpa2GenerateSnonce(uint8_t snonce[32]) {
    static const uint8_t personalization[] = "ObsinOS WPA2 SNonce v1";
    if (!snonce) return false;
    memset(snonce, 0, 32);
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    int result = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                       personalization,
                                       sizeof(personalization) - 1);
    if (result == 0) result = mbedtls_ctr_drbg_random(&drbg, snonce, 32);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
    if (result != 0 || all_zero(snonce, 32)) {
        memset(snonce, 0, 32);
        return false;
    }
    return true;
}

bool Wpa2SupplicantInit(WPA2_SUPPLICANT* supplicant,
                        const uint8_t* passphrase, size_t passphrase_len,
                        const uint8_t* ssid, size_t ssid_len,
                        const uint8_t station_mac[6], const uint8_t bssid[6],
                        const uint8_t* rsn_ie, size_t rsn_ie_len,
                        const uint8_t snonce[32]) {
    if (!supplicant) return false;
    memset(supplicant, 0, sizeof(*supplicant));
    if (!passphrase || !ssid || !station_mac || !bssid || !rsn_ie || !snonce ||
        rsn_ie_len < 2 || rsn_ie_len > WPA2_RSN_IE_MAX_LEN || rsn_ie[0] != 48 ||
        (size_t)rsn_ie[1] + 2U != rsn_ie_len || all_zero(snonce, 32)) return false;
    if (!Wpa2DerivePsk(passphrase, passphrase_len, ssid, ssid_len, supplicant->pmk)) {
        memset(supplicant, 0, sizeof(*supplicant));
        return false;
    }
    memcpy(supplicant->station, station_mac, 6);
    memcpy(supplicant->bssid, bssid, 6);
    memcpy(supplicant->rsn_ie, rsn_ie, rsn_ie_len);
    supplicant->rsn_ie_len = rsn_ie_len;
    memcpy(supplicant->snonce, snonce, 32);
    supplicant->state = WPA2_SUPPLICANT_WAIT_M1;
    return true;
}

bool Wpa2SupplicantInitRandom(WPA2_SUPPLICANT* supplicant,
                              const uint8_t* passphrase, size_t passphrase_len,
                              const uint8_t* ssid, size_t ssid_len,
                              const uint8_t station_mac[6], const uint8_t bssid[6],
                              const uint8_t* rsn_ie, size_t rsn_ie_len) {
    if (!supplicant) return false;
    uint8_t snonce[32] = {0};
    if (!Wpa2GenerateSnonce(snonce)) {
        memset(supplicant, 0, sizeof(*supplicant));
        return false;
    }
    bool result = Wpa2SupplicantInit(supplicant, passphrase, passphrase_len,
                                     ssid, ssid_len, station_mac, bssid,
                                     rsn_ie, rsn_ie_len, snonce);
    memset(snonce, 0, sizeof(snonce));
    return result;
}

static bool eapol_response_init(const uint8_t* input, uint8_t* output,
                                size_t capacity, size_t key_data_len,
                                uint16_t key_info, size_t* output_len) {
    size_t length = EAPOL_KEY_FIXED_LEN + key_data_len;
    if (length > capacity || length > WPA2_EAPOL_MAX_FRAME || key_data_len > 0xffffU)
        return false;
    uint8_t eapol_version = input[0];
    uint8_t replay_counter[8];
    memcpy(replay_counter, input + 9, sizeof(replay_counter));
    memset(output, 0, length);
    output[0] = eapol_version;
    output[1] = EAPOL_TYPE_KEY;
    write_be16(output + 2, (uint16_t)(length - EAPOL_HDR_LEN));
    output[4] = EAPOL_DESC_RSN;
    write_be16(output + 5, key_info);
    write_be16(output + 7, 16); /* CCMP-128 temporal key size. */
    memcpy(output + 9, replay_counter, sizeof(replay_counter));
    write_be16(output + 97, (uint16_t)key_data_len);
    *output_len = length;
    return true;
}

static bool supplicant_build_m2(WPA2_SUPPLICANT* supplicant,
                                const uint8_t* input, uint8_t* output,
                                size_t capacity, size_t* output_len) {
    const uint16_t info = EAPOL_KEY_VERSION | EAPOL_KEY_INFO_PAIRWISE |
                          EAPOL_KEY_INFO_MIC;
    if (!eapol_response_init(input, output, capacity, supplicant->rsn_ie_len,
                             info, output_len)) return false;
    memcpy(output + 17, supplicant->snonce, 32);
    memcpy(output + EAPOL_KEY_FIXED_LEN, supplicant->rsn_ie,
           supplicant->rsn_ie_len);
    if (!Wpa2CalculateMic(supplicant->ptk, output, *output_len, 81, output + 81)) {
        memset(output, 0, *output_len);
        *output_len = 0;
        return false;
    }
    return true;
}

static bool supplicant_parse_gtk(const uint8_t* data, size_t length,
                                 uint8_t gtk[16], uint8_t* gtk_id) {
    size_t offset = 0;
    bool found = false;
    while (offset < length) {
        if (data[offset] == 0xdd && all_zero(data + offset + 1, length - offset - 1))
            break; /* IEEE key-data padding: 0xdd followed by zero octets. */
        if (length - offset < 2) return false;
        uint8_t id = data[offset];
        size_t element_len = data[offset + 1];
        if (element_len > length - offset - 2) return false;
        const uint8_t* body = data + offset + 2;
        if (id == 0xdd && element_len >= 4 && body[0] == 0x00 &&
            body[1] == 0x0f && body[2] == 0xac && body[3] == 0x01) {
            if (found || element_len != 22 || body[5] != 0) return false;
            memcpy(gtk, body + 6, 16);
            *gtk_id = body[4] & 3U;
            found = true;
        }
        offset += element_len + 2;
    }
    return found;
}

static bool supplicant_process_m3(WPA2_SUPPLICANT* supplicant,
                                  const uint8_t* input, size_t input_len,
                                  uint16_t key_info, uint8_t* response,
                                  size_t response_capacity, size_t* response_len) {
    uint16_t data_len = read_be16(input + 97);
    const uint16_t expected_m3_info = EAPOL_KEY_VERSION | EAPOL_KEY_INFO_PAIRWISE |
        EAPOL_KEY_INFO_ACK | EAPOL_KEY_INFO_MIC | EAPOL_KEY_INFO_INSTALL |
        EAPOL_KEY_INFO_SECURE | EAPOL_KEY_INFO_ENCRYPTED;
    if (key_info != expected_m3_info || read_be16(input + 7) != 16 ||
        data_len < 24 || data_len > WPA2_KEYDATA_MAX || (data_len & 7U) != 0 ||
        EAPOL_KEY_FIXED_LEN + data_len != input_len ||
        !Wpa2VerifyMic(supplicant->ptk, input, input_len, 81)) {
        return false;
    }
    /* Replay counter is encoded big-endian. Retain the first AP counter from M1
     * as bytes as well: compare exact bytes rather than host-endian integers. */
    uint8_t unwrapped[WPA2_KEYDATA_MAX];
    size_t unwrapped_len = 0;
    mbedtls_nist_kw_context kw;
    mbedtls_nist_kw_init(&kw);
    int result = mbedtls_nist_kw_setkey(&kw, MBEDTLS_CIPHER_ID_AES,
                                        supplicant->ptk + 16, 128, 0);
    if (result == 0)
        result = mbedtls_nist_kw_unwrap(&kw, MBEDTLS_KW_MODE_KW,
            input + EAPOL_KEY_FIXED_LEN, data_len, unwrapped,
            &unwrapped_len, sizeof(unwrapped));
    mbedtls_nist_kw_free(&kw);
    if (result != 0 || unwrapped_len > sizeof(unwrapped)) {
        memset(unwrapped, 0, sizeof(unwrapped));
        return false;
    }
    uint8_t gtk[16], gtk_id = 0;
    bool have_gtk = supplicant_parse_gtk(unwrapped, unwrapped_len, gtk, &gtk_id);
    memset(unwrapped, 0, sizeof(unwrapped));
    if (!have_gtk) {
        memset(gtk, 0, sizeof(gtk));
        return false;
    }
    const uint16_t m4_info = EAPOL_KEY_VERSION | EAPOL_KEY_INFO_PAIRWISE |
                             EAPOL_KEY_INFO_MIC | EAPOL_KEY_INFO_SECURE;
    if (!eapol_response_init(input, response, response_capacity, 0,
                             m4_info, response_len) ||
        !Wpa2CalculateMic(supplicant->ptk, response, *response_len, 81,
                          response + 81)) {
        if (*response_len) memset(response, 0, *response_len);
        *response_len = 0;
        memset(gtk, 0, sizeof(gtk));
        return false;
    }
    memcpy(supplicant->gtk, gtk, sizeof(gtk));
    supplicant->gtk_id = gtk_id;
    memset(gtk, 0, sizeof(gtk));
    supplicant->state = WPA2_SUPPLICANT_COMPLETE;
    return true;
}

bool Wpa2SupplicantProcessEapol(WPA2_SUPPLICANT* supplicant,
                                const uint8_t* input, size_t input_len,
                                uint8_t* response, size_t response_capacity,
                                size_t* response_len) {
    if (response_len) *response_len = 0;
    if (!supplicant || !input || !response || !response_len ||
        (supplicant->state != WPA2_SUPPLICANT_WAIT_M1 &&
         supplicant->state != WPA2_SUPPLICANT_WAIT_M3) ||
        input_len < EAPOL_KEY_FIXED_LEN || input_len > WPA2_EAPOL_MAX_FRAME ||
        input[1] != EAPOL_TYPE_KEY ||
        (size_t)read_be16(input + 2) + EAPOL_HDR_LEN != input_len ||
        input[4] != EAPOL_DESC_RSN) return false;
    uint16_t key_info = read_be16(input + 5);
    if ((key_info & 7U) != EAPOL_KEY_VERSION ||
        (key_info & EAPOL_KEY_INFO_PAIRWISE) == 0) return false;
    uint16_t key_data_len = read_be16(input + 97);
    if ((size_t)key_data_len + EAPOL_KEY_FIXED_LEN != input_len) return false;

    bool is_m1 = (key_info & EAPOL_KEY_INFO_ACK) != 0 &&
                 (key_info & EAPOL_KEY_INFO_MIC) == 0 &&
                 (key_info & EAPOL_KEY_INFO_INSTALL) == 0 &&
                 (key_info & EAPOL_KEY_INFO_SECURE) == 0;
    if (is_m1) {
        uint64_t replay = 0;
        for (unsigned i = 0; i < 8; i++) replay = (replay << 8) | input[9 + i];
        if (replay == 0 || key_data_len != 0 || all_zero(input + 17, 32) ||
            read_be16(input + 7) != 16) return false;
        if (supplicant->state == WPA2_SUPPLICANT_WAIT_M3 &&
            (replay != supplicant->replay_counter ||
             memcmp(supplicant->anonce, input + 17, 32) != 0)) return false;
        if (supplicant->state == WPA2_SUPPLICANT_WAIT_M1) {
            memcpy(supplicant->anonce, input + 17, 32);
            supplicant->replay_counter = replay;
            if (!Wpa2DerivePtk(supplicant->pmk, supplicant->bssid,
                               supplicant->station, supplicant->anonce,
                               supplicant->snonce, supplicant->ptk)) {
                supplicant_fail(supplicant);
                return false;
            }
        }
        if (!supplicant_build_m2(supplicant, input, response,
                                 response_capacity, response_len)) {
            supplicant_fail(supplicant);
            return false;
        }
        supplicant->state = WPA2_SUPPLICANT_WAIT_M3;
        return true;
    }

    if (supplicant->state != WPA2_SUPPLICANT_WAIT_M3) return false;
    uint64_t replay = read_be64(input + 9);
    /* Authenticator increments the replay counter for M3. It must be newer
     * than M1; M4 echoes this M3 counter in the response builder. */
    if (replay <= supplicant->replay_counter ||
        memcmp(supplicant->anonce, input + 17, 32) != 0) {
        supplicant_fail(supplicant);
        return false;
    }
    if (!supplicant_process_m3(supplicant, input, input_len, key_info,
                               response, response_capacity, response_len)) {
        supplicant_fail(supplicant);
        return false;
    }
    supplicant->replay_counter = replay;
    return true;
}

bool Wpa2SupplicantGetKeys(const WPA2_SUPPLICANT* supplicant,
                           uint8_t temporal_key[16], uint8_t group_key[16],
                           uint8_t* group_key_id) {
    if (!supplicant || !temporal_key || !group_key || !group_key_id ||
        supplicant->state != WPA2_SUPPLICANT_COMPLETE) return false;
    memcpy(temporal_key, supplicant->ptk + 32, 16);
    memcpy(group_key, supplicant->gtk, 16);
    *group_key_id = supplicant->gtk_id;
    return true;
}

void Wpa2SupplicantClear(WPA2_SUPPLICANT* supplicant) {
    if (supplicant) memset(supplicant, 0, sizeof(*supplicant));
}
